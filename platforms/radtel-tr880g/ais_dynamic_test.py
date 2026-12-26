"""Synthetic *discriminator* regression; no RF or CMX hardware model.
Paired identical PCM, previous slow path vs agile two-level/differential
hypotheses and their union. Independent randomized payload holdout.
"""
import pathlib
import random
import struct
import sys
import tempfile
from ais_replay_test import report, wave
from ais_adaptive_test import run

A = 1200
MODES = ("baseline", "slow", "fast", "adaptive", "both")

def pcm(x):
    return struct.pack("<" + "h"*len(x), *[
        max(-32768, min(32767, round(y))) for y in x])

def samples(data):
    return [v[0] for v in struct.iter_unpack("<h", data)]

def random_report(mmsi, rng, corrupt=False):
    """Independent class-A 168-bit report, diverse navigation data."""
    p = bytearray(21)
    def put(at, n, val):
        for j in range(n):
            k = at+j
            p[k//8] |= ((val >> (n-j-1)) & 1) << (7-k%8)
    put(0,6,rng.randint(1,3))
    put(8,30,mmsi)
    put(38,4,rng.randrange(16))
    put(42,8,rng.randrange(256))
    put(50,10,rng.randrange(500))
    put(60,1,rng.randrange(2))
    put(61,28,rng.randint(-108000000,108000000))
    put(89,27,rng.randint(-54000000,54000000))
    put(116,12,rng.randrange(3600))
    put(128,9,rng.randrange(360))
    put(137,6,rng.randrange(60))
    put(148,20,rng.randrange(1<<20))
    crc=0xffff
    for byte in p:
        crc ^= byte
        for _ in range(8):
            crc=(crc>>1)^(0x8408 if crc&1 else 0)
    p += struct.pack("<H",crc^0xffff^(1 if corrupt else 0))
    bits=[i%2 for i in range(24)]+[0,1,1,1,1,1,1,0]
    ones=0
    for byte in p:
        for j in range(8):
            b=(byte>>j)&1;bits.append(b)
            ones=ones+1 if b else 0
            if ones==5:bits.append(0);ones=0
    bits += [0,1,1,1,1,1,1,0]+[0]*12
    levels=[1]*4;level=1
    for bit in bits:
        if not bit:level=-level
        levels.append(level)
    return levels

def fixture(n=64):
    out=[]
    for i in range(n):
        m=123450000+i
        kw=dict(phase=(i%10)*.47,ppm=(-3000,-320,0,3000)[i%4],seed=i)
        # Match the original fixed-payload tests, including their rounding.
        fixed=samples(wave(report(m),noise=150,**kw))
        ideal=samples(wave(report(m),noise=0,**kw))
        r=random.Random(i)
        noisy=[(x,r.gauss(0,150)) for x in ideal]
        out.append((m,fixed,noisy,-1 if i%2 else 1))
    return out

def evaluate(exe,path,cases):
    counts=[0]*len(MODES)
    for m,signal in cases:
        path.write_bytes(signal)
        for j,mode in enumerate(MODES):
            ids,_=run(exe,path,mode)
            assert not ids or ids==[m],(mode,m,ids)
            counts[j]+=ids==[m]
    return counts

def main():
    exe=sys.argv[1]
    fixtures=fixture()
    with tempfile.TemporaryDirectory() as td:
        p=pathlib.Path(td)/"test.pcm"
        print("DYNAMIC modes",MODES,"/64",flush=True)
        for kind,scales in (("static",(0,1.25,4,20)),
                            ("step",(.25,.5,.75,1,1.5)),
                            ("ramp",(.5,1,1.5,2)),
                            ("gainstep",(.25,.5,.75)),
                            ("gainramp",(.25,.5,.75))):
            for scale in scales:
                cases=[]
                for m,fixed,noisy,sign in fixtures:
                    def fraction(i):
                        return 1 if kind=="static" else int(i>=350) if "step" in kind else max(0,min(1,(i-350)/650))
                    if kind.startswith("gain"):
                        v=[signal*(1+(scale-1)*fraction(i))+noise+sign*1500
                           for i,(signal,noise) in enumerate(noisy)]
                    else:
                        v=[x+sign*scale*A*fraction(i) for i,x in enumerate(fixed)]
                    cases.append((m,pcm(v)))
                c=evaluate(exe,p,cases)
                print(kind,scale,c,flush=True)
                # Hard gates: no loss of clean/static robustness, and
                # meaningful recovery in the original weak dynamic cases.
                if kind=="static":assert c[3]>=63
                if kind=="step" and scale==.75:assert c[3]>=55
                if kind=="step" and scale==1:assert c[3]>=40
                if kind=="ramp" and scale==2:assert c[3]>=56
                if kind=="gainstep" and scale==.5:assert c[3]>=55
                if kind=="gainramp" and scale==.25:assert c[3]>=40
                assert c[3]>=c[1] and c[4]>=c[0],(kind,scale,c)
        # Holdout: independently generated payloads/CRC, both polarities,
        # different DC jump positions, noise, clock offsets and gain changes.
        rng=random.Random(968118)
        for case in ("step","ramp","mixed"):
            trials=[]
            for j in range(64):
                m=234560000+j
                level=random_report(m,rng)
                start=rng.randint(230,750);width=rng.randint(240,650)
                sign=rng.choice((-1,1));dc=rng.uniform(-2,2)*A
                amp=A*rng.choice((-1,1))
                noise=rng.uniform(70,220)
                offset=rng.uniform(.25,1.0)*A*sign
                factor=rng.uniform(.45,.9) if case=="mixed" else 1
                w=samples(wave(level,amplitude=amp,phase=rng.uniform(0,5),
                              ppm=rng.uniform(-3000,3000),noise=0))
                x=[]
                for i,v in enumerate(w):
                    a=int(i>=start) if case=="step" else max(0,min(1,(i-start)/width))
                    x.append(v*(1+(factor-1)*a)+dc+offset*a+rng.gauss(0,noise))
                trials.append((m,pcm(x)))
            c=evaluate(exe,p,trials)
            print("randomized holdout",case,c,flush=True)
            assert c[3]>=56 and c[3]>=c[1] and c[4]>=c[0],(case,c)
        # An erroneous frame must neither produce a report nor prevent
        # immediate reacquisition of later frames; no cross-path duplicates.
        rng=random.Random(739)
        for mode in ("fast","adaptive","both"):
            for sep in (0,12,40):
                seq=random_report(234560010,rng,True)+[1]*sep+random_report(234560011,rng)+[1]*sep+random_report(234560012,rng)
                p.write_bytes(wave(seq,noise=65,phase=2.1,ppm=-320,seed=sep))
                ids,_=run(exe,p,mode)
                assert ids==[234560011,234560012],(mode,sep,ids)
        print("PASS: dynamic thresholds, clock, corrupt FCS, reacquisition and one delivery")

if __name__=="__main__":
    main()
