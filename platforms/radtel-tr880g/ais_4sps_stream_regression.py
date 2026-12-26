"""Reproduce the external AIS_4SPS_PLUS18 corpus experiment.
Input is the extracted, unmodified user-provided archive, not included here.
Run a replay executable built with -DRT_ML_SPS=4; physical ADC stays 5 SPS.
"""
import argparse
import csv
from pathlib import Path
import subprocess
import time

def pairs(raw):
    return {(int(row[0]), row[-1]) for row in csv.reader(raw.splitlines())}

def replay(exe, path, block, legacy):
    args = [str(exe.resolve()), "--block", str(block)]
    if legacy:
        args.append("--legacy")
    t = time.perf_counter()
    with path.open("rb") as f:
        r = subprocess.run(args, stdin=f, stdout=subprocess.PIPE,
                           stderr=subprocess.PIPE, check=True, text=True)
    stats = list(csv.reader(r.stderr.splitlines()))
    assert stats and all(len(row) == 6 for row in stats)
    return pairs(r.stdout), len(stats), sum(int(row[4]) for row in stats), sum(int(row[5]) for row in stats), time.perf_counter()-t

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("stream", type=Path)
    p.add_argument("corpus", type=Path)
    p.add_argument("--block", default=256, choices=(128,256,512), type=int)
    args = p.parse_args()
    for name in ("historical", "real_plus18"):
        data = args.corpus / name
        inputs = list(data.glob("*.input"))
        assert len(inputs) == 1, inputs
        ref = pairs((data/"reference_after.csv").read_text())
        old, n0, _, _, t0 = replay(args.stream, inputs[0], args.block, True)
        new, n1, tries, early, t1 = replay(args.stream, inputs[0], args.block, False)
        assert n0 == n1 and n0 > 0 and old and ref
        missing, extra = old-new, new-ref
        print(f"{name}: windows={n1} ref={len(ref)} legacy={len(old)} shared={len(new)} "
              f"lost_legacy={len(missing)} outside_reference={len(extra)} "
              f"short={early}/{tries} elapsed={t0:.3f}/{t1:.3f}s", flush=True)
        assert not missing and not extra, (sorted(missing), sorted(extra))
        assert early, "short decode never succeeded"
if __name__ == "__main__":
    main()
