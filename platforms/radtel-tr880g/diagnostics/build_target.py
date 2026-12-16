"""Cross-link diagnostic modules without an executable diagnostic startup."""
from pathlib import Path
import subprocess
root=Path(__file__).resolve().parents[3]
src=Path(__file__).resolve().parent
out=root/"build/rt880g/diagnostic-link"
out.mkdir(parents=True,exist_ok=True)
flags=["-mcpu=cortex-m4","-mthumb","-mfloat-abi=soft"]
def run(*args):
    subprocess.run(args,check=True,cwd=root)
names=["diag_core","diag_events","diag_stream","diag_learn","diag_gsv","diag_ident","diag_probe","diag_app","diag_ui","diag_tft","bsp_guard","bsp_mmio","bsp_uart","bsp_startup","bsp_target","bsp_clock","bsp_rf","bsp_boot","bsp_target_boot","bsp_heap","bsp_panel","lcd_queue","bsp_lcd_dma","bsp_gps","bsp_nor_id"]
objs=[]
for name in names:
    obj=out/(name+".o")
    run("arm-none-eabi-gcc",*flags,"-std=c11","-Os","-ffunction-sections","-fdata-sections","-Wall","-Wextra","-Werror","-c",src/(name+".c"),"-o",obj)
    objs.append(obj)
entry=out/"entry.o"
run("arm-none-eabi-gcc",*flags,"-c",src/"target_entry.S","-o",entry)
elf=out/"RT880G-DIAG-LINK-NOT-FLASHABLE.elf"
run("arm-none-eabi-gcc",*flags,"-nostartfiles","--specs=nosys.specs","-T",src.parent/"link-check.ld","-Wl,-Map="+str(out/"diagnostic.map"),entry,*objs,"-o",elf)
with (out/"size.log").open("w") as f:
    subprocess.run(["arm-none-eabi-size","-A",elf],check=True,stdout=f)
(out/"NOT-FLASHABLE.txt").write_text("Inert reset vector. No actual hardware startup. No BIN or HEX.\n")

candidate=out/"candidate-entry.o"
run("arm-none-eabi-gcc",*flags,"-c",src/"target_candidate.S","-o",candidate)
active=out/"RT880G-DIAG01-REVIEW-NOT-FLASHABLE.elf"
run("arm-none-eabi-gcc",*flags,"-nostartfiles","--specs=nano.specs","--specs=nosys.specs","-T",src.parent/"diagnostic-bench.ld","-Wl,--gc-sections,-Map="+str(out/"candidate.map"),candidate,*objs,"-o",active)
with (out/"candidate-disassembly.txt").open("w") as f:
    subprocess.run(["arm-none-eabi-objdump","-d",active],check=True,stdout=f)
with (out/"candidate-size.log").open("w") as f:
    subprocess.run(["arm-none-eabi-size","-A",active],check=True,stdout=f)
(out/"NOT-FLASHABLE.txt").write_text("Inert ELF and executable REVIEW candidate ELF. Do not program either. No BIN/HEX export. Early RF shutdown, exception handling, early UART, loader recovery and board verification pending.\n")

# Produce a strictly offline candidate image for byte/layout review, not a release.
import hashlib, json, struct
raw=out/"DIAG01-OFFLINE-REVIEW.raw"
run("arm-none-eabi-objcopy","-O","binary","--gap-fill=0xff",active,raw)
data=raw.read_bytes()
origin,end=0x08002800,0x08040000
assert 512<len(data)<=end-origin
sp,reset=struct.unpack_from("<II",data)
assert sp==0x200099c8 and sp%8==0
assert reset==0x08002ac1
assert reset&1 and origin+512<=(reset&~1)<origin+len(data)
for off in range(8,512,4):
    v=struct.unpack_from("<I",data,off)[0]
    assert v&1 and origin+512<=(v&~1)<origin+len(data)
manifest={"status":"offline-review-only","origin":hex(origin),"end_exclusive":hex(origin+len(data)),"bytes":len(data),"sha256":hashlib.sha256(data).hexdigest(),"initial_sp":hex(sp),"reset":hex(reset),"hardware_verified":False,"flash_authorized":False}
(out/"candidate-image.json").write_text(json.dumps(manifest,indent=2)+"\n")
(out/"NOT-FLASHABLE.txt").write_text("DIAG01 executable candidate and raw bytes for OFFLINE review only. No authorized BIN. Hardware recovery and board-specific flash span remain unverified.\n")

# Explicit experimental transport image, matching the stock 246-block writer.
# This does not grant hardware qualification or authorize a physical flash.
image=data+b"\xff"*(end-origin-len(data))
assert len(image)==246*1024
assert image[:len(data)]==data
assert all(v==0xff for v in image[len(data):])
bench=out/"RT880G-DIAG01-BENCH-FF.bin"
bench.write_bytes(image)
assert bench.read_bytes()==image
bench_manifest=dict(manifest,status="experimental-bench-image",
    image_bytes=len(image),image_sha256=hashlib.sha256(image).hexdigest(),
    fill_byte="0xFF",tail_bytes=len(image)-len(data),
    image_end_exclusive=hex(end),blocks=246)
(out/"bench-image.json").write_text(json.dumps(bench_manifest,indent=2)+"\n")
(out/"NOT-FLASHABLE.txt").write_text(
    "Never flash either ELF or the offline raw file. BENCH-FF.bin is a fixed-size "
    "experimental application transport image, not a hardware-qualified release. "
    "Board-specific recovery and erase boundaries remain unverified.\n")
