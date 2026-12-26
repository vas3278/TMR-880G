"""Paired long-window vs dual-window acquisition on synthetic discriminator.
Not a radio capture or an RF sensitivity measurement."""
import math
import pathlib
import random
import sys
import tempfile
from ais_dynamic_test import random_report, pcm, samples
from ais_replay_test import wave
from ais_adaptive_test import run

def main():
    exe = sys.argv[1]
    rng = random.Random(55032)
    with tempfile.TemporaryDirectory() as td:
        p = pathlib.Path(td) / "short.s16le"
        for lost in (0, 4, 8, 10, 12, 14):
            count = [0, 0]
            for i in range(64):
                m = 246800000 + i
                base = samples(wave(random_report(m, rng), amplitude=1200,
                                    noise=0, phase=rng.uniform(0, 5),
                                    ppm=rng.uniform(-1000, 1000)))
                # Noise precedes the burst; early training is obscured,
                # but the flag and all data remain intact.
                signal = [rng.gauss(0, 100) for _ in range(rng.randint(80, 250))]
                signal += [rng.gauss(0, 100) + x*(j >= 5*(4+lost))
                           for j,x in enumerate(base)]
                p.write_bytes(pcm(signal))
                for j,mode in enumerate(("adaptive-long", "adaptive")):
                    ids,_ = run(exe,p,mode)
                    assert ids in ([],[m]), (mode,lost,ids)
                    count[j] += ids == [m]
            print("TRAINING LOST", lost, "long/dual", count, "/64", flush=True)
            assert count[1] >= 60 and count[1] >= count[0], (lost,count)
            if lost == 14:
                assert count[1] >= count[0]+40, count
        # Independent holdout: different DC, sign, clock and noise,
        # randomized early attenuation and pathological tone only.
        rng = random.Random(919220)
        count = [0, 0]
        for i in range(80):
            m = 247800000+i
            dc = rng.uniform(-1800,1800)
            sigma = rng.uniform(90,230)
            lost = rng.randint(8,14)
            base = samples(wave(random_report(m,rng), amplitude=rng.choice((-1200,1200)),
                                phase=rng.uniform(0,5), ppm=rng.uniform(-3000,3000)))
            signal = [dc+rng.gauss(0,sigma) for _ in range(rng.randint(120,400))]
            signal += [dc+rng.gauss(0,sigma)+x*(j >= 5*(4+lost))
                       for j,x in enumerate(base)]
            p.write_bytes(pcm(signal))
            for j,mode in enumerate(("adaptive-long","adaptive")):
                ids,_ = run(exe,p,mode)
                assert ids in ([],[m]), (mode,ids)
                count[j] += ids == [m]
        print("INDEPENDENT HOLDOUT long/dual",count,"/80",flush=True)
        assert count[1] >= 65 and count[1] >= count[0]+8, count
        for freq in (0,1600,2400,3200):
            p.write_bytes(pcm([1200*math.sin(2*math.pi*freq*i/48000)+rng.gauss(0,120)
                               for i in range(16000)]))
            assert not run(exe,p,"adaptive")[0]
        bad = random_report(247899999,rng,True)
        good = random_report(247899998,rng)
        p.write_bytes(wave(bad+[1]*20+good,noise=100,phase=2.7))
        assert run(exe,p,"adaptive")[0] == [247899998]
        print("PASS: clipped training, independent holdout, tones, CRC and reacquisition")

if __name__ == "__main__":
    main()
