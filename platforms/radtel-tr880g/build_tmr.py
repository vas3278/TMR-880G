"""Single TMR RX/TX bench package. Internal-flash journal; no NOR writes. Shared core configured for six-character channel names."""
from pathlib import Path
import subprocess, re, struct, json, hashlib, shutil, shlex
root=Path(__file__).resolve().parents[2]
src=Path(__file__).resolve().parent
diag=src/"diagnostics"
out=root/"build/rt880g/tmr-bench"
package=root/"build/rt880g/package"
# Fresh dedicated output directories; do not retain stale maps or binaries.
commit=subprocess.check_output(["git","rev-parse","HEAD"],cwd=root,text=True).strip()
if subprocess.check_output(["git","status","--porcelain","--untracked-files=no"],cwd=root,text=True).strip():
    raise SystemExit("Firmware build requires clean tracked sources")
compiler=subprocess.check_output(["arm-none-eabi-gcc","--version"],text=True).splitlines()[0]
for directory in (out,package):
    if directory.exists(): shutil.rmtree(directory)
    directory.mkdir(parents=True)

arch=["-mcpu=cortex-m4","-mthumb","-mfpu=fpv4-sp-d16","-mfloat-abi=softfp"]
flags=arch+["-fno-math-errno","-ffp-contract=off","-std=c2x","-Os","-fshort-enums","-ffunction-sections","-fdata-sections","-Wall","-Wextra","-Werror"]+shlex.split((src/"production-defines.txt").read_text())
def run(*a):
    subprocess.run(a,cwd=root,check=True)
sources=[root/Path(x).with_suffix(".c") for x in re.findall(r"triple/[a-z_]+\.o",(root/"triple/core.mk").read_text())]
sources += [diag/(n+".c") for n in ("diag_core","diag_events","diag_stream","bsp_guard","bsp_mmio","bsp_uart","bsp_startup","bsp_target","bsp_clock","bsp_rf","bsp_heap","bsp_panel","lcd_queue","bsp_lcd_dma","bsp_gps","bsp_time","bsp_nor_id","bsp_nv")]
sources += [src/(n+".c") for n in ("tmr_target","tmr_store","tmr_radio","tmr_ui","tmr_telemetry","tmr_tx","tmr_ais_live","air_record","ais_fast","ais_mlse","ais_mlse_packet","ais_preamble","ais_preamble_block","ais_payload_stream","ais_dma_stream","time_sync","ais_smart","ais_smart_exec","rx_unified","ais_dp","ais_plan_exec","ais_scheduler","ais_decode","ais_model","navigation","survival")]
sources += [root/"dcs.c"]
objs=[]
# LTO for user-facing, storage/geographic/diagnostic code and AIS planning.
# RF/ADC drivers, TX state machine and PHY retain their exact flags.
size_lto={"tmr_ui","navigation","controls","survival","ais_model","ais_decode",
          "triple","plans","storage","display","telemetry","tmr_telemetry",
          "tmr_store","diag_core","diag_events","diag_stream","air_record","bsp_gps","bsp_nor_id",
          "rx_unified","ais_smart","ais_smart_exec","ais_plan_exec","ais_dp","ais_scheduler",
          "tmr_target","runtime","integration","loop","dcs"}
size_only=("time_sync","lcd_queue","bsp_heap","tmr_ais_live","bsp_guard","bsp_target","bsp_uart","bsp_lcd_dma","bsp_clock","bsp_startup","bsp_mmio","bsp_time")
for i,s in enumerate(sources):
    o=out/(str(i)+"-"+s.stem+".o")
    # Speed over size for the bounded AIS computation; leave other modules -Os.
    speed=["-O3"] if s.stem in ("ais_mlse","ais_mlse_packet","ais_preamble","ais_fast","ais_preamble_block","ais_payload_stream","ais_dma_stream") else []
    # UI/Nav/control/planning code is size-optimized; keep RF, ADC and DSP flags.
    if s.stem in size_lto:
        speed=["-Oz","-flto"]
    elif s.stem in size_only:
        # Size-only, no LTO for service/clock/display transport code. RF, ADC, TX and PHY remain untouched.
        speed=["-Oz"]
    speed+=["-fstack-usage"]
    run("arm-none-eabi-gcc",*flags,*speed,"-c",s,"-o",o)
    objs.append(o)
    if "-flto" not in speed:
        print(o.with_suffix(".su").read_text(),flush=True)
entry=out/"entry.o"
run("arm-none-eabi-gcc",*arch,"-DRT_PRODUCTION_FAULT_LOG","-DRT_PRODUCTION_FPU","-c",diag/"target_candidate.S","-o",entry)
elf=out/"TMR-880G-BASE-BENCH.elf"
try:
    run("arm-none-eabi-gcc",*arch,"-fno-math-errno","-ffp-contract=off","-Oz","-flto","-fshort-enums","-ffunction-sections","-fdata-sections","-fstack-usage","-nostartfiles","--specs=nano.specs","--specs=nosys.specs","-Wl,--defsym=rt_full_sram=1","-T",src/"diagnostic-bench.ld","-Wl,--gc-sections,-Map="+str(out/"tmr.map"),entry,*objs,"-lm","-o",elf)
except subprocess.CalledProcessError:
    if (out/"tmr.map").exists():
        for line in (out/"tmr.map").read_text().splitlines():
            if re.search(r"^\.(?:data|bss|noinit)\s|_end =|_stack_limit =",line): print(line,flush=True)
    raise
# The flash controller can stall same-bank fetches: prove the hardware
# primitive is inside the existing startup SRAM copy, and has no calls.
symbol_lines=subprocess.check_output(["arm-none-eabi-nm","-S","--defined-only",elf],text=True).splitlines()
symbols={line.split()[-1]:line.split() for line in symbol_lines if line.split()}
# Production must never silently duplicate the frozen model matrices again.
for table in ("ml_t","ml_t2","ml_e","ml_f"):
    assert sum(line.split()[-1]==table for line in symbol_lines if line.split())==1, f"duplicate/missing model table: {table}"
# Do not silently link software double arithmetic back into production.
assert not any(re.match(r"__aeabi_(?:d(?:add|sub|rsub|mul|div|cmp|2|neg)|[iulf]+2d)",name) for name in symbols), "software double arithmetic linked"
fp_dis=subprocess.check_output(["arm-none-eabi-objdump","-d",elf],text=True)
assert re.search(r"\bv(?:add|sub|mul|div)\.f32\b",fp_dis), "no hardware float arithmetic"
assert re.search(r"\bvsqrt\.f32\b",fp_dis), "no hardware square root"
addr=lambda name:int(symbols[name][0],16)
ram_op=addr("nv_flash_op")
ram_size=int(symbols["nv_flash_op"][1],16)
assert 0x20000000<=addr("_sdata")<=ram_op<ram_op+ram_size<=addr("_edata")<=0x2000C000
assert addr("_boot_stack_top")==0x200099c8 and addr("_stack_top")==0x2000c000 and addr("_stack_limit")==0x2000b000,"48 KiB SRAM/loader layout"
assert addr("_end")<=addr("_stack_limit"),"RAM budget"
ram_margin=addr("_stack_limit")-addr("_end")
stack_reserved=addr("_stack_top")-addr("_stack_limit")
print("RAM end / stack limit:",hex(addr("_end")),hex(addr("_stack_limit")), "margin:",ram_margin)
# Per-function stack usage is not a call-chain proof; reject an oversized
# individual frame plus a worst-case aligned FP exception frame (108 B),
# and retain the reports for later hardware stack testing.
max_frame=0
lto_reports=list(out.glob("*.ltrans*.su"))
assert lto_reports, "LTO final stack reports missing"
for report in lto_reports:
    print(report.read_text(),flush=True)
for report in out.glob("*.su"):
    for line in report.read_text().splitlines():
        fields=line.rsplit("\t",2)
        if len(fields)==3:
            frame=int(fields[1]);max_frame=max(max_frame,frame)
            assert frame+108<=stack_reserved, f"Stack frame exceeds reservation: {line}"

assert addr("_nv_start")==0x0803C000 and addr("_nv_end")==0x08040000
dis=subprocess.check_output(["arm-none-eabi-objdump","-D",f"--start-address={ram_op}",f"--stop-address={ram_op+ram_size}",elf],text=True)
assert not re.search(r"\bblx?(?:\.w)?\s",dis), "SRAM flash operation contains a subroutine call"
(out/"flash-op.asm").write_text(dis)
with (out/"size.txt").open("w") as f:
    subprocess.run(["arm-none-eabi-size","-A",elf],check=True,stdout=f)
raw=out/"TMR-880G-BASE.raw"
run("arm-none-eabi-objcopy","-O","binary","--gap-fill=0xff",elf,raw)
data=raw.read_bytes()
assert 512<len(data)<=230*1024 # never place a loadable byte in the 16 KiB journal
assert struct.unpack_from("<II",data)==(0x200099c8,0x08002ac1)
assert all((v&1) and 0x08002a00<=(v&~1)<0x08002800+len(data) for v in struct.unpack_from("<126I",data,8))
image=data+b"\xff"*(246*1024-len(data))
assert image[-16384:]==b"\xff"*16384 # fresh installs have an erased journal
(package/"TMR-880G-RX-TX.bin").write_bytes(image)
(package/"manifest.json").write_text(json.dumps(dict(commit=commit,compiler=compiler,compile_flags=flags,fpu="fpv4-sp-d16",fpu_exception_frame_budget_bytes=108,software_double_linked=False,fast_compile_override="-O3",ui_nav_compile_override="-Oz -flto",size_lto_modules=sorted(size_lto),size_only_modules=sorted(size_only),ram_margin_bytes=ram_margin,stack_reserved_bytes=stack_reserved,boot_msp=addr("_boot_stack_top"),runtime_msp=addr("_stack_top"),sram_bytes=49152,upper_sram_reclaimed_bytes=addr("_stack_top")-addr("_boot_stack_top"),max_static_stack_frame_bytes=max_frame,status="experimental-rx-tx-bench",hardware_verified=False,tx_enabled=True,tx_hardware_verified=False,tx_requires_factory_calibration=True,nor_writes=False,internal_settings_journal=True,settings_journal_start="0x0803C000",settings_journal_bytes=16384,settings_persistence_hardware_verified=False,ais_primary_rx_experimental=True,rx_unified_experimental=True,tmr_deadline_us=300000,ais_information_fresh_ms=5000,ais_individual_reservations_per_target=6,ais_lookahead_slots=39,ais_discovery_max_slots=5,side_ptt_poll_during_voice_only=True,ais_mlse=True,ais_shared_block_stream=True,ais_adc_samples_per_symbol=4,ais_dma_half_samples=128,ais_default_gain_db=18,ais_speaker_muted=True,ais_crc_led=True,ais_pa5_hdlc_diagnostics=False,ais_known_fixture_calibration=False,ais_hardware_verified=False,air_recorder=True,air_record_format="AIRREC3",air_archive_format="AIRREC2",uart_default=115200,external_w83_telemetry=False,air_record_default_sps=4,air_record_max_batch=1000,air_record_hardware_verified=False,raw_bytes=len(data),image_bytes=len(image),sha256=hashlib.sha256(image).hexdigest()),indent=2)+"\n")
(package/"size.txt").write_text((out/"size.txt").read_text())
print("TMR RX/TX bench:",len(data),"bytes (calibration-gated FM TX, hardware acceptance pending)")


# Keep the host harvester and its exact format description beside firmware.
for name in ("AIRREC3.md", "AIR-Record.bat", "air_record_read.py", "requirements-air-record.txt", "AIR-RECORD-RU.md"):
    shutil.copy2(src/name,package/name)

# Retain forensic build metrics for each explicitly requested release.
for name in ("TMR-880G-BASE-BENCH.elf","tmr.map","size.txt"):
    shutil.copy2(out/name,package/name)
stack_dir=package/"stack-usage"
stack_dir.mkdir()
for report in out.glob("*.su"):
    shutil.copy2(report,stack_dir/report.name)
(package/"symbols.txt").write_text("\n".join(symbol_lines)+"\n")
