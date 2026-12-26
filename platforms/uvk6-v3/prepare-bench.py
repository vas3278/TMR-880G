"""Prepare a dedicated, Triple Marine V3 build with independent configuration and protected factory calibration.
Run in the pinned upstream checkout before configuring CMake.
"""
from pathlib import Path

def replace_once(path, old, new):
    p = Path(path)
    s = p.read_text()
    assert s.count(old) == 1, (path, old)
    p.write_text(s.replace(old, new, 1))

# Standalone entry, retaining reference initialization only.
p = Path("App/main.c")
s = p.read_text()
entry = "void Main(void)\n{"
assert s.count(entry) == 1
s = s[:s.index(entry)] + """void Main(void)
{
    SYSTICK_Init();
    BOARD_Init();
#ifdef ENABLE_UART
    UART_Init();
#endif
    BK4819_Init();
    AUDIO_AudioPathOff();
    BK4819_SetupPowerAmplifier(0,0);
    BK4819_ToggleGpioOut(BK4819_GPIO1_PIN29_PA_ENABLE,false);
    BOARD_ADC_GetBatteryInfo(&gBatteryCurrentVoltage,&gBatteryCurrent);
    SETTINGS_InitEEPROM(); /* reference logical writes suppressed below */
    SETTINGS_LoadCalibration();
    RADIO_ConfigureChannel(0,VFO_CONFIGURE_RELOAD);
    RADIO_ConfigureChannel(1,VFO_CONFIGURE_RELOAD);
    RADIO_SelectVfos();
    RADIO_SetupRegisters(true);
    for(unsigned i=0;i<4;i++)
        BOARD_ADC_GetBatteryInfo(&gBatteryVoltages[i],&gBatteryCurrent);
    BATTERY_GetReadings(false);
    extern _Noreturn void tr_v3_run(void);
    tr_v3_run();
}
"""
p.write_text(s)
# Block stock writes, including version migrations. LTO can discard sector cache.
# Keep original bodies in source under conditional compilation for auditable diff.
for sig,args in [
    ("void PY25Q16_WriteBuffer(uint32_t Address, const void *pBuffer, uint32_t Size, bool Append)", "(void)Address;(void)pBuffer;(void)Size;(void)Append;"),
    ("void PY25Q16_SectorErase(uint32_t Address)", "(void)Address;"),
]:
    # Rename the original implementation so it is unreferenced; add public no-op.
    name = sig.split("(")[0].split()[-1]
    replace_once("App/driver/py25q16.c", sig+"\n{",
        sig+"\n{"+args+"}\n\nstatic "+sig.replace(name,name+"_unused",1)+"\n{")
# Require standalone build to reserve 2 KiB stack instead of 1 KiB.
replace_once("Core/py32f071xb.ld", "_Min_Stack_Size = 0x400;", "_Min_Stack_Size = 0x800;")

# Expose only the physical NOR primitives to Triple Marine, not the upstream
# host dump/restore UART protocol or multiboot bank mapping.
for path in ("App/driver/py25q16.c", "App/driver/py25q16.h"):
    for feature in ("ENABLE_FEAT_F4HWN_MULTIBOOT", "ENABLE_AIRCOPY_FLASH"):
        old = "#if defined(ENABLE_FEAT_F4HWN_EXT_FLASH_RW) || defined(" + feature + ")"
        replace_once(path, old, old + " || defined(TR_V3_TRANSACTIONAL_STORAGE)")

# Small transactional records use byte transfers, independent of the DMA
# write path. Retain DMA for large reference reads. Wait before WREN.
replace_once("App/driver/py25q16.c",
    "    WriteEnable();\n    WaitWIP();\n\n    CS_Assert();",
    "    WaitWIP();\n    WriteEnable();\n\n    CS_Assert();")
replace_once("App/driver/py25q16.c",
    "    WriteEnable();\n    // WaitWIP();",
    "    WaitWIP();\n    WriteEnable();")
replace_once("App/driver/py25q16.c",
    "    if (Size >= 16)\n    {\n        SPI_WriteBuf(Buf, Size);",
    "    if (Size > 32)\n    {\n        SPI_WriteBuf(Buf, Size);")

# Transactional short reads use the same byte-transfer path as writes.
replace_once("App/driver/py25q16.c",
    "    if (Size >= 16) {\n        SPI_ReadBuf((uint8_t *)pBuffer, Size);",
    "    if (Size > 64) {\n        SPI_ReadBuf((uint8_t *)pBuffer, Size);")
