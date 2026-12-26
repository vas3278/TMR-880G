"""Compare adaptive RSSE to frozen full-precision C on raw PA5 recordings.
Run the same executable in both modes. All previous CRC-valid frame bytes
must still appear in the same recorded window. Extra CRC passes are reported,
not asserted to be independently verified transmissions.
"""
import argparse
import array
import subprocess
import struct
import sys
import time
import zipfile
from pathlib import Path
from ais_record_read import frames, unpack_adc


def inputs(path):
    if path.suffix.lower() == ".zip":
        with zipfile.ZipFile(path) as archive:
            for name in sorted(archive.namelist()):
                if name.startswith("raw/") and name.endswith(".bin"):
                    yield name, archive.read(name)
    else:
        yield path.name, path.read_bytes()


def replay(exe, stream, reference):
    args = [str(exe.resolve())] + (["--reference"] if reference else [])
    begin = time.perf_counter()
    result = subprocess.run(args, input=stream, stdout=subprocess.PIPE, check=True)
    elapsed = time.perf_counter() - begin
    packets = set()
    for line in result.stdout.decode().splitlines():
        seq, _, _, _, _, payload = line.split(",")
        packets.add((int(seq), bytes.fromhex(payload)))
    return packets, elapsed, result.stdout


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path)
    parser.add_argument("capture", type=Path, nargs="+")
    parser.add_argument("--exact-baseline", type=Path, help="Previous trellis and fit oracle; require identical output in full and adaptive modes")
    args = parser.parse_args()
    baseline = adaptive = missing = extra = windows_total = 0
    base_seconds = adaptive_seconds = 0.
    for path in args.capture:
        for name, blob in inputs(path):
            stream = bytearray()
            windows = 0
            for meta, frame in frames(bytearray(blob)):
                samples = array.array("H", unpack_adc(meta, frame))
                if sys.byteorder != "little":
                    samples.byteswap()
                stream.extend(struct.pack("<HH", meta["seq"], meta["n"]))
                stream.extend(samples.tobytes())
                windows += 1
            if not windows:
                raise ValueError(f"No valid recording frames: {name}")
            old, t0, full_output = replay(args.exe, stream, True)
            new, t1, output = replay(args.exe, stream, False)
            if args.exact_baseline:
                _, _, uncached = replay(args.exact_baseline, stream, False)
                _, _, full_uncached = replay(args.exact_baseline, stream, True)
                if output != uncached or full_output != full_uncached:
                    raise AssertionError(f"Optimized trellis changed replay output: {name}")
            miss, added = old-new, new-old
            print(f"{name}: windows={windows} reference={len(old)} adaptive={len(new)} "
                  f"lost={len(miss)} extra={len(added)} seconds={t0:.3f}/{t1:.3f}", flush=True)
            for seq, payload in sorted(miss):
                print(f"  MISSING {seq}:{payload.hex()}", flush=True)
            windows_total += windows
            baseline += len(old)
            adaptive += len(new)
            missing += len(miss)
            extra += len(added)
            base_seconds += t0
            adaptive_seconds += t1
    print(f"TOTAL windows={windows_total} reference={baseline} adaptive={adaptive} "
          f"lost={missing} extra={extra} seconds={base_seconds:.3f}/{adaptive_seconds:.3f} "
          f"speedup={base_seconds/max(adaptive_seconds,1e-9):.2f}x")
    if args.exact_baseline:
        print("PASS: previous and optimized full/adaptive replay outputs byte-identical (including metadata)")
    if not baseline or missing:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
