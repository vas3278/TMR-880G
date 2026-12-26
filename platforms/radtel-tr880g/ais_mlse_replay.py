"""Replay raw PA5 recordings with the same bounded C decoder as the MCU.
No fit to known payloads; use reference JSON only for comparison after decode.
"""
import argparse
import array
import json
import struct
import subprocess
import sys
import zipfile
from pathlib import Path
from ais_record_read import frames, unpack_adc

def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("exe", type=Path)
    ap.add_argument("capture", type=Path, nargs="+")
    ap.add_argument("--out", type=Path, default=Path("ais-mlse-results.json"))
    args = ap.parse_args()
    output = []
    for path in args.capture:
        if path.suffix==".zip":
            with zipfile.ZipFile(path) as z:
                inputs = [(n[4:],z.read(n)) for n in z.namelist() if n.startswith("raw/") and n.endswith(".bin")]
        else:
            inputs = [(path.name,path.read_bytes())]
        for name, blob in inputs:
            stream = bytearray()
            windows = 0
            for m, f in frames(bytearray(blob)):
                stream.extend(struct.pack("<HH",m["seq"],m["n"]))
                pcm = array.array("H",unpack_adc(m,f))
                if sys.byteorder!="little":pcm.byteswap()
                stream.extend(pcm.tobytes());windows+=1
            r = subprocess.run([str(args.exe.resolve())],input=stream,stdout=subprocess.PIPE,check=True)
            packets = set()
            for line in r.stdout.decode().splitlines():
                seq, start, q, sign, iterations, raw = line.split(",")
                key=(int(seq),raw)
                if key in packets:continue
                packets.add(key)
                output.append(dict(file=name,window=int(seq),start_q16=int(start),correlation=int(q),polarity=int(sign),iterations=int(iterations),payload_and_fcs_hex=raw))
            print(name,windows,"windows",len(packets),"CRC-valid frames",flush=True)
    args.out.write_text(json.dumps(output,indent=2)+"\n")
if __name__=="__main__":
    main()
