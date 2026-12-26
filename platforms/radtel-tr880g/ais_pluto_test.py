"""Offline RF fixture verification through IQ FM discriminator -> production C.
No SDR or RF emission in tests."""
from array import array
import math
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile
from ais_pluto import waveform, crc_x25, TARGETS

def discriminate(iq, meta):
    fs=meta["sample_rate"]
    if fs%48000:raise ValueError("test sample rate must divide 48 kHz")
    step=fs//48000
    last=0j
    v=[]
    acc=0.
    # Independent FM discriminator: phase difference, remove intentional
    # digital IF, average to 48ksps, then scale to synthetic ADC PCM.
    for k in range(len(iq)//2):
        z=complex(iq[2*k],iq[2*k+1])
        if abs(z)>.04 and abs(last)>.04:
            p=z*last.conjugate()
            hz=math.atan2(p.imag,p.real)*fs/(2*math.pi)-meta["offset_hz"]
            acc+=hz
        last=z
        if (k+1)%step==0:
            v.append(max(-32768,min(32767,round(acc/step/2400*1200))))
            acc=0.
    return struct.pack("<"+"h"*len(v),*v)

def main():
    exe=sys.argv[1]
    assert crc_x25(b"123456789")==0x906e
    with tempfile.TemporaryDirectory() as td:
        path=Path(td)/"test.s16le"
        for fs in (48000,2400000):
            for ch in (1,2):
                for bad in (False,True):
                    # Valid and invalid payloads have exactly the same RF duration
                    # except the natural difference in HDLC stuffing length.
                    iq,m=waveform(fs,50,ch,offset=6000 if fs==48000 else 100000,
                                  mmsi=ch,bad_crc=bad)
                    path.write_bytes(discriminate(iq,m)*3)
                    out=subprocess.check_output([exe,str(path),"adaptive"],text=True)
                    ids=[int(x) for x in re.findall(r"mmsi=(\d+)",out)]
                    assert ids==([] if bad else [ch]*3),(fs,ch,bad,ids,out)
                    hdlc=dict((k,int(v)) for k,v in re.findall(r"(\w+)=(\d+)",next(x for x in out.splitlines() if x.startswith("HDLC "))))
                    assert hdlc["closed"]==hdlc["format_bad"]+hdlc["fcs_bad"]+hdlc["fcs_ok"],out
                    assert (hdlc["fcs_bad"]>=3 and hdlc["fcs_ok"]==0 if bad else hdlc["fcs_ok"]==3),out
                    assert len(iq)==2*m["period_samples"] and m["target_hz"]==m["lo_hz"]+m["offset_hz"]
                    print("PASS",fs,"AIS",ch,"bad CRC" if bad else "3 valid CRCs")
        # Full cyclic scenario uses three distinct MMSIs in deterministic
        # round-robin order. Verify position and motion through the real C decoder.
        for fs in (48000,2400000):
            for ch in (1,2):
                for interval in (50,200,1000) if fs==48000 else (50,200):
                    iq,m=waveform(fs,interval,ch,offset=6000 if fs==48000 else 100000)
                    assert m["packets_per_cycle"]==3
                    assert m["period_samples"]==3*m["interval_samples"]
                    assert m["packets_per_minute"]==60000/interval
                    assert m["packets_per_minute_per_target"]==20000/interval
                    path.write_bytes(discriminate(iq,m)*2)
                    out=subprocess.check_output([exe,str(path),"adaptive"],text=True)
                    records=re.findall(r"mmsi=(\d+).*?lat_e7=(-?\d+) lon_e7=(-?\d+) sog_ckn=(\d+) cog_cdeg=(\d+)",out)
                    assert [int(r[0]) for r in records]==[1,2,3]*2,(fs,ch,interval,out)
                    for ident,lat,lon,sog,cog in records:
                        t=TARGETS[int(ident)]
                        assert (int(lat),int(lon),int(sog),int(cog))==(round(t["lat"]*1e7),round(t["lon"]*1e7),round(t["sog"]*100),round(t["cog"]*100)),out
                    print("PASS fleet",fs,"AIS",ch,interval,"ms; 3 exact positions and motion")
            iq,m=waveform(fs,50,1,offset=6000 if fs==48000 else 100000,bad_crc=True)
            path.write_bytes(discriminate(iq,m)*2)
            assert not re.findall(r"mmsi=(\d+)",subprocess.check_output([exe,str(path),"adaptive"],text=True))
        # Diagnostic modes: verify independent phase discriminator including
        # the cyclic buffer boundary, 2400 Hz tone and production detector.
        for fs,offset in ((48000,0),(48000,6000),(2400000,0),(2400000,100000)):
            for mode in ("cw","tone","preamble"):
                iq,m=waveform(fs,200,1,offset=offset,mode=mode)
                assert m["packets_per_minute"]==0 and m["targets"]==[]
                assert m["rf_center_hz"]==161975000 and len(iq)==2*(fs//10)
                points=[complex(iq[k],iq[k+1]) for k in range(0,len(iq),2)]
                freq=[math.atan2((z*points[k-1].conjugate()).imag,
                                 (z*points[k-1].conjugate()).real)*fs/(2*math.pi)-offset
                      for k,z in enumerate(points)]
                assert abs(sum(freq)/len(freq))<.01, (fs,offset,mode)
                assert max(abs(v) for v in freq)<2401
                if mode=="cw":
                    assert max(abs(v) for v in freq)<.2
                else:
                    # Correlate the discriminator output with an independent
                    # 2400 Hz oscillator; sine tone has 2400 Hz peak deviation.
                    peak=2*abs(sum(v*complex(math.cos(2*math.pi*2400*k/fs),
                                             math.sin(2*math.pi*2400*k/fs))
                                   for k,v in enumerate(freq)))/len(freq)
                    assert 2200 <peak<3000, (fs,offset,mode,peak)
                    if mode=="tone":assert abs(peak-2400)<20
                path.write_bytes(discriminate(iq,m)*3)
                out=subprocess.check_output([exe,str(path),"adaptive"],text=True)
                assert not re.findall(r"mmsi=(\d+)",out),out
                pre=int(re.search(r"preambles=(\d+)",out).group(1))
                assert pre==0, (mode,out)
                candidates=int(re.search(r"candidates=(\d+)",out).group(1))
                assert candidates==(0 if mode=="cw" else 1), (mode,out)
                print("PASS diagnostic",fs,offset,mode,"preambles",pre,"zero CRC")
        # Zero-IF AIS is an explicit alternative for RF polarity diagnosis.
        iq,m=waveform(2400000,50,1,offset=0,mmsi=1)
        path.write_bytes(discriminate(iq,m)*3)
        assert re.findall(r"mmsi=(\d+)",subprocess.check_output([exe,str(path),"adaptive"],text=True))==["000000001"]*3
    print("PASS IQ -> FM discriminator -> production AIS decoder, both channels")
if __name__=="__main__":main()
