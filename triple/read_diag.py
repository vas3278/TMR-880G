"""Decode captured binary UART stream; no serial library required."""
import struct
import sys

def frames(data):
    pos = 0
    while (start := data.find(b'TRD1', pos)) >= 0:
        if len(data)-start < 88:
            break
        yield struct.unpack_from('<22I', data, start)
        pos = start+88

if __name__ == '__main__':
    for f in frames(open(sys.argv[1], 'rb').read()):
        print('Frame', f[1])
        for i, name in enumerate(('tune','read','gap','tick','lcd','cycle')):
            print(name, 'count/min/max (us):', *f[2+3*i:5+3*i])
        print('late/missed:', *f[20:22])
