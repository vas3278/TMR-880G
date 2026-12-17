"""Offline synthetic discriminator experiment. No RF transmission.
Generate independently packed AIS class A reports, NRZI, Gaussian-shaped
frequency pulses, sample clock mismatch, DC and noise. No IQ receiver model.
"""
import argparse
import math
import pathlib
import random
import re
import struct
import subprocess
import tempfile

def report(mmsi):
    p = bytearray(21)
    def put(at, n, value):
        for j in range(n):
            k = at+j
            p[k//8] |= ((value>>(n-j-1))&1)<<(7-k%8)
    put(0,6,1)
    put(8,30,mmsi)
    put(50,10,123)
    put(61,28,18000000)
    put(89,27,36000000)
    put(116,12,900)
    crc=0xffff
    for byte in p:
        crc ^= byte
        for _ in range(8):
            crc = (crc>>1)^(0x8408 if crc&1 else 0)
    p += struct.pack("<H",crc^0xffff)
    bits=[i%2 for i in range(24)]+[0,1,1,1,1,1,1,0]
    ones=0
    for byte in p:
        for j in range(8):
            b=(byte>>j)&1
            bits.append(b)
            ones=ones+1 if b else 0
            if ones==5:
                bits.append(0)
                ones=0
    bits += [0,1,1,1,1,1,1,0]+[0]*12
    level=1
    levels=[level]*4
    for bit in bits:
        if not bit: level=-level
        levels.append(level)
    return levels

def wave(levels, *, bt=.4, amplitude=1200, noise=0, dc=0, ppm=0, phase=.37, seed=42):
    # Gaussian impulse response, sigma in units of symbol duration.
    # Convolution of rectangular frequency pulses with Gaussian lowpass.
    sigma=math.sqrt(math.log(2))/(2*math.pi*bt)
    cdf=lambda t: .5*(1+math.erf(t/(sigma*math.sqrt(2))))
    rng=random.Random(seed)
    sps=5*(1+ppm*1e-6)
    out=[]
    for i in range(int(len(levels)*sps)):
        t=(i+phase)/sps
        k=math.floor(t)
        v=sum(levels[min(max(j,0),len(levels)-1)]*(cdf(t-j)-cdf(t-j-1)) for j in range(k-3,k+4))
        out.append(max(-32768,min(32767,round(amplitude*v+dc+rng.gauss(0,noise)))))
    return struct.pack("<"+"h"*len(out),*out)

def main():
    p=argparse.ArgumentParser()
    p.add_argument("replay")
    p.add_argument("--out",type=pathlib.Path)
    args=p.parse_args()
    cases=[
        ("clean",{},True),
        ("phase",{"phase":3.7},True),
        ("noise",{"noise":150},True),
        ("dc25pct",{"dc":300},False),
        ("dc125pct",{"dc":1500},True),
        ("dc_negative",{"dc":-1500},True),
        ("clock100ppm",{"ppm":100},False),
        ("clock3000ppm",{"ppm":3000},False),
        ("noise_high",{"noise":1000},False),
    ]
    with tempfile.TemporaryDirectory() as temp:
        root=args.out or pathlib.Path(temp)
        root.mkdir(parents=True,exist_ok=True)
        for name,opts,required in cases:
            path=root/(name+".s16le")
            path.write_bytes(wave(report(123456789),**opts))
            text=subprocess.check_output([args.replay,str(path)],text=True)
            ids=re.findall(r"mmsi=(\d+)",text)
            ok=ids==["123456789"]
            print(name, "PASS" if ok else "MISS", text.splitlines()[-1],flush=True)
            if required and not ok:
                raise SystemExit("required synthetic test failed: "+name)
    return 0

if __name__=="__main__":
    raise SystemExit(main())
