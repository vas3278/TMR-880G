"""4 SPS DMA-block detector regression. No artificial padding of real input.
Run on the executable built from ais_preamble{,_block,_block_replay}.c.
Optional --corpus points at the extracted AIS_4SPS_PLUS18 directory.
Optional --payload tests the offline CRC-valid handoff, not DMA decode latency.
"""
import argparse
import collections
import csv
from pathlib import Path
import re
import struct
import subprocess
from ais_preamble_regression import negatives

HERE = Path(__file__).resolve().parent
BLOCKS = (64, 128, 256)


def run(exe, raw, block, mode="qm"):
    r = subprocess.run([str(exe.resolve()), str(block), mode], input=raw,
                       capture_output=True, check=True)
    stats = dict(re.findall(r"(\w+)=(\d+)", r.stderr.decode()))
    assert int(stats["gaps"]) == 0, stats
    return list(csv.reader(r.stdout.decode().splitlines())), stats


def pack(i, y):
    return struct.pack("<HH", i, len(y)) + struct.pack(f"<{len(y)}H", *y)


def synthetic():
    # Coherent 2.4 kHz training-like interference, no opening flag,
    # then the frozen valid training+flag waveform in the same epoch.
    # Both polarities and EVERY offset relative to the 256-sample DMA.
    a = list(map(int, re.search(r"ml_preamble\[129\]=\{([^}]+)",
                               (HERE/"ais_mlse_model4.h").read_text())[1].split(",")))
    tone = a[32:48]*16
    raw = bytearray()
    expect = {}
    for off in range(256):
        for pol in (-1, 1):
            i = len(expect)+1
            p = 300+off+len(tone)+80
            y = ([2048]*(300+off) + [2048+pol*3*x for x in tone] +
                 [2048]*80 + [2048+pol*3*x for x in a] + [2048]*350)
            raw += pack(i,y)
            expect[str(i)] = p, pol
    # Training without flag, end-of-epoch truncation; never emit from padding.
    for off in range(32):
        raw += pack(1000+off,[2048]*(300+off)+[2048+3*x for x in a[:96]])
    return raw, expect


def signatures(rows):
    # Exclude only the time at which the last DMA block became available.
    return [r[:4]+r[5:] for r in rows]


def check_corpus(name, raw, ref, exe):
    first = None
    for block in BLOCKS:
        rows, stats = run(exe,raw,block)
        if first is None:
            first = signatures(rows)
        assert signatures(rows) == first, (name, block, "DMA partition changed candidates")
        # A second replay uses the whole recording, rather than a bounded
        # retained window. Results must be identical.
        full, _ = run(exe,raw,block,"q")
        assert full == rows, (name, block, "history retention changed result")
        by = collections.defaultdict(list)
        for i,r in enumerate(rows):
            by[r[0]].append((i,r))
        hit = set()
        lat = []
        err = []
        for t in ref:
            m = [(i,r) for i,r in by[t[0]] if r[3]==t[3] and
                 abs(int(r[1])-int(t[1]))<=2*65536]
            assert m, (name, block, "miss", t)
            hit.update(i for i,_ in m)
            i,r = min(m,key=lambda a:abs(int(a[1][1])-int(t[1])))
            err.append(abs(int(r[1])-int(t[1]))/65536)
            lat.append((int(r[4])-(int(t[1])+40*263219)/65536)/38.402)
        print(f"{name} block={block} rows={len(ref)} missed=0 "
              f"candidates={len(rows)} additional={len(rows)-len(hit)} "
              f"max_error_samples={max(err):.3f} max_flag_delay_ms={max(lat):.3f} {stats}",
              flush=True)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("detector",type=Path)
    p.add_argument("--corpus",type=Path)
    p.add_argument("--payload",type=Path)
    a = p.parse_args()
    raw, expect = synthetic()
    for b in BLOCKS:
        rows, stats = run(a.detector,raw,b)
        assert len(rows)==len(expect), (b,len(rows),len(expect))
        for r in rows:
            pos,pol=expect[r[0]]
            assert abs(int(r[13])-pos)<=2 and int(r[3])==pol, r
        assert len({r[0] for r in rows})==len(expect)
        assert not run(a.detector,negatives(4),b)[0]
        print(f"PASS block={b}: 512 interference-then-flag offsets, 32 truncated "
              "training sequences, 200 known-negative windows",flush=True)
    if a.corpus:
        for name in ("historical","real_plus18"):
            d=a.corpus/name
            raw=next(d.glob("*.input")).read_bytes()
            ref=list(csv.reader((d/"reference_after.csv").read_text().splitlines()))
            check_corpus(name,raw,ref,a.detector)
            if a.payload:
                rows,_=run(a.payload,raw,256,"qmd")
                expected={(r[0],r[-1]) for r in ref}
                actual={(r[0],r[-1]) for r in rows}
                assert expected==actual, (name,expected-actual,actual-expected)
                print(f"{name} payload: {len(actual)} unique CRC-valid pairs, "
                      f"{sum(r[-2]=='1' for r in rows)}/{len(rows)} quick rows",
                      flush=True)
if __name__=="__main__":
    main()
