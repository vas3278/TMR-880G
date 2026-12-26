"""Replay a recorded AISREC1 capture against each SQL setting (host only).
Build ais_sql_replay.c with the normal TMR AIS host sources (see AIS-SQL-RU.md).
The radio receives only the PA5 samples and the timestamped NOISE readings.
This is not a simulation of RF sensitivity or the newer offline Viterbi.
"""
import argparse
import array
import csv
import struct
import subprocess
import tempfile
from pathlib import Path
from ais_record_read import frames, unpack_adc

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("recordings", type=Path, nargs="+")
    parser.add_argument("--levels", type=int, nargs="+", default=list(range(10)), choices=range(10))
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        fpath = Path(tmp) / "samples.bin"
        for source in args.recordings:
            with fpath.open("wb") as f:
                for m, frame in frames(bytearray(source.read_bytes())):
                    f.write(struct.pack("<3H", m["seq"], m["n"], m["rows"]))
                    pcm = array.array("H", unpack_adc(m, frame))
                    import sys
                    if sys.byteorder != "little":
                        pcm.byteswap()
                    f.write(pcm.tobytes())
                    for r in m["bk"]:
                        f.write(struct.pack("<2H", r[2], r[3]))
            print(source.name, "SQL;OK;BAD;SKIP;N?;INCOMPLETE;CANDIDATES")
            for level in args.levels:
                raw = subprocess.check_output([str(args.executable.resolve()), str(fpath), str(level)], text=True)
                rows = [list(map(int, row)) for row in csv.reader(raw.splitlines())]
                print(";".join(map(str, [level] + [sum(r[i] for r in rows) for i in range(1, 7)])))
if __name__ == "__main__":
    main()
