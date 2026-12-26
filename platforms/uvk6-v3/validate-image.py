"""Validate application-only V3 image boundaries and emit checksum manifest."""
import hashlib, json, struct, sys
from pathlib import Path
p=Path(sys.argv[1]); data=p.read_bytes()
base=0x08002800; capacity=118*1024
assert 256<=len(data)<=capacity, "invalid application image length"
sp,reset=struct.unpack_from("<II",data)
assert 0x20000000<sp<=0x20004000 and sp%8==0, "invalid initial SP"
assert reset&1 and base<=reset-1<base+len(data), "invalid reset vector"
out={"target":"UV-K6-V3/PY32F071","format":"raw application BIN","base":hex(base),"size":len(data),"limit":capacity,"initial_sp":hex(sp),"reset_vector":hex(reset),"sha256":hashlib.sha256(data).hexdigest(),"tx_enabled":True,"external_flash_writes_enabled":True,"status":"RX-TX candidate; hardware unverified; sector ownership enforced"}
p.with_suffix(".json").write_text(json.dumps(out,indent=2)+"\n")
print(json.dumps(out,indent=2))
