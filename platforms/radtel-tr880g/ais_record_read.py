"""Receive lossless PA5 + four raw BK4819 registers, up to 1000 independent windows."""
import argparse
import binascii
import pathlib
import struct
import time

MAGIC=b"AISREC1\n"
HEADER=struct.Struct("<8sII4H4B4B")
REGS=(0x67,0x65,0x63,0x64)
BATCH=1000

def frames(buf):
    while True:
        i=buf.find(MAGIC)
        if i<0:
            del buf[:max(0,len(buf)-7)]
            return
        del buf[:i]
        if len(buf)<HEADER.size:return
        _,seq,ms,n,rate,rows,cap,flags,ch,profile,wide,*regs=HEADER.unpack_from(buf)
        if not (0<seq<=BATCH and 0<cap<=65504 and cap%256==0 and 0<=n<=cap and n%256==0
                and rate==47985 and rows==(n+47)//48 and flags<=15 and ch==0 and profile==2 and wide==1 and tuple(regs)==REGS):
            del buf[0]
            continue
        end=HEADER.size+n*3//2+rows*16
        if len(buf)<end+2:return
        frame=bytes(buf[:end+2])
        if binascii.crc_hqx(frame[:-2],0xffff)!=int.from_bytes(frame[-2:],"little"):
            del buf[0]
            continue
        # Reject malformed timestamp pairs; every entry is separately timestamped.
        bk=tuple(struct.iter_unpack("<8H",frame[HEADER.size+n*3//2:end]))
        if any((a==65535)!=(v==65535) or (a!=65535 and a>=n) for row in bk for a,v in zip(row[::2],row[1::2])):
            del buf[0]
            continue
        del buf[:end+2]
        yield dict(seq=seq,ms=ms,n=n,rate=rate,rows=rows,capacity=cap,flags=flags,bk=bk),frame

def unpack_adc(meta,frame):
    raw=frame[HEADER.size:HEADER.size+meta["n"]*3//2]
    for i in range(0,len(raw),3):
        a,b,c=raw[i:i+3]
        yield a|((b&15)<<8)
        yield (b>>4)|(c<<4)

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port",help="COM port")
    parser.add_argument("--out",type=pathlib.Path,default=pathlib.Path("ais-pa5-bk.bin"))
    parser.add_argument("--count",type=int,choices=(20,500,1000),default=BATCH,
                        help="Expected record count; 20 for old firmware")
    parser.add_argument("--idle-timeout",type=int,default=1800,help="Seconds without an event before saving and exiting")
    args=parser.parse_args()
    import serial
    buf=bytearray();seen=set()
    # Avoid destroying earlier recordings if the receiver is restarted.
    path=args.out
    if path.exists():path=path.with_name(f"{path.stem}-{time.time_ns()}{path.suffix}")
    with serial.Serial(args.port,115200,timeout=.25) as port:
        print(f"AIS -> F (запись) -> 0. Ожидаю {args.count} окон PA5/BK.",flush=True)
        deadline=time.monotonic()+args.idle_timeout
        with path.open("wb") as out:
            try:
                while time.monotonic()<deadline and len(seen)<args.count:
                    buf.extend(port.read(4096))
                    for meta,frame in frames(buf):
                        if meta["seq"] in seen or meta["seq"]>args.count:continue
                        seen.add(meta["seq"]);out.write(frame);out.flush()
                        valid=sum(a!=65535 for row in meta["bk"] for a in row[::2])
                        print(f'{meta["seq"]}/{args.count} PA5={meta["n"]} BK={valid}/{meta["rows"]*4} flags={meta["flags"]}',flush=True)
                        deadline=time.monotonic()+args.idle_timeout
                        if len(seen)==args.count:break
            except KeyboardInterrupt:
                print("\nОстановка пользователем. На радио нажмите 7.",flush=True)
        print(f"Сохранено {len(seen)}/{args.count}: {path}",flush=True)
        if not seen:path.unlink(missing_ok=True)
        if len(seen)!=args.count:raise SystemExit("Неполная серия; корректные записи сохранены.")
if __name__=="__main__":main()
