"""Independent synthetic PA5 replay of the exact Pluto fixture. No RF."""
import math
import pathlib
import random
import re
import struct
import subprocess
import sys
import tempfile
from ais_pluto import packet
from ais_replay_test import wave

def run(exe,path,samples,crc=False):
    path.write_bytes(struct.pack("<"+"H"*len(samples),*samples))
    return list(map(int,subprocess.check_output([exe,str(path)]+(["crc"] if crc else []),text=True).split()))

def adc(pcm, dc=2048):
    return [max(0,min(4095,dc+x//16)) for x, in struct.iter_unpack("<h",pcm)]

def main():
    ref=pathlib.Path(__file__).with_name("ais_cal_ref.h").read_text()
    assert list(map(int,re.findall(r"-?\d+",ref.split("{",1)[1])))==packet(1)
    rng=random.Random(8261)
    with tempfile.TemporaryDirectory() as td:
        p=pathlib.Path(td)/"test.u16le"
        train=[]
        for i in range(100):
            dc=rng.randint(1400,2700)
            train.extend([max(0,min(4095,dc+round(rng.gauss(0,20)))) for _ in range(24000)])
            train.extend(adc(wave(packet(1),amplitude=rng.choice((-12000,12000)),phase=rng.uniform(0,5),ppm=rng.uniform(-3000,3000),noise=600,seed=i),dc))
        train.extend([2048]*24000)
        r=run(sys.argv[1],p,train);print("KNOWN",r,flush=True)
        assert r[0]==100 and r[2]>=85000 and r[3]<100 and r[6]>0 and r[5]<100,r
        legacy=r[3]
        r=run(sys.argv[1],p,train,True);print("CRC DIAG",r,flush=True)
        assert r[0]==100 and r[1]>=95 and r[3]==100 and r[4]==0 and r[5]>0 and r[6]>0 and r[7]==legacy and r[11]>=95,r
        # Controlled payload DC offset: same capture, only threshold differs.
        shifted=[]
        for i in range(10):
            shifted.extend([2048]*24000)
            x=adc(wave(packet(1),amplitude=12000,noise=0,seed=i))
            shifted.extend(v+(650 if j>=32*5 else 0) for j,v in enumerate(x))
        shifted.extend([2048]*24000)
        r=run(sys.argv[1],p,shifted,True);print("DC SHIFT",r,flush=True)
        assert r[0]==10 and r[7]<r[8] and r[9]<r[8],r
        weak=[]
        for i in range(20):
            weak.extend([2043]*24000)
            weak.extend(adc(wave(packet(1),amplitude=85,phase=rng.uniform(0,5),ppm=2150,noise=24,seed=i),2043))
        weak.extend([2043]*24000)
        old=run(sys.argv[1],p,weak)
        r=run(sys.argv[1],p,weak,True);print("WEAK LEGACY / DIAG",old[:5],r,flush=True)
        assert old[0]>0 and r[0]==old[0] and r[7]==old[3],r
        drift=[]
        for i in range(10):
            drift.extend([2048]*24000)
            x=adc(wave(packet(1),amplitude=12000,noise=0,seed=i))
            drift.extend(v+round(650*math.sin(2*math.pi*j/(len(x)*2))) for j,v in enumerate(x))
        drift.extend([2048]*24000)
        r=run(sys.argv[1],p,drift,True);print("DC DRIFT",r,flush=True)
        assert r[0]==10 and r[11]>0 and r[15]<r[13],r
        bad=[]
        for i in range(10):
            bad.extend([2048]*24000)
            bad.extend(adc(wave(packet(1,bad_crc=True),amplitude=12000,noise=0,seed=i)))
        bad.extend([2048]*24000)
        r=run(sys.argv[1],p,bad,True);print("CRC BAD",r,flush=True)
        assert r[0]==10 and r[3]==0 and r[11]==0,r
        noise=[round(2048+rng.gauss(0,200)) for _ in range(48000)]
        r=run(sys.argv[1],p,noise);print("NOISE",r,flush=True);assert r[0]==0,r
        tone=[round(2048+750*math.sin(2*math.pi*2400*i/48000)) for i in range(48000)]
        r=run(sys.argv[1],p,tone);print("TONE",r,flush=True);assert r[0]==0,r
        other=[]
        for i in range(10):
            other.extend([2048]*24000);other.extend(adc(wave(packet(2),amplitude=12000,noise=600,seed=i)))
        other.extend([2048]*24000)
        r=run(sys.argv[1],p,other);print("OTHER",r,flush=True)
        # Shared type-1 fields can correlate; must not claim identity from this
        # measurement alone. Compare errors vs the known fixture.
        assert r[0]==0 or r[3]>0,r
        r=run(sys.argv[1],p,other,True);print("CRC OTHER",r,flush=True);assert r[3]==0,r
if __name__=="__main__":main()
