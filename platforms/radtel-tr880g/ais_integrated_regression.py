"""Regression through the production 4 SPS packed ring and live admission path."""
import argparse
import csv
import re
import subprocess
from pathlib import Path
from ais_dma_stream_regression import fcs, synthetic, negatives


def run(exe, raw, mode, finish):
    p = subprocess.run([str(exe.resolve()), mode, finish], input=raw,
                       capture_output=True, check=True)
    stats = {k:int(v) for k,v in re.findall(r"(\w+)=(\d+)", p.stderr.decode())}
    rows = list(csv.reader(p.stdout.decode().splitlines()))
    for r in rows:
        assert len(r) == 2, r
        payload = bytes.fromhex(r[1])
        assert fcs(payload[:-2]) == payload[-2:], r
    assert not any(stats[k] for k in ("drops","gaps","overflow","lost")), stats
    assert stats["accepted"] == len(rows) == stats["stream"]+stats["fallback"]
    return {tuple(r) for r in rows}, stats


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe",type=Path)
    parser.add_argument("--corpus",type=Path)
    parser.add_argument("--native",type=Path,action="append",default=[],
                        help="native 4 SPS replay file; repeat for disjoint window IDs")
    parser.add_argument("--native-reference",type=Path,
                        help="independent reference CSV (first column window ID, last payload+FCS)")
    a = parser.parse_args()
    if bool(a.native) != bool(a.native_reference):
        parser.error("--native and --native-reference must be supplied together")
    subprocess.run([str(a.exe.resolve()),"--selftest"],check=True)
    raw, expected = synthetic()
    negative_raw = negatives(4)  # deterministic fixture, build once for all modes
    for mode in ("shared","exclusive","wrap"):
        cur, stats = run(a.exe,raw,mode,"live")
        assert cur == expected and stats["fallback"] == 0, (mode,stats,expected-cur)
        print(f"PASS {mode}: {len(cur)} alignments/polarities, streaming only")
        cur, stats = run(a.exe,negative_raw,mode,"final")
        assert not cur, (mode,stats,cur)
        print(f"PASS {mode}: 200 negative windows")
    for message_type in (1, 4, 11):
        raw, expected = synthetic(message_type, short_tail=True)
        cur, stats = run(a.exe,raw,"shared","live")
        assert cur == expected and stats["fallback"] == 0, (message_type,stats,expected-cur)
        print(f"PASS type {message_type}: {len(cur)} complete short-tail packets, streaming only")
    raw, _ = synthetic(4, short_tail=True, bad_fcs=True)
    cur, stats = run(a.exe,raw,"shared","live")
    assert not cur, (stats,cur)
    print("PASS 256 short-tail packets with invalid FCS rejected")
    if a.corpus:
        for name in ("historical","real_plus18"):
            d = a.corpus/name
            raw = next(d.glob("*.input")).read_bytes()
            ref = {(r[0],r[-1]) for r in csv.reader((d/"reference_after.csv").read_text().splitlines())}
            for mode, finish in (("shared","final"),("exclusive","final"),("shared","live")):
                cur, stats = run(a.exe,raw,mode,finish)
                if finish=="final":
                    assert ref<=cur, (name,mode,ref-cur)
                print(f"{name} {mode} {finish}: matched={len(ref&cur)}/{len(ref)} "
                      f"missing={len(ref-cur)} additional={len(cur-ref)} {stats}",flush=True)

    if a.native:
        raw = b"".join(p.read_bytes() for p in a.native)
        ref = {(r[0],r[-1]) for r in csv.reader(a.native_reference.read_text().splitlines())}
        for mode in ("shared","exclusive"):
            for finish in ("live","final"):
                cur, stats = run(a.exe,raw,mode,finish)
                print(f"native {mode} {finish}: matched={len(ref&cur)}/{len(ref)} "
                      f"missing={len(ref-cur)} additional={len(cur-ref)} {stats}",flush=True)
                if ref-cur:
                    print("missing:", sorted(ref-cur),flush=True)
                if cur-ref:
                    print("additional:", sorted(cur-ref),flush=True)

if __name__=="__main__":
    main()
