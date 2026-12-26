import pathlib
import subprocess
import sys
import tempfile
from ais_record_read import BATCH,frames,unpack_adc

with tempfile.TemporaryDirectory() as td:
    path=pathlib.Path(td)/"test.bin"
    event=pathlib.Path(td)/"event.bin"
    subprocess.run([sys.argv[1],str(path),str(event)],check=True)
    raw=path.read_bytes()
    buf=bytearray(b"noise")
    records=[]
    for i in range(0,len(raw),13):
        buf.extend(raw[i:i+13])
        records.extend(frames(buf))
    assert len(records)==BATCH==1000
    for i,(meta,frame) in enumerate(records):
        assert meta["seq"]==i+1 and meta["flags"]==int(i!=0)
        assert list(unpack_adc(meta,frame))==[j%4096 for j in range(meta["n"])]
        assert meta["bk"][0]==(1,0x1234,9,0x4321,17,0x1111,25,0x2222)
        assert meta["bk"][-1]==(65535,)*8
    damaged=bytearray(records[0][1]);damaged[50]^=1
    assert len(list(frames(damaged+records[1][1])))==1
    print("PASS: 1000 records, sequence across 255/256, framing, lossless ADC, missing BK, truncated capture, CRC and serial fragments")

    [ (meta,frame) ]=list(frames(bytearray(event.read_bytes())))
    assert meta["seq"]==1 and meta["flags"]==0 and meta["n"]==meta["capacity"]
    adc=list(unpack_adc(meta,frame))
    assert all(v==(adc[0]+i)%4096 for i,v in enumerate(adc))
    seen=[(row[0],row[1]) for row in meta["bk"] if row[0]!=65535]
    assert all(a<b for (a,_),(b,_) in zip(seen,seen[1:]))
    onset=next(a for a,r in seen if r==144)
    assert 672<=onset<1630
    assert any(r==142 for a,r in seen if a<onset)
    assert any(r==142 for a,r in seen if a>onset+1800)
    assert any(row==(65535,)*8 for row in meta["bk"])
    assert all(row[0]==65535 or row[0]//48==i for i,row in enumerate(meta["bk"]))
    print("PASS: retrospective trigger, ring rollover, chronological prehistory and posthistory, missing rows")
