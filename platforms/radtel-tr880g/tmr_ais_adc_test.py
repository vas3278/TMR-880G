"""Independent synthetic RF-discriminator replay through the production ADC executor."""
import pathlib
import random
import struct
import subprocess
import sys
import tempfile
from ais_replay_test import report, wave
with tempfile.TemporaryDirectory() as d:
    p = pathlib.Path(d) / "adc.u16le"
    pcm = wave(report(123456789), amplitude=12000, noise=1000)
    vals = [max(0, min(4095, 2048 + v[0] // 16)) for v in struct.iter_unpack("<h", pcm)]
    p.write_bytes(struct.pack("<" + "H" * len(vals), *vals))
    # Idealized CMX discriminator levels, NOT simulated or measured CMX RF.
    # 9600 Hz source and irregular host polls with unknown phase. A corrupted
    # packet and a split packet must not become successful CRC reports.
    levels=report(123456789)
    bad=levels.copy();bad[100]*=-1
    rng=random.Random(44)
    t=0;rows=[]
    for k,seq in enumerate((levels,bad,levels)):
        start=t
        duration=len(seq)*1250/12
        while t-start<duration:
            index=int((t-start)*12/1250)
            if k!=2 or not (75<=index<=110):
                rows.append(f"{t} {int(seq[index]>0)}\n")
            t+=rng.randint(44,79)
        t+=1800
    mod=pathlib.Path(d)/"cmx.txt";mod.write_text("".join(rows))
    subprocess.run([sys.argv[1], str(p), str(mod)], check=True)

