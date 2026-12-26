"""Independent synthetic test of adaptive path only, fallback and timed CMX hints.
No hardware capture, no assumed modem bit stream, no RF TX."""
import math
import pathlib
import random
import re
import struct
import subprocess
import sys
import tempfile
from ais_replay_test import report, wave

def run(exe, path, mode, hint=None):
    cmd = [exe, str(path), mode]
    if hint is not None:
        cmd.append(str(hint))
    out = subprocess.check_output(cmd, text=True)
    ids = list(map(int, re.findall(r"mmsi=(\d+)", out)))
    sync = re.search(r"SYNC preambles=(\d+) assisted=(\d+) hints=(\d+) adaptive_frames=(\d+) baseline_frames=(\d+)", out)
    assert sync, out
    return ids, tuple(map(int, sync.groups()))

def main():
    exe = sys.argv[1]
    with tempfile.TemporaryDirectory() as temp:
        path = pathlib.Path(temp) / "samples.s16le"
        # Phase, polarity, real timer error, deliberate 3000 ppm drift, DC.
        n = 0
        for phase in (0, .6, 1.4, 2.7, 3.8, 4.9):
            for ppm in (-3000, -320, 0, 3000):
                for sign in (-1, 1):
                    mmsi = 123456700+n
                    path.write_bytes(wave(report(mmsi), phase=phase, ppm=ppm,
                                          dc=1700*sign, amplitude=1200*sign, noise=100, seed=n))
                    ids, s = run(exe, path, "adaptive")
                    assert ids == [mmsi] and s[0]>=1 and s[3]==1 and s[4]==0, (n,phase,ppm,sign,ids,s)
                    n += 1
        print("PASS:",n,"independent CRC reports, adaptive path only, phase/polarity/DC/clock")
        # Early hardware hint can lower acquisition threshold. An actual ADC
        # correlation and full FCS are still required.
        path.write_bytes(wave(report(123456789), noise=150))
        ids,s = run(exe,path,"adaptive",100)
        assert ids==[123456789] and s[1]>=1 and s[2]==1 and s[3]==1,(ids,s)
        ids,s = run(exe,path,"both",100)
        assert ids==[123456789] and s[3]+s[4]==1,(ids,s)
        print("PASS: modem hint assists ADC synchronization, single delivery with both decoders")
        # Modem-only event cannot be a packet. Genuine 2.4 kHz tone can acquire
        # but no payload/FCS; non-matching tone must not lock even with hint.
        for f in (0,1600,2400):
            samples=[round(1200*math.sin(2*math.pi*f*i/48000)) for i in range(1500)]
            path.write_bytes(struct.pack("<"+"h"*len(samples),*samples))
            ids,s=run(exe,path,"adaptive",100)
            assert not ids,(f,ids,s)
            if f!=2400: assert s[0]==0,(f,s)
        rng=random.Random(93)
        samples=[round(rng.gauss(0,600)) for _ in range(10000)]
        path.write_bytes(struct.pack("<"+"h"*len(samples),*samples))
        ids,s=run(exe,path,"both",100)
        assert not ids,(ids,s)
        print("PASS: false modem hint/noise/CW not a valid AIS frame")
        # Repeat on same capture without caller reset; CRC delivery once/frame.
        levels=report(123450001)+[1]*40+report(123450002)
        path.write_bytes(wave(levels, noise=70))
        ids,s=run(exe,path,"both")
        assert ids==[123450001,123450002],(ids,s)
        print("PASS: reacquisition after a real packet, no duplicate targets")
        # A continuous carrier/tone must not repeatedly acquire during the
        # no-flag timeout. Count the actual candidates as well as validated P.
        tone=[round(1200*math.sin(2*math.pi*2400*i/48000)) for i in range(48000)]
        path.write_bytes(struct.pack("<"+"h"*len(tone),*tone))
        out=subprocess.check_output([exe,str(path),"adaptive"],text=True)
        assert "preambles=0 " in out and "candidates=1" in out and "frames=0 " in out,out
        # A 100-burst run, with known payloads and randomized fractional phase,
        # sample clock, polarity and DC. Exactly one verified sync per burst.
        rng=random.Random(97031)
        blocks=[]
        expected=[]
        for i in range(100):
            m=123440000+i;expected.append(m)
            dc=rng.randint(-1500,1500)
            blocks.append(struct.pack("<"+"h"*960,*[round(dc+rng.gauss(0,90)) for _ in range(960)]))
            blocks.append(wave(report(m),phase=rng.uniform(0,5),ppm=rng.uniform(-3000,3000),
                               amplitude=rng.choice((-1200,1200)),dc=dc,noise=100,seed=i))
        path.write_bytes(b"".join(blocks))
        ids,stats=run(exe,path,"adaptive")
        assert ids==expected and stats[0]==100,(len(ids),stats)
        out=subprocess.check_output([exe,str(path),"adaptive"],text=True)
        candidates=int(re.search(r"candidates=(\d+)",out).group(1))
        print("PASS: 100 bursts, confirmed P=100, CRC=100, candidates=",candidates,flush=True)
        assert candidates==100,out

        if "--benchmark" in sys.argv[2:]:
            for noise in (250,400,550,700):
                counts=[0]*4
                for i in range(80):
                    m=123450000+i
                    path.write_bytes(wave(report(m),phase=(i%10)*.47,
                                          ppm=(-3000,-320,0,3000)[i%4],
                                          dc=1500 if i%2 else -1500,noise=noise,seed=i))
                    for j,(mode,hint) in enumerate((("baseline",None),("adaptive",None),("both",None),("both",120))):
                        ids,_=run(exe,path,mode,hint)
                        counts[j]+=(ids==[m])
                print("BENCH noise",noise,"baseline/adaptive/both/both+hint",counts,"/80")
                assert counts[2]>=counts[0],(noise,counts)
    return 0
if __name__=="__main__":
    raise SystemExit(main())
