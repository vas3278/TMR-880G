"""Save compact on-radio calibration results (not raw ADC)."""
import argparse
import binascii
import csv
import pathlib
import time

def main():
    p=argparse.ArgumentParser()
    p.add_argument("port", help="radio USB-UART COM port")
    p.add_argument("--out",type=pathlib.Path,default=pathlib.Path("ais-calibration.csv"))
    a=p.parse_args()
    import serial
    print("Остановите Pluto, откройте CAL на радио и нажмите 0 (CSV).")
    with serial.Serial(a.port,115200,timeout=.25) as port:
        deadline=time.monotonic()+120
        meta=None;rows=[];summary=None;crc=0xffff;pending=bytearray()
        while time.monotonic()<deadline:
            pending.extend(port.readline())
            if not pending.endswith(b"\n"):
                if len(pending)>512:pending.clear();meta=None
                continue
            raw=bytes(pending);pending.clear()
            data=raw.decode("ascii",errors="replace").strip()
            if data.startswith(("AISCAL1,","AISCRC1,","AISCRC2,","AISCRC3,")):
                meta=data;rows=[];summary=None;crc=binascii.crc_hqx(raw,0xffff);continue
            if meta is None:continue
            if data.startswith("AISCRCSTAT,"):
                if not meta.startswith(("AISCRC1,","AISCRC2,","AISCRC3,")) or summary is not None: raise RuntimeError("Некорректная статистика CRC")
                summary=data;crc=binascii.crc_hqx(raw,crc);continue
            if data.startswith("AISCRCEND,"):
                expected=[(f,(p-10)*64,1280+k-6,int((k-6)*1000000/1280)) for f in range(2) for k in range(13) for p in range(20)]
                try:
                    stat=list(map(int,summary.split(",")[1:]))
                    if meta.startswith(("AISCRC2,","AISCRC3,")):
                        keys=[(t,k,d) for t in range(2) for k in range(4) for d in range(3)]
                        v3=meta.startswith("AISCRC3,")
                        if v3: keys += [(t,k,d) for t in range(3) for k in range(3,6) for d in range(3,7)]
                        valid=(len(meta.split(","))==10 and len(stat)==(17 if v3 else 13) and len(rows)==len(keys)+1 and
                               (not v3 or 0<=stat[13]<=stat[4]) and
                               len(data.split(","))==3 and int(data.split(",")[2],16)==crc and
                               rows[0]==["timing","slicer","threshold","crc_ok","bit_errors","bits","dc_q4_sum","shift_q4_sum","amp_q4_sum"] and
                               0<=stat[1]<=250 and 0<=stat[2]<=stat[4]<=stat[1] and 0<=stat[3]<=stat[4] and
                               all(len(row)==9 and tuple(map(int,row[:3]))==key and 0<=int(row[3])<=stat[1] and
                                   0<=int(row[4])<=int(row[5])==223*stat[1] and abs(int(row[6]))<=2147483647 and int(row[7])>=0 and int(row[8])>=0
                                   for row,key in zip(rows[1:],keys)))
                    else:
                        valid=(meta.startswith("AISCRC1,") and len(meta.split(","))==10 and len(stat)==9 and len(rows)==521 and
                               len(data.split(","))==3 and int(data.split(",")[2],16)==crc and rows[0]==["filter","phase_q8","period_q8","ppm","crc_ok","bit_errors","bits"] and
                               all(len(row)==7 and tuple(map(int,row[:4]))==key and 0<=int(row[4])<=stat[1] and 0<=int(row[5])<=int(row[6])==223*stat[1] for row,key in zip(rows[1:],expected)) and
                               0<=stat[2]<=stat[4]<=stat[1] and 0<=stat[3]<=stat[4])
                except (ValueError,TypeError,AttributeError): valid=False
                if not valid: raise RuntimeError("Неполная или повреждённая таблица CRC; повторите 0.")
                with a.out.open("w",newline="",encoding="utf-8") as f:csv.writer(f).writerows(rows)
                a.out.with_suffix(".txt").write_text(meta+"\n"+summary+"\n"+data+"\n",encoding="utf-8")
                print(a.out);return
            if data.startswith("AISCALEND,"):
                if not meta.startswith("AISCAL1,") or len(data.split(","))!=3 or int(data.split(",")[2],16)!=crc or len(rows)!=31 or any(len(row)!=22 for row in rows) or [row[0] for row in rows[1:]]!=[str(-i) for i in range(60,90)]:
                    raise RuntimeError("Неполная или повреждённая таблица; повторите 0.")
                with a.out.open("w",newline="",encoding="utf-8") as f:csv.writer(f).writerows(rows)
                a.out.with_suffix(".txt").write_text(meta+"\n"+data+"\n",encoding="utf-8")
                print(a.out);return
            crc=binascii.crc_hqx(raw,crc)
            if data:rows.append(next(csv.reader([data])))
    raise TimeoutError("Не получен полный AISCAL1")
if __name__=="__main__":main()
