"""Independent synthetic RF-discriminator replay through the production ADC executor."""
import pathlib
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
    subprocess.run([sys.argv[1], str(p)], check=True)
