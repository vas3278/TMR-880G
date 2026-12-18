"""Single TMR RX/TX bench package. No NOR writes. Shared core imported unchanged."""
from pathlib import Path
import subprocess, re, struct, json, hashlib
root=Path(__file__).resolve().parents[2]
src=Path(__file__).resolve().parent
diag=src/"diagnostics"
out=root/"build/rt880g/tmr-bench"
out.mkdir(parents=True,exist_ok=True)
package=root/"build/rt880g/package"
package.mkdir(parents=True,exist_ok=True)
for old in package.iterdir():
    if old.is_file(): old.unlink()
flags=["-mcpu=cortex-m4","-mthumb","-mfloat-abi=soft","-std=c2x","-Os","-fshort-enums","-ffunction-sections","-fdata-sections","-Wall","-Wextra","-Werror","-DLCDQ_MODEL=64u"]
def run(*a):
    subprocess.run(a,cwd=root,check=True)
sources=[root/Path(x).with_suffix(".c") for x in re.findall(r"triple/[a-z_]+\.o",(root/"triple/core.mk").read_text())]
sources += [diag/(n+".c") for n in ("diag_core","diag_events","diag_stream","bsp_guard","bsp_mmio","bsp_uart","bsp_startup","bsp_target","bsp_clock","bsp_rf","bsp_cmx868","bsp_heap","bsp_panel","lcd_queue","bsp_lcd_dma","bsp_gps","bsp_nor_id")]
sources += [src/(n+".c") for n in ("tmr_target","tmr_radio","tmr_ui","tmr_telemetry","tmr_tx","tmr_ais","ais_scheduler","ais_demod","ais_modem","ais_bits","ais_decode","ais_model","navigation")]
sources += [root/"dcs.c"]
objs=[]
for i,s in enumerate(sources):
    o=out/(str(i)+"-"+s.stem+".o")
    run("arm-none-eabi-gcc",*flags,"-c",s,"-o",o)
    objs.append(o)
entry=out/"entry.o"
run("arm-none-eabi-gcc",*flags[:3],"-c",diag/"target_candidate.S","-o",entry)
elf=out/"TMR-880G-BASE-BENCH.elf"
run("arm-none-eabi-gcc",*flags[:3],"-nostartfiles","--specs=nano.specs","--specs=nosys.specs","-T",src/"diagnostic-bench.ld","-Wl,--gc-sections,-Map="+str(out/"tmr.map"),entry,*objs,"-lm","-o",elf)
with (out/"size.txt").open("w") as f:
    subprocess.run(["arm-none-eabi-size","-A",elf],check=True,stdout=f)
raw=out/"TMR-880G-BASE.raw"
run("arm-none-eabi-objcopy","-O","binary","--gap-fill=0xff",elf,raw)
data=raw.read_bytes()
assert 512<len(data)<=246*1024
assert struct.unpack_from("<II",data)==(0x200099c8,0x08002ac1)
assert all((v&1) and 0x08002a00<=(v&~1)<0x08002800+len(data) for v in struct.unpack_from("<126I",data,8))
image=data+b"\xff"*(246*1024-len(data))
(package/"TMR-880G-RX-TX-BENCH.bin").write_bytes(image)
(package/"manifest.json").write_text(json.dumps(dict(status="experimental-rx-tx-bench",hardware_verified=False,tx_enabled=True,tx_hardware_verified=False,tx_requires_factory_calibration=True,nor_writes=False,ais_primary_rx_experimental=True,ais_adaptive_sync_experimental=True,ais_dynamic_tracker_experimental=True,ais_cmx868_opt_in=True,ais_compare_crc_paths=True,ais_cmx_raw_fsk_experimental=True,ais_hardware_verified=False,raw_bytes=len(data),image_bytes=len(image),sha256=hashlib.sha256(image).hexdigest()),indent=2)+"\n")
(package/"size.txt").write_text((out/"size.txt").read_text())
print("TMR RX/TX bench:",len(data),"bytes (calibration-gated FM TX, hardware acceptance pending)")

