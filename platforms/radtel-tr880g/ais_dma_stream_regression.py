"""4 SPS end-to-end DMA stream regression; 128 is the normal block size.
The real archive remains external. Synthetic packets exercise all DMA
alignments, both polarities, bit stuffing and independent CRC verification."""
import argparse
import csv
import random
import re
import struct
import subprocess
from pathlib import Path
from ais_preamble_regression import negatives

HERE = Path(__file__).resolve().parent


def fcs(data):
    c = 0xffff
    for x in data:
        c ^= x
        for _ in range(8):
            c = (c >> 1) ^ (0x8408 if c & 1 else 0)
    return (c ^ 0xffff).to_bytes(2, "little")


def synthetic(message_type=1, short_tail=False, bad_fcs=False):
    p = (HERE / "ais_mlse_model4.h").read_text()
    model = [list(map(int, m.split(","))) for m in re.findall(
        r"\{(-?\d+,-?\d+,-?\d+,-?\d+)\}",
        p.split("ml_t[128][4]=")[1].split("};")[0])]
    known = list(map(int, re.search(r"ml_known\[43\]=\{([^}]+)", p)[1].split(",")))[:40]
    rng = random.Random(4086)
    out = bytearray()
    expect = set()
    for off in range(128):
        for pol in (-1, 1):
            # Types 1, 4 and 11 have 21 octets + two FCS octets.
            data = bytes([message_type << 2]) + bytes(rng.randrange(256) for _ in range(20))
            raw = data + fcs(data)
            if bad_fcs:
                raw = raw[:-1] + bytes([raw[-1] ^ 1])
            lev = known.copy()
            ones = 0
            for v in raw:
                for j in range(8):
                    if ones == 5:
                        lev.append(-lev[-1])
                        ones = 0
                    b = (v >> j) & 1
                    ones = ones + 1 if b else 0
                    lev.append(lev[-1] if b else -lev[-1])
            if ones == 5:
                lev.append(-lev[-1])
            for j in range(8):
                lev.append(lev[-1] if (0x7e >> j) & 1 else -lev[-1])
            wave = []
            n = len(lev)
            for t in range(n):
                h = 0
                for j in range(-3, 4):
                    h = (h << 1) | (lev[min(n-1, max(0, t+j))] > 0)
                wave.extend(model[h])
            period = 263219 / 65536
            y = [2004] * (300 + off)
            for i in range(round(n * period)):
                z = i * 4 / period - .5
                k = int(z)
                if z < 0:
                    v = wave[0]
                elif k >= len(wave) - 1:
                    v = wave[-1]
                else:
                    v = wave[k] + (wave[k+1]-wave[k]) * (z-k)
                y.append(round(2004 + pol * v / 32))
            if short_tail:
                # Stop at the first complete DMA boundary after the flag
                # and interpolation guard, not a full trellis lookahead.
                y += [2004] * ((-(len(y) + 8)) % 128 + 8)
            else:
                y += [2004] * 250
            i = len(expect) + 1
            expect.add((str(i), raw.hex()))
            out += struct.pack("<HH", i, len(y)) + struct.pack(f"<{len(y)}H", *y)
    return bytes(out), expect


def run(exe, raw, block=128, mode="s"):
    result = subprocess.run([str(exe.resolve()), str(block), mode],
                            input=raw, capture_output=True, check=True)
    stats = {k:int(v) for k,v in re.findall(r"(\w+)=(\d+)", result.stderr.decode())}
    rows = list(csv.reader(result.stdout.decode().splitlines()))
    assert not stats["gaps"] and not stats["busy"] and not stats["fallback_overwritten"], stats
    streamed = {(r[0],r[1]):r for r in rows if r[3] == "S"}
    for r in rows:
        assert len(r) == 7, r
        if r[2] == "2":
            payload = bytes.fromhex(r[-1])
            assert 7 <= len(payload) <= 80 and fcs(payload[:-2]) == payload[-2:], r
        if r[3] == "F":
            assert streamed[r[0],r[1]][2] != "2", ("fallback after success", r)
            assert int(r[4]) >= int(streamed[r[0],r[1]][4]), ("fallback before failure",r)
    assert stats["candidates"] == stats["stream_ok"] + stats["stream_failed"]
    assert stats["fallback_attempts"] == (stats["stream_failed"] if "f" in mode else 0)
    return rows, stats


def pairs(rows, mode=None):
    return {(r[0],r[-1]) for r in rows if r[2]=="2" and (mode is None or r[3]==mode)}


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("exe",type=Path)
    p.add_argument("--corpus",type=Path)
    p.add_argument("--full-view",action="store_true",help="also compare against nonmoving replay")
    a=p.parse_args()
    raw,expect=synthetic()
    for block in (64,128,256):
        rows,stats=run(a.exe,raw,block)
        assert pairs(rows)==expect, (block,expect-pairs(rows),pairs(rows)-expect)
        print(f"PASS synthetic block={block}: {len(expect)} CRC-valid packets",flush=True)
    rows,_=run(a.exe,negatives(4))
    assert not pairs(rows)
    print("PASS 200 known-negative windows",flush=True)
    if a.corpus:
        for name in ("historical","real_plus18"):
            d=a.corpus/name
            raw=next(d.glob("*.input")).read_bytes()
            ref={(r[0],r[-1]) for r in csv.reader((d/"reference_after.csv").read_text().splitlines())}
            rows,stats=run(a.exe,raw,128,"f")
            all_valid=pairs(rows)
            stream=pairs(rows,"S")
            assert ref<=all_valid, (name,ref-all_valid)
            if a.full_view:
                full,_=run(a.exe,raw,128,"fw")
                assert pairs(full)==all_valid and pairs(full,"S")==stream
            print(f"{name}: streaming {len(ref&stream)}/{len(ref)}, "
                  f"fallback {len(ref-stream)}, additional {len(all_valid-ref)}, {stats}",flush=True)

if __name__=="__main__":
    main()
