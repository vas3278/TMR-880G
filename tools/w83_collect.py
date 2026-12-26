"""W83 binary collector. Preserve raw capture and decode CRC-checked records as JSONL."""
import argparse, binascii, json, struct
from pathlib import Path
from datetime import datetime
def decode(buf):
    while True:
        i=buf.find(b'\x57\x83')
        if i<0:
            del buf[:-1]; return
        del buf[:i]
        if len(buf)<8:return
        kind,n,seq,drops=struct.unpack_from('<BBHH',buf,2)
        if len(buf)<n+10:return
        pkt=bytes(buf[:n+10])
        if binascii.crc_hqx(pkt[:-2],0xffff)!=int.from_bytes(pkt[-2:],'little'):
            del buf[:1];continue
        del buf[:n+10]
        p=pkt[8:-2];r=dict(type=kind,seq=seq,drops=drops)
        if (kind==1 and n!=18) or (kind==3 and n not in (5,29)) or (kind==4 and n!=6):continue
        if kind==1:
            keys='us hz slot phase sql syl depth window_ms settle_ms mod hang_ms'.split()
            r.update(zip(keys,struct.unpack('<IIBBBBBBBBH',p)))
        elif kind==2:
            samples=[];i=0
            while i<len(p):
                if i+8>len(p):break
                v,glitch,af,flags,dt=struct.unpack_from('<IBBBB',p,i);i+=8
                if dt==255:
                    if i+4>len(p):break
                    dt=struct.unpack_from('<I',p,i)[0];i+=4
                else:dt+=873
                samples.append(dict(rssi=v&511,voice=(v>>9)&65535,noise=v>>25,glitch=glitch,af=af&127,af_valid=bool(af&128),flags=flags,dt_us=dt))
            r['samples']=samples
        elif kind==3:
            r.update(us=int.from_bytes(p[:4],'little'),reason=p[4],result=list(p[5:]))
            if len(p)==29:
                r.update(zip('count acc hold flags used hits af_count af_span'.split(),struct.unpack('BBbBBBBB',p[5:13])))
                r['evidence']=list(struct.unpack('16b',p[13:29]))
        elif kind==4:r.update(us=int.from_bytes(p[:4],'little'),slot=p[4],event=p[5])
        yield r
def main():
    import serial
    a=argparse.ArgumentParser();a.add_argument('port');a.add_argument('--baud',type=int,default=115200);a.add_argument('--output',default=datetime.now().strftime('w83_%Y%m%d_%H%M%S'));a=a.parse_args()
    prefix=Path(__file__).resolve().parent / Path(a.output).name
    print(f'Writing {prefix}.bin and {prefix}.jsonl', flush=True)
    buf=bytearray()
    with serial.Serial(a.port,a.baud,timeout=.1) as ser,open(str(prefix)+'.bin','wb') as raw,open(str(prefix)+'.jsonl','w',encoding='utf-8',buffering=1) as out:
        try:
            while True:
                b=ser.read(ser.in_waiting or 1);raw.write(b);raw.flush();buf.extend(b)
                for r in decode(buf):out.write(json.dumps(r)+'\n')
        except KeyboardInterrupt:pass
if __name__=='__main__':main()
