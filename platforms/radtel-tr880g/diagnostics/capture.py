"""RT880G diagnostic capture; separate from TMRadio harvester."""
import argparse
import datetime
import json
from pathlib import Path
import time

def main():
    import serial
    p = argparse.ArgumentParser()
    p.add_argument("port")
    p.add_argument("--baud", type=int, default=115200)
    args = p.parse_args()
    stem = Path(__file__).resolve().parent / ("RT880G_DIAG_" + datetime.datetime.now().strftime("%Y%m%d_%H%M%S_%f"))
    with serial.Serial(args.port, args.baud, timeout=0.25) as port, stem.with_suffix(".log").open("xb") as raw, stem.with_suffix(".jsonl").open("x", encoding="utf-8") as parsed:
        print(stem)
        buf = bytearray()
        try:
            while True:
                chunk = port.read(4096)
                if not chunk:
                    continue
                raw.write(chunk)
                raw.flush()
                buf.extend(chunk)
                while b"\n" in buf:
                    line, _, rest = buf.partition(b"\n")
                    buf = bytearray(rest)
                    try:
                        obj = json.loads(line)
                        if not isinstance(obj, dict):
                            raise ValueError("not object")
                    except (ValueError, UnicodeError):
                        obj = {"event": "unparsed", "raw_hex": line.hex()}
                    obj["pc_monotonic_ns"] = time.monotonic_ns()
                    parsed.write(json.dumps(obj, ensure_ascii=False) + "\n")
                    parsed.flush()
                    print(line.decode("utf-8", errors="replace"))
                if len(buf) > 65536:
                    parsed.write(json.dumps({"event":"oversize_partial","raw_hex":buf.hex()})+"\n")
                    parsed.flush()
                    buf.clear()
        except KeyboardInterrupt:
            pass
        finally:
            if buf:
                parsed.write(json.dumps({"event":"partial","raw_hex":buf.hex()})+"\n")

if __name__ == "__main__":
    main()
