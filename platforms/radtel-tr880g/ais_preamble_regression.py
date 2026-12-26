"""Standalone PA5 preamble regression: measured timing, polarity and
known-negative tones. Optional external AIS_4SPS_PLUS18 corpus.
No decoder, no radio, no artificial padding in real-window replay.
"""
import argparse
import base64
import collections
import csv
import gzip
import json
import math
import random
import struct
import subprocess
from pathlib import Path

HERE = Path(__file__).resolve().parent

def run(exe, raw, block=None):
    cmd = [str(exe.resolve())] + ([str(block)] if block else [])
    r = subprocess.run(cmd, input=raw, stdout=subprocess.PIPE,
                       stderr=subprocess.PIPE, check=True)
    return list(csv.reader(r.stdout.decode().splitlines())), r.stderr.decode().strip()

def negatives(sps):
    rng = random.Random(42)
    out = bytearray()
    for i in range(200):
        n = 4096
        kind = i % 5
        dc = rng.randrange(1000, 3000)
        amp = rng.uniform(5, 300)
        phase = rng.uniform(0, math.tau)
        samples = []
        for j in range(n):
            # Maintain deterministic random-number usage across versions.
            values = [dc, dc+rng.gauss(0, amp),
                      dc+amp*math.sin(math.tau*j/(4*sps)+phase)+rng.gauss(0, amp*.1),
                      dc+.02*j+rng.gauss(0, amp*.25),
                      dc+amp*(j%40==0)+rng.gauss(0, amp*.1)]
            samples.append(max(0, min(4095, round(values[kind]))))
        out += struct.pack("<HH", i+1, n) + struct.pack(f"<{n}H", *samples)
    return bytes(out)

def fixture():
    cases = json.loads((HERE/"ais-real-fixture.json").read_text())["cases"]
    out = bytearray()
    for i, c in enumerate(cases, 1):
        pcm = gzip.decompress(base64.b64decode(c["pcm"]))
        out += struct.pack("<HH", i, len(pcm)//2) + pcm
    return bytes(out)

def check(name, reference, raw, args):
    assert reference, name
    expect = {(r[0],r[-1]) for r in reference}
    for block in (64, 128, 256):
        rows, stats = run(args.detector, raw, block)
        by = collections.defaultdict(list)
        for r in rows:
            assert len(r)==14, r
            by[r[0]].append(r)
        # Match *every* reference row, including duplicate payloads at
        # different reported times. Two samples is a separate timing bound.
        hit = set()
        matched = strong = 0
        err = []
        latency = []
        for r in reference:
            st = int(r[1])
            candidate = min(by[r[0]], key=lambda a:abs(int(a[1])-st), default=None)
            assert candidate is not None, (name, block, r[0], "no candidate")
            delta = abs(int(candidate[1])-st)/65536
            assert delta<=2, (name, block, r[0], "timing", delta)
            assert candidate[3]==r[3], (name, block, r[0], "polarity")
            hit.add((r[0],r[-1]));matched+=1;strong+=int(candidate[11])
            err.append(delta)
            latency.append((int(candidate[4])-st/65536)*1000 /
                           (38402 if args.rate==4 else 47985))
        assert hit==expect
        if args.strict:
            strict,_ = run(args.strict, raw, block)
            assert rows==strict, (name, block, "fast/strict candidate mismatch")
        print(f"{name} block={block}: reference={len(expect)} rows={matched} "
              f"candidates={len(rows)} strong={strong}/{matched} "
              f"max_error_samples={max(err):.3f} "
              f"max_available_delay_ms={max(latency):.3f} {stats}", flush=True)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("detector",type=Path)
    p.add_argument("--strict",type=Path)
    p.add_argument("--rate",required=True,type=int,choices=(4,5))
    p.add_argument("--mlse",type=Path,help="5 SPS offline reference executable")
    p.add_argument("--corpus",type=Path,help="extracted AIS_4SPS_PLUS18 directory")
    args=p.parse_args()
    rows,stats=run(args.detector,negatives(args.rate),128)
    assert not rows, ("known-negative detections",len(rows))
    print(f"PASS {args.rate} SPS: 200 known-negative windows, no confirmations; {stats}",flush=True)
    if args.rate==5:
        if not args.mlse:p.error("--rate 5 requires --mlse (real fixture)")
        raw=fixture()
        reference,_=run(args.mlse,raw)
        check("real 5 SPS fixture",reference,raw,args)
    if args.corpus:
        assert args.rate==4
        for name in ("historical","real_plus18"):
            path=args.corpus/name
            files=list(path.glob("*.input"));assert len(files)==1
            reference=list(csv.reader((path/"reference_after.csv").read_text().splitlines()))
            check(name,reference,files[0].read_bytes(),args)
if __name__=="__main__":
    main()
