import binascii, struct
from w83_collect import decode
def packet(kind,p,seq=1,drops=0):
    b=struct.pack('<2sBBHH',b'\x57\x83',kind,len(p),seq,drops)+p
    return b+struct.pack('<H',binascii.crc_hqx(b,0xffff))
start=packet(1,struct.pack('<IIBBBBBBBBH',0xffffff00,156800000,0,2,3,1,10,20,2,1,650))
samples=packet(2,struct.pack('<IBBBB',0xffffffff,255,255,3,127)+struct.pack('<IBBBBI',0,0,0,0,255,2000),2)
end=packet(3,struct.pack('<IBBBbBBBBB16b',123,0,2,5,-12,1,2,0,2,5,*range(-8,8)),3)
event=packet(4,struct.pack('<IBB',124,0,22),4,1)
buf=bytearray(b'garbage'+start+samples+end+event)
a=list(decode(buf))
assert len(a)==4 and not buf
assert a[0]['window_ms']==20 and a[0]['hang_ms']==650
assert a[1]['samples'][0]['rssi']==511 and a[1]['samples'][0]['voice']==65535
assert a[1]['samples'][0]['dt_us']==1000 and a[1]['samples'][1]['dt_us']==2000
assert a[2]['hold']==-12 and a[2]['evidence']==list(range(-8,8))
assert a[3]['event']==22 and a[3]['drops']==1
bad=bytearray(start);bad[-1]^=1
buf=bad+bytearray(event[:5]);assert not list(decode(buf))
buf.extend(event[5:]);assert list(decode(buf))[0]['seq']==4
assert not list(decode(bytearray(packet(1,b'x'))))
print('PASS W83 Python decoder')
