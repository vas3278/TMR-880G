"""Read-only Intel HEX evidence extraction, no target access."""
import argparse
import hashlib
import json
from pathlib import Path

def parse(raw):
    mem = {}
    base = 0
    eof = False
    count = 0
    for line in raw.decode("ascii").splitlines():
        if not line.strip():
            continue
        if eof or not line.startswith(":"):
            raise ValueError("unexpected record")
        a = bytes.fromhex(line[1:])
        if len(a) < 5 or len(a) != a[0]+5 or sum(a)&255:
            raise ValueError("invalid record/checksum")
        n, off, typ = a[0], int.from_bytes(a[1:3],"big"), a[3]
        count += 1
        if typ == 4 and n == 2:
            base = int.from_bytes(a[4:6],"big") << 16
        elif typ == 2 and n == 2:
            base = int.from_bytes(a[4:6],"big") << 4
        elif typ == 0:
            for i,v in enumerate(a[4:-1]):
                addr = base+off+i
                if addr in mem and mem[addr]!=v:
                    raise ValueError("conflicting data")
                mem[addr]=v
        elif typ == 1 and n == 0:
            eof=True
        elif typ not in (3,5):
            raise ValueError("unsupported record")
    if not eof or not mem:
        raise ValueError("missing EOF or data")
    return mem,count

def scan(raw):
    m,n=parse(raw)
    def read(a,k):
        if any(a+i not in m for i in range(k)):
            return None
        return int.from_bytes(bytes(m[a+i] for i in range(k)),"little")
    refs={}
    windows=[]
    for a in sorted(m):
        if a%4==0:
            v=read(a,4)
            if v is not None and (0x40000000<=v<0x40030000 or 0xe000e000<=v<0xe0010000):
                refs.setdefault(hex(v),[]).append(hex(a))
        if a%2: continue
        ins=read(a,2)
        if ins is None or ins&0xf800!=0x4800: continue
        lit=((a+4)&~3)+(ins&255)*4
        v=read(lit,4)
        if v in (0x40020000,0x40020418,0x40020428,0x40020818,0x40020828,0x40021428):
            windows.append({"pc":hex(a),"literal":hex(lit),"value":hex(v),"halfwords":[read(a+i,2) for i in range(-4,22,2)]})
    return {"sha256":hashlib.sha256(raw).hexdigest(),"records":n,"bytes":len(m),"min":hex(min(m)),"max":hex(max(m)),"vectors":[read(min(m)+4*i,4) for i in range(16)],"literal_candidates":refs,"thumb_windows":windows}
if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("hex",type=Path)
    args=p.parse_args()
    print(json.dumps(scan(args.hex.read_bytes()),indent=2))
