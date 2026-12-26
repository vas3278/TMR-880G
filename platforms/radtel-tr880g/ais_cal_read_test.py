"""Compact serial report reader test, without pyserial or hardware."""
import binascii
import pathlib
import sys
import tempfile
import types
from ais_cal_read import main

def run(path,report,valid):
    class Serial:
        def __init__(self,*args,**kwargs): self.data=iter(report)
        def __enter__(self):return self
        def __exit__(self,*args):pass
        def readline(self):return next(self.data)
    sys.modules["serial"]=types.SimpleNamespace(Serial=Serial)
    sys.argv=["ais_cal_read.py","COM1","--out",str(path)]
    try:
        main()
    except RuntimeError:
        assert not valid
    else:
        assert valid and path.exists() and len(path.read_text().splitlines())==(521 if report[0].startswith(b"AISCRC1,") else 25 if report[0].startswith(b"AISCRC2,") else 61 if report[0].startswith(b"AISCRC3,") else 31)

def test():
    body=[b"AISCAL1,1,DISC,W\n", (",".join("f%d"%i for i in range(22))+"\n").encode()]
    body.extend((",".join([str(-i)]+["0"]*21)+"\n").encode() for i in range(60,90))
    end=("AISCALEND,0,%04X\n"%binascii.crc_hqx(b"".join(body),0xffff)).encode()
    with tempfile.TemporaryDirectory() as td:
        p=pathlib.Path(td)
        run(p/"ok.csv",[body[0][:5],body[0][5:]]+body[1:]+[end],True)
        bad=body.copy();bad[3]=bad[3].replace(b",0,",b",1,",1)
        run(p/"bad.csv",bad+[end],False)
        run(p/"missing.csv",body[:-1]+[end],False)
        grid=[b"AISCRC1,1,DISC,W,-60,-209,112,379,124,-172\n",b"AISCRCSTAT,960000,100,10,20,25,0,800,2300,24\n",b"filter,phase_q8,period_q8,ppm,crc_ok,bit_errors,bits\n"]
        grid.extend(f"{f},{(ph-10)*64},{1280+k-6},{int((k-6)*1000000/1280)},0,2230,22300\n".encode() for f in range(2) for k in range(13) for ph in range(20))
        end=("AISCRCEND,0,%04X\n"%binascii.crc_hqx(b"".join(grid),0xffff)).encode()
        run(p/"grid.csv",grid+[end],True)
        run(p/"grid-truncated.csv",grid[:-1]+[end],False)
        diag=[b"AISCRC2,1,DISC,W,-60,-209,112,379,124,-172\n",
              b"AISCRCSTAT,960000,100,10,20,25,0,800,2300,3,2,67000,6400,128400\n",
              b"timing,slicer,threshold,crc_ok,bit_errors,bits,dc_q4_sum,shift_q4_sum,amp_q4_sum\n"]
        diag.extend(f"{t},{k},{d},0,2230,22300,-800,200,400\n".encode() for t in range(2) for k in range(4) for d in range(3))
        end=("AISCRCEND,0,%04X\n"%binascii.crc_hqx(b"".join(diag),0xffff)).encode()
        run(p/"diag.csv",diag+[end],True)
        run(p/"diag-truncated.csv",diag[:-1]+[end],False)
        v3=diag.copy()
        v3[0]=v3[0].replace(b"AISCRC2",b"AISCRC3")
        v3[1]=v3[1].rstrip()+b",12,82000,6400,128300\n"
        v3.extend(f"{t},{k},{d},0,2230,22300,-800,200,400\n".encode() for t in range(3) for k in range(3,6) for d in range(3,7))
        end=("AISCRCEND,0,%04X\n"%binascii.crc_hqx(b"".join(v3),0xffff)).encode()
        run(p/"diag3.csv",v3+[end],True)
        run(p/"diag3-truncated.csv",v3[:-1]+[end],False)
    print("PASS: CSV CRC, fragmented serial line, complete 30 levels, corrupt/incomplete report")
if __name__=="__main__":test()
