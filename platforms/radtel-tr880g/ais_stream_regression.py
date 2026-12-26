"""Exact payload regression on real independent PA5 windows.
Default: small frozen fixture, required in CI; --capture: full external archive.
The fixture records known misses separately; no claim that CRC alone is truth.
"""
import argparse
import array
import base64
import collections
import gzip
import json
import struct
import subprocess
import sys
from pathlib import Path
from ais_rsse_regression import inputs
from ais_record_read import frames, unpack_adc

HERE = Path(__file__).resolve().parent
def run(exe, windows, mode=None, block=None):
    stream = bytearray()
    for seq, pcm in windows:
        stream.extend(struct.pack("<HH", seq, len(pcm)//2))
        stream.extend(pcm)
    r = subprocess.run([str(exe.resolve())]+([mode] if mode else [])+(["--block",str(block)] if block else []),
                       input=stream, stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=True)
    by = collections.defaultdict(set)
    for line in r.stdout.decode().splitlines():
        seq, *fields = line.split(",")
        by[int(seq)].add(fields[-1])
    return by

def captures(paths):
    for path in paths:
        for name, blob in inputs(path):
            windows = []
            for meta, frame in frames(bytearray(blob)):
                pcm = array.array("H", unpack_adc(meta, frame))
                if sys.byteorder != "little":
                    pcm.byteswap()
                windows.append((meta["seq"], pcm.tobytes()))
            if not windows:
                raise ValueError(f"No valid windows: {name}")
            yield name, windows

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("stream", type=Path)
    p.add_argument("mlse", type=Path)
    p.add_argument("--block", type=int, default=128, choices=(128,256,512))
    p.add_argument("--capture", type=Path, nargs="+")
    p.add_argument("--fixture", type=Path, default=HERE/"ais-real-fixture.json")
    p.add_argument("--require-no-loss", action="store_true", help="acceptance: require all live legacy payloads in shared mode")
    p.add_argument("--write-fixture", action="store_true", help="explicit local baseline creation only")
    a = p.parse_args()
    total = collections.Counter()
    selected = []
    kinds = collections.Counter()
    per_source = set()
    if a.capture:
        for name, windows in captures(a.capture):
            reference = run(a.mlse, windows)
            legacy = run(a.stream, windows, "--legacy", a.block)
            shared = run(a.stream, windows, block=a.block)
            counts = collections.Counter()
            for seq, pcm in windows:
                r, l, s = reference[seq], legacy[seq], shared[seq]
                counts.update(windows=1, reference=len(r), legacy=len(l), shared=len(s),
                              lost_legacy=len(l-s), extra_shared=len(s-l), lost_reference=len(r-s))
                # Small representative real-air fixture: decoded by both,
                # legacy-only, shared-only, offline-only, and noise windows.
                kind = "legacy-only" if l-s else "shared-only" if s-l else "both" if l&s else "offline-only" if r else "quiet"
                if a.write_fixture and len(windows)>=500 and kinds[kind]<3 and (name,kind) not in per_source and len(pcm)<=16000:
                    kinds[kind]+=1
                    per_source.add((name,kind))
                    selected.append(dict(source=name, seq=seq, kind=kind,
                        pcm=base64.b64encode(gzip.compress(pcm,mtime=0)).decode(),
                        reference=sorted(r), legacy=sorted(l), shared=sorted(s)))
            print(name, dict(counts), flush=True)
            total.update(counts)
        print("TOTAL", dict(total), flush=True)
        if a.write_fixture:
            # Do not silently bless an empty or entirely non-decoding baseline.
            assert selected and kinds["both"] and kinds["legacy-only"], kinds
            a.fixture.write_text(json.dumps(dict(format=1, cases=selected), indent=2)+"\n")
        if a.require_no_loss and total["lost_legacy"]:
            raise SystemExit("FAIL: shared decoder loses legacy packets")
        return
    if a.write_fixture:
        p.error("--write-fixture requires --capture")
    data=json.loads(a.fixture.read_text())
    assert data["format"]==1 and data["cases"]
    windows=[(i, gzip.decompress(base64.b64decode(c["pcm"]))) for i,c in enumerate(data["cases"],1)]
    reference=run(a.mlse,windows)
    legacy=run(a.stream,windows,"--legacy",a.block)
    shared=run(a.stream,windows,block=a.block)
    for i,c in enumerate(data["cases"],1):
        for label,actual in (("reference",reference[i]),("legacy",legacy[i]),("shared",shared[i])):
            missing=set(c[label])-actual
            if missing:
                raise AssertionError(f'{c["source"]}:{c["seq"]} {label} regression: {sorted(missing)}')
        total.update(windows=1, reference=len(reference[i]),legacy=len(legacy[i]),shared=len(shared[i]),
                     lost_legacy=len(legacy[i]-shared[i]),lost_reference=len(reference[i]-shared[i]))
    assert total["reference"] and total["legacy"] and total["shared"], total
    print("PASS real PA5 baseline; known misses are not waived from the report:",dict(total))
    if a.require_no_loss and total["lost_legacy"]:
        raise SystemExit("FAIL: shared decoder loses legacy packets")

if __name__=="__main__":
    main()
