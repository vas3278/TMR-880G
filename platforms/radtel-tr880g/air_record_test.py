"""Roundtrip firmware C writer to harvester, fragmented UART and damaged data."""
import pathlib
import sys
from air_record_read import frames, unpack_adc

raw = pathlib.Path(sys.argv[1]).read_bytes()
buf = bytearray()
out = []
for i in range(0, len(raw), 37):
    buf.extend(raw[i:i+37])
    out.extend(frames(buf))
assert not buf and len(out) == 10
for i, (meta, frame) in enumerate(out):
    sps = i // 2 + 1
    assert meta["seq"] == i % 2 + 1 and meta["batch"] == 2
    assert meta["nominal_sps_9600"] == sps and meta["frequency_hz"] == 161975000 + sps * 10000
    assert meta["n"] == meta["capacity"] - (128 if i % 2 else 0)
    assert meta["flags"] == (8 if i % 2 else 0)
    assert meta["af_gain_db_relative_stock"] == 18 and not meta["alc_enabled"]
    assert list(unpack_adc(meta, frame)) == [(j + sps * 11) % 4096 for j in range(meta["n"])]
    for j, row in enumerate(meta["bk"]):
        for k, (pos, value) in enumerate(zip(row[::2], row[1::2])):
            want = j * meta["step"] + k
            assert (pos, value) == ((want, 0x1000 + j * 4 + k) if want < meta["n"] else (65535, 65535))
    assert meta["config_regs"]["0x48"] == "0xB2E8"
damaged = bytearray(out[0][1])
damaged[100] ^= 1
assert [m["seq"] for m, _ in frames(damaged + bytearray(out[1][1]))] == [2]
assert not list(frames(bytearray(out[0][1][:-1])))
print("PASS: CRC rejection, resynchronization, all 12-bit samples/configuration and individually timestamped BK registers")

# Legacy fixture has all twelve readings. Current firmware leaves four holes.
import binascii
assert out[0][0]["agc_index"] == 1
current = bytearray(out[0][1])
current[52:60] = b"\xff" * 8
current[-2:] = binascii.crc_hqx(current[:-2], 0xffff).to_bytes(2, "little")
meta, frame = next(frames(current))
assert meta["agc_index"] is meta["rx_dc_index"] is meta["agc_fixed"] is None
assert len(meta["config_regs"]) == 8 and meta["config_regs"]["0x47"] == "0x6140"
assert frame[80:-2] == out[0][1][80:-2]
