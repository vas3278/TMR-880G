"""Reassemble the original JPEGs byte-for-byte; no third-party dependencies."""
import argparse
import hashlib
import json
from pathlib import Path
import tempfile
import os

ROOT = Path(__file__).resolve().parent

def restore(destination: Path):
    document = json.loads((ROOT / "originals-manifest.json").read_text(encoding="utf-8"))
    destination.mkdir(parents=True, exist_ok=True)
    for record in document["originals"]:
        target = destination / record["filename"]
        whole_hash = hashlib.sha256()
        total = 0
        fd, tmp_name = tempfile.mkstemp(prefix=".restore-", dir=destination)
        try:
            with os.fdopen(fd, "wb") as out:
                for part in record["parts"]:
                    data = (ROOT / "original_parts" / part["file"]).read_bytes()
                    if len(data) != part["size_bytes"] or hashlib.sha256(data).hexdigest() != part["sha256"]:
                        raise ValueError(f"Bad part: {part['file']}")
                    out.write(data)
                    whole_hash.update(data)
                    total += len(data)
            if total != record["size_bytes"] or whole_hash.hexdigest() != record["sha256"]:
                raise ValueError(f"Bad restored image: {target.name}")
            os.replace(tmp_name, target)
            print(f"OK {target.name}  {total} bytes  {whole_hash.hexdigest()}")
        finally:
            Path(tmp_name).unlink(missing_ok=True)

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, default=ROOT / "restored_originals")
    restore(parser.parse_args().out)
