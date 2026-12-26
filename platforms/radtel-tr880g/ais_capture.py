"""Record event snapshots from RT-880G AIS RAW1 UART; no TX to radio."""
import argparse
import binascii
import json
import pathlib
import struct
import time

MAGIC=b"AISRAW1\n"
HEADER=struct.Struct("<8sIIIHHHBBBBH")

def frames(buffer):
    while True:
        i=buffer.find(MAGIC)
        if i<0:
            del buffer[:max(0,len(buffer)-len(MAGIC)+1)]
            return
        del buffer[:i]
        if len(buffer)<HEADER.size:return
        magic,seq,start,ms,n,rate,pre,ch,profile,reason,res,spread=HEADER.unpack_from(buffer)
        if n!=1536 or rate!=47985 or pre!=256 or ch>1 or profile>2 or reason not in (1,2,3) or res:
            del buffer[0]
            continue
        end=HEADER.size+n*2
        # If the serial session was interrupted, a new magic before the
        # expected end cannot be part of ADC12 data (high bytes <=15).
        next_magic=buffer.find(MAGIC,len(MAGIC),end)
        if next_magic>=0:
            del buffer[:next_magic]
            continue
        if len(buffer)<end+2:return
        expected,=struct.unpack_from("<H",buffer,end)
        raw=bytes(buffer[HEADER.size:end])
        if binascii.crc_hqx(buffer[:end],0xffff)!=expected or any(raw[j]>15 for j in range(1,len(raw),2)):
            del buffer[0]
            continue
        del buffer[:end+2]
        yield dict(sequence=seq,first_sample=start,uptime_ms=ms,samples=n,
                   sample_rate=rate,pre_samples=pre,channel=ch+1,profile=profile,
                   reason={1:"preamble",2:"activity",3:"reference"}[reason],spread=spread),raw

def save(out,meta,raw):
    stem=out/f"{time.time_ns()}-A{meta['channel']}-{meta['reason']}-{meta['sequence']}"
    stem.with_suffix(".u16le").write_bytes(raw)
    # Exact unscaled ADC12 data kept separately; replay consumes signed PCM.
    pcm=struct.pack("<"+"h"*meta["samples"],*((x[0]-2048)*16 for x in struct.iter_unpack("<H",raw)))
    stem.with_suffix(".s16le").write_bytes(pcm)
    stem.with_suffix(".json").write_text(json.dumps(meta,indent=2)+"\n")
    print(stem.name, flush=True)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("port",help="COM port, or saved binary file with --file")
    p.add_argument("--out",type=pathlib.Path,default=pathlib.Path("ais-captures"))
    p.add_argument("--file",action="store_true")
    a=p.parse_args();a.out.mkdir(parents=True,exist_ok=True)
    buf=bytearray()
    if a.file:
        buf.extend(pathlib.Path(a.port).read_bytes())
        for meta,raw in frames(buf):save(a.out,meta,raw)
        return
    import serial
    with serial.Serial(a.port,115200,timeout=1) as port:
        print("Listening for AIS snapshots; Ctrl+C stops. No serial commands sent.",flush=True)
        try:
            while True:
                buf.extend(port.read(4096))
                for meta,raw in frames(buf):save(a.out,meta,raw)
        except KeyboardInterrupt:pass

if __name__=="__main__":main()
