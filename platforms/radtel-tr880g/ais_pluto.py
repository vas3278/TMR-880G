"""AIS GMSK IQ test generator for a closed, attenuated RF bench.
File generation is default; no RF output without explicit --tx --cabled.
Requires pyadi-iio and numpy only for Pluto transmission.
"""
import argparse
from array import array
import cmath
import json
import math
import os
from pathlib import Path
import random
import re
import shutil
import subprocess
import threading
import struct
import sys
import time

RATE=9600
BT=.4
INDEX=.5
FLAG=[0,1,1,1,1,1,1,0]
FREQ={1:161975000,2:162025000}
# Local fixture identity, not a real allocated vessel MMSI.
# Fictional fixed test positions in Neva Bay, east of Kronstadt.
# Coordinates are exact AIS units (1/600000 degree); speeds in 0.1 kn,
# courses in 0.1 degrees. No real vessel data or live navigation.
TARGETS={
    1: dict(lat=59.9500,lon=30.0000,sog=12.3,cog=90.0),
    2: dict(lat=59.9600,lon=29.9400,sog=8.5,cog=250.0),
    3: dict(lat=59.9800,lon=29.9700,sog=0.0,cog=0.0),
}
IDS=tuple(TARGETS)
MODES=("ais","cw","tone","preamble")

def crc_x25(data):
    crc=0xffff
    for b in data:
        crc^=b
        for _ in range(8):
            crc=(crc>>1)^(0x8408 if crc&1 else 0)
    return crc^0xffff

def payload(mmsi=1):
    t=TARGETS[mmsi]
    p=bytearray(21)
    def setbits(at,n,val):
        val &= (1<<n)-1
        for j in range(n):
            k=at+j
            p[k//8]|=((val>>(n-j-1))&1)<<(7-k%8)
    setbits(0,6,1)
    setbits(8,30,mmsi)
    setbits(38,4,1 if t["sog"]==0 else 0)
    setbits(42,8,128)  # ROT unavailable
    setbits(50,10,round(t["sog"]*10))
    setbits(60,1,1)
    setbits(61,28,round(t["lon"]*600000))
    setbits(89,27,round(t["lat"]*600000))
    setbits(116,12,round(t["cog"]*10))
    setbits(128,9,round(t["cog"]) if t["sog"] else 511)
    setbits(137,6,0)
    return bytes(p)

def packet(mmsi=1,bad_crc=False):
    p=payload(mmsi)
    p+=struct.pack("<H",crc_x25(p)^int(bad_crc))
    bits=[i%2 for i in range(24)]+FLAG
    ones=0
    for b in p:
        for j in range(8):
            bit=(b>>j)&1
            bits.append(bit)
            ones=ones+1 if bit else 0
            if ones==5:
                bits.append(0)
                ones=0
    bits+=FLAG
    # 8 ramp symbols before training and 8 tail symbols after closing flag.
    levels=[1]*8
    level=1
    for bit in bits:
        if not bit:level=-level
        levels.append(level)
    levels.extend([level]*8)
    return levels

def burst(mmsi,fs,offset_hz=0,bad_crc=False):
    """Complex baseband GMSK. Gaussian filtered NRZI frequency, continuous phase.
    Gaussian step weights are precomputed for each fractional symbol sample.
    """
    if fs%RATE:raise ValueError("sample rate must be an integer multiple of 9600")
    sps=fs//RATE
    if sps<5:raise ValueError("at least 5 samples per symbol required")
    levels=packet(mmsi,bad_crc)
    sigma=math.sqrt(math.log(2))/(2*math.pi*BT)
    def cdf(t):return .5*(1+math.erf(t/(sigma*math.sqrt(2))))
    weights=[]
    for i in range(sps):
        frac=(i+.5)/sps
        weights.append([cdf(frac-j)-cdf(frac-j-1) for j in range(-3,4)])
    out=array("f")
    phase=0.
    gain=2*math.pi/fs
    # Full-deviation MSK frequency is +/- h*Rb/2 = +/-2400 Hz.
    ramp=sps*8
    total=len(levels)*sps
    for k in range(len(levels)):
        local=[levels[min(max(k+j,0),len(levels)-1)] for j in range(-3,4)]
        for i,w in enumerate(weights):
            n=k*sps+i
            v=sum(a*b for a,b in zip(local,w))
            phase+=gain*(offset_hz+INDEX*RATE/2*v)
            envelope=min(1.,n/max(1,ramp),(total-1-n)/max(1,ramp))
            z=cmath.rect(.8*envelope,phase)
            out.extend((z.real,z.imag))
    return out

def diagnostic_waveform(fs,channel,mode,*,shift=0,offset=100000):
    """Continuous no-data RF fixtures; phase-continuous cyclic 100 ms IQ."""
    if mode not in MODES[1:] or channel not in FREQ:
        raise ValueError("invalid diagnostic mode/channel")
    if fs < 48000 or fs % RATE:
        raise ValueError("invalid diagnostic sample rate")
    # 100 ms buffer gives 10 Hz frequency bins. Round only diagnostic
    # frequency shifts to a bin so no RF phase step occurs at buffer wrap.
    n=fs//10
    digital=round((offset+shift)/10)*10
    if abs(digital)+5000 >= fs/2:
        raise ValueError("diagnostic IF outside Nyquist")
    tone=2400
    dev=2400
    period=fs//tone
    modphase=[0.]*period
    if mode=="tone":
        # phase = deviation / tone * sin(2*pi*tone*t), hence FM ±2400 Hz.
        modphase=[dev/tone*math.sin(2*math.pi*j/period) for j in range(period)]
    elif mode=="preamble":
        # Continuous repeated 0101 NRZI training sequence: --++.
        # Apply the same Gaussian frequency pulse as the normal AIS burst,
        # but use periodic neighbours and no packet/ramp/flag/FCS.
        sps=fs//RATE
        levels=(-1,-1,1,1)
        sigma=math.sqrt(math.log(2))/(2*math.pi*BT)
        def cdf(t):return .5*(1+math.erf(t/(sigma*math.sqrt(2))))
        shaped=[]
        for k in range(4):
            for j in range(sps):
                frac=(j+.5)/sps
                shaped.append(sum(levels[(k+i)%4]*(cdf(frac-i)-cdf(frac-i-1))
                                  for i in range(-3,4)))
        avg=sum(shaped)/period
        phase=0.
        for j,v in enumerate(shaped):
            modphase[j]=phase
            phase+=2*math.pi*dev*(v-avg)/fs
    out=array("f")
    for j in range(n):
        z=cmath.rect(.8,2*math.pi*digital*j/fs+modphase[j%period])
        out.extend((z.real,z.imag))
    return out,dict(mode=mode,channel=channel,target_hz=FREQ[channel],
                    lo_hz=FREQ[channel]-offset,frequency_shift_hz=shift,
                    offset_hz=offset,actual_digital_hz=digital,
                    rf_center_hz=FREQ[channel]-offset+digital,
                    sample_rate=fs,period_samples=n,period_ms=100,
                    packets_per_cycle=0,packets_per_minute=0,
                    packets_per_minute_per_target=0,targets=[],
                    tone_hz=0 if mode=="cw" else tone,
                    deviation_hz=0 if mode=="cw" else dev,amplitude=.8)

def waveform(fs,period_ms,channel,*,shift=0,offset=100000,bad_crc=False,
             mmsi=None,noise=0.,seed=1,mode="ais"):
    """Cyclic train of one or all fixture targets, one burst per interval.
    TX LO deliberately offset; requested AIS center is LO + offset + shift.
    """
    if mode!="ais":return diagnostic_waveform(fs,channel,mode,shift=shift,offset=offset)
    ids=IDS if mmsi is None else (mmsi,)
    slot=round(fs*period_ms/1000)
    period=slot*len(ids)
    guard=fs//1000*5
    out=array("f",[0.])*(period*2)
    lengths=[]
    for i,ident in enumerate(ids):
        data=burst(ident,fs,offset+shift,bad_crc)
        if len(data)//2+2*guard>slot:raise ValueError("period too short for burst plus guard")
        at=2*(i*slot+guard)
        out[at:at+len(data)]=data
        lengths.append(len(data)//2)
    if noise:
        rng=random.Random(seed)
        for i in range(len(out)):out[i]+=rng.gauss(0,noise)
    return out,dict(mode="ais",channel=channel,target_hz=FREQ[channel],lo_hz=FREQ[channel]-offset,
                    frequency_shift_hz=shift,offset_hz=offset,sample_rate=fs,
                    period_samples=period,period_ms=1000*period/fs,
                    interval_samples=slot,interval_ms=1000*slot/fs,
                    packets_per_cycle=len(ids),packets_per_minute=60*fs/slot,
                    packets_per_minute_per_target=60*fs/period,
                    burst_samples=lengths[0] if len(ids)==1 else sum(lengths),
                    burst_samples_per_target=lengths,mmsi=mmsi,
                    targets=[dict(mmsi=ident,**TARGETS[ident]) for ident in ids],
                    bad_crc=bad_crc,noise_sigma_iq=noise,amplitude=.8,
                    bit_rate=RATE,bt=BT,modulation_index=INDEX)

def write_iq(path,iq):
    out=array("f",iq)
    if sys.byteorder!="little":out.byteswap()
    with path.open("wb") as f:out.tofile(f)

# Keep the AddDllDirectory handles alive for the lifetime of pyadi-iio.
_IIO_DLL_HANDLES = {}
_IIO_SCAN_LOCK = threading.Lock()
AUTO_URI = "auto"

def configure_libiio_windows():
    """Find an extracted ADI Windows package, without changing system PATH."""
    if sys.platform != "win32":
        return
    override = os.environ.get("AIS_LIBIIO_DIR")
    paths = [Path(override)] if override else [
        Path(r"C:\libiio"), Path(__file__).resolve().parent / "libiio"]
    for directory in paths:
        directory = directory.resolve()
        if not (directory / "libiio.dll").is_file():
            continue
        key = str(directory)
        if key not in _IIO_DLL_HANDLES:
            _IIO_DLL_HANDLES[key] = os.add_dll_directory(key)
            # ctypes.util.find_library also searches PATH. Python 3.8+ uses
            # AddDllDirectory for loading dependencies, hence both are needed.
            os.environ["PATH"] = key + os.pathsep + os.environ.get("PATH", "")
        return
    if override:
        raise FileNotFoundError(f"В AIS_LIBIIO_DIR нет libiio.dll: {override}")

def import_adi():
    configure_libiio_windows()
    try:
        import adi
    except FileNotFoundError as exc:
        if sys.platform == "win32" and "libiio" in str(exc).lower():
            raise RuntimeError("Не найдена libiio.dll. Распакуйте Windows-VS-2022-x64 "
                               "в C:\\libiio или в папку libiio рядом с программой. "
                               "Проверьте, что Python 64-битный. Для DLL 0.26: "
                               "py -3 -m pip install pylibiio==0.25.") from exc
        raise
    except ModuleNotFoundError as exc:
        if exc.name in ("adi", "iio", "numpy"):
            raise RuntimeError("Установите зависимости: py -3 -m pip install numpy pyadi-iio pylibiio==0.25") from exc
        raise
    return adi

def pluto_usb_contexts(output):
    """Parse iio_info -s; ignore local/IP contexts and unrelated USB hardware."""
    found = {}
    for line in output.splitlines():
        match = re.search(r"\[(usb:[^\]\s]+)\]", line, re.I)
        if match and re.search(r"plutosdr|adalm[- ]pluto|0456:b673", line, re.I):
            found[match.group(1)] = line.strip()
    return found

def detect_pluto_usb():
    """Fresh, read-only USB enumeration: never guess an address or key RF."""
    with _IIO_SCAN_LOCK:
        configure_libiio_windows()
        exe = None
        if sys.platform == "win32":
            override = os.environ.get("AIS_LIBIIO_DIR")
            dirs = [Path(override)] if override else [
                Path(r"C:\libiio"), Path(__file__).resolve().parent / "libiio"]
            exe = next((str(d/"iio_info.exe") for d in dirs if (d/"iio_info.exe").is_file()), None)
        exe = exe or shutil.which("iio_info.exe" if sys.platform=="win32" else "iio_info")
        if exe:
            try:
                result = subprocess.run([exe, "-s"], capture_output=True, text=True,
                    errors="replace", timeout=10,
                    creationflags=getattr(subprocess,"CREATE_NO_WINDOW",0) if sys.platform=="win32" else 0)
            except (OSError,subprocess.TimeoutExpired) as exc:
                raise RuntimeError(f"Не удалось выполнить iio_info -s: {exc}") from exc
            found = pluto_usb_contexts(result.stdout+"\n"+result.stderr)
            # Some libiio builds report a local backend failure even when USB
            # enumeration succeeds. A positive Pluto context is authoritative.
        else:
            try:
                import iio
                contexts = iio.scan_contexts()
            except Exception as exc:
                raise RuntimeError("Не удалось обнаружить Pluto: установите libiio / iio_info.") from exc
            found = {uri:desc for uri,desc in contexts.items()
                if uri.startswith("usb:") and re.search(r"plutosdr|adalm[- ]pluto|0456:b673", str(desc), re.I)}
        if not found:
            raise RuntimeError("PlutoSDR по USB не найден. Проверьте кабель и повторите поиск.")
        if len(found)>1:
            raise RuntimeError("Найдено несколько PlutoSDR: "+", ".join(sorted(found))+
                               ". Укажите нужный URI вручную.")
        return next(iter(found))

def resolve_uri(uri):
    uri = uri.strip()
    if uri.lower()==AUTO_URI:
        return detect_pluto_usb()
    if not uri:
        raise ValueError("Укажите auto или URI Pluto.")
    return uri

def verify_readback(meta, lo_hz, sample_rate):
    """Permit small PLL/clock rounding, never a different RF channel or rate."""
    wanted_lo = meta["lo_hz"]
    wanted_fs = meta["sample_rate"]
    detail = (f"LO: {lo_hz} / {wanted_lo} Hz; "
              f"Fs: {sample_rate} / {wanted_fs} Hz (actual / requested)")
    # 100 Hz RF error; 100 ppm rate error (<=0.96 baud at 9600).
    if abs(lo_hz-wanted_lo)>100 or abs(sample_rate-wanted_fs)>wanted_fs*0.0001:
        raise RuntimeError("Pluto не принял параметры: " + detail)
    return detail

def transmit(iq,meta,uri,gain,seconds,*,stop=None,on_active=None,on_configured=None,on_uri=None):
    """Run bounded cyclic TX. The GUI supplies a cooperative stop event."""
    if stop is not None and stop.is_set():return
    uri=resolve_uri(uri)
    if on_uri is not None:on_uri(uri)
    print("URI Pluto:",uri,flush=True)
    if stop is not None and stop.is_set():return
    with _IIO_SCAN_LOCK:
        adi=import_adi()
        import numpy as np
        if stop is not None and stop.is_set():return
        radio=adi.Pluto(uri=uri)
    attempted=False
    try:
        # Set maximum attenuation before touching LO / buffers.
        radio.tx_hardwaregain_chan0=-89.75
        radio.tx_lo=meta["lo_hz"]
        radio.sample_rate=meta["sample_rate"]
        radio.tx_rf_bandwidth=1000000
        detail=verify_readback(meta,int(radio.tx_lo),int(radio.sample_rate))
        print(detail,flush=True)
        if on_configured is not None:on_configured(detail)
        radio.tx_cyclic_buffer=True
        v=np.frombuffer(iq,dtype=np.float32)
        z=(v[0::2]+1j*v[1::2])*2**14
        if np.max(np.abs(z))>2**14:
            raise ValueError("IQ clipping; reduce requested noise")
        if stop is not None and stop.is_set():return
        attempted=True
        radio.tx(z)
        if stop is not None and stop.is_set():return
        radio.tx_hardwaregain_chan0=gain
        print("Cabled bench active; Ctrl+C stops. Packet rate nominal:",
              meta["packets_per_minute"]/60,flush=True)
        if on_active is not None:on_active()
        if stop is None:time.sleep(seconds)
        else:stop.wait(seconds)
    finally:
        try:radio.tx_hardwaregain_chan0=-89.75
        finally:
            if attempted:radio.tx_destroy_buffer()

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--channel",type=int,choices=(1,2),default=1)
    p.add_argument("--mode",choices=MODES,default="ais")
    p.add_argument("--direct-lo",action="store_true",help="zero digital IF; diagnostic comparison")
    p.add_argument("--mmsi",type=int,choices=IDS,help="one fixture target; default all three")
    p.add_argument("--sample-rate",type=int,default=2400000)
    p.add_argument("--period-ms",type=float,default=200)
    p.add_argument("--shift-hz",type=int,default=0)
    p.add_argument("--noise",type=float,default=0.)
    p.add_argument("--bad-crc",action="store_true")
    p.add_argument("--out",type=Path,default=Path("ais-test.cf32"))
    p.add_argument("--tx",action="store_true")
    p.add_argument("--cabled",action="store_true",help="confirm shielded cable, attenuation, no antennas, 880G TX inhibited")
    p.add_argument("--uri",default=AUTO_URI,help="auto = detect current USB Pluto; or explicit USB/IP URI")
    p.add_argument("--gain-db",type=float,default=-60.)
    p.add_argument("--seconds",type=float,default=20.)
    a=p.parse_args()
    if a.tx and not a.cabled:p.error("--tx requires --cabled confirmation")
    if not 48000<=a.sample_rate<=2400000 or a.sample_rate%RATE:p.error("sample rate must be 48000..2400000, multiple of 9600")
    if not 50<=a.period_ms<=1000:p.error("period-ms must be 50..1000")
    if not -5000<=a.shift_hz<=5000 or not 0<=a.noise<=.03:p.error("shift +/-5000 Hz, noise 0..0.03")
    if not -89.75<=a.gain_db<=-20 or not 0<a.seconds<=120:p.error("gain -89.75..-20 dB, seconds 0..120")
    if a.tx and a.sample_rate!=2400000:p.error("hardware test uses 2400000 samples/s")
    # File mode lower rates use smaller offset (Nyquist).
    offset=0 if a.direct_lo else (100000 if a.sample_rate>=480000 else a.sample_rate//8)
    iq,meta=waveform(a.sample_rate,a.period_ms,a.channel,shift=a.shift_hz,
                     offset=offset,bad_crc=a.bad_crc,mmsi=a.mmsi,noise=a.noise,mode=a.mode)
    write_iq(a.out,iq)
    a.out.with_suffix(".json").write_text(json.dumps(meta,indent=2)+"\n")
    print(json.dumps(meta,indent=2))
    if a.tx:
        try:transmit(iq,meta,a.uri,a.gain_db,a.seconds)
        except KeyboardInterrupt:pass
    else:print("IQ file only. No radio accessed.")

if __name__=="__main__":main()
