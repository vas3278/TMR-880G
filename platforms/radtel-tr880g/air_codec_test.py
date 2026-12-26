"""Run with the host air_codec_test executable and optional .input corpus."""
import pathlib, random, struct, subprocess, sys
from air_record_read import frames, unpack_adc
rng = random.Random(4719)
data = bytearray()
def add(idx, a):
    data.extend(struct.pack('<HH'+'H'*len(a), idx, len(a), *a))
add(1, [])
add(2, [2047]*6912)
add(3, [0,4095]*3456)
add(4, [255]*32 + [0,4095]*16 + [256]*64)
for w in range(12):
    add(5+w, ([255,255+(1<<w)-1]*64))
for i in range(50):
    add(500+i, [rng.randrange(4096) for _ in range(4096)])
if len(sys.argv)>2:
    data = pathlib.Path(sys.argv[2]).read_bytes()
wire = subprocess.check_output([sys.argv[1]],input=data)
buf = bytearray()
result = []
for i in range(0,len(wire),37):
    buf.extend(wire[i:i+37])
    result.extend(frames(buf))
assert not buf
pos = 0
for m, f in result:
    idx,n = struct.unpack_from('<HH',data,pos)
    assert m['uptime_ms']==idx and m['n']==n
    assert tuple(unpack_adc(m,f))==struct.unpack_from('<%dH'%n,data,pos+4)
    for j,row in enumerate(m['bk']):
        for k in range(4):
            a = 300 if idx==3 and j==0 else j*m['step']+k
            expect = (65535,65535) if a>=n or (idx==2 and k==1) else (a,4096+j*4+k)
            assert row[k*2:k*2+2]==expect
    assert len(m['config_regs'])==8
    pos += 4+2*n
assert pos==len(data) and result
old = sum(len(f) for m,f in result)
print(len(result),'packets:',old,'->',len(wire),round(100*(1-len(wire)/old),2),'% saved')
if len(sys.argv)==2 and wire.startswith(b'AIRREC3'):
    end = wire.index(b'AIRREC3',8)
    for i in [8,29,48,end-1]:
        bad = bytearray(wire)
        bad[i] ^= 1
        assert list(frames(bad))==result[1:]
    assert not list(frames(bytearray(wire[:end-1])))
    assert list(frames(bytearray(wire[:end]+result[1][1])))==result[:2]
