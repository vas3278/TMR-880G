"""Universal PA5 recorder: receive AIRREC2/3 and store CRC-verified AIRREC2 packets and JSONL metadata.

Serial: python air_record_read.py COM3 --out air.bin
Offline verification: python air_record_read.py --input air.bin
"""
import argparse
import binascii
import json
import pathlib
import struct
import time

MAGIC = b"AIRREC2\n"
HEADER = 80
REGS = (0x67, 0x65, 0x63, 0x64)
CONFIG_REGS = (0x2b, 0x31, 0x43, 0x48, 0x4b, 0x7e, 0x54, 0x55, 0x75, 0x47, 0x30, 0x33)
BLOCK = 128


MAGIC3 = b"AIRREC3\n"


def _crc(data):
    return struct.pack("<H", binascii.crc_hqx(data, 0xffff))


def _expand(packet, head):
    seq, ms, hz, n, cap, batch, flags, mode, sps, settle, code = struct.unpack_from("<HIIHHH5B", packet, 8)
    timer = 75000000
    div = (timer + 4800*sps) // (9600*sps)
    rate = (timer + div//2) // div
    step = (rate + 500)//1000
    rows = (n + step - 1)//step
    out = bytearray(80)
    struct.pack_into("<8s4I7H4B", out, 0, MAGIC, seq, ms, hz, timer, div, rate,
                     n, cap, rows, step, batch, flags, mode, sps, settle)
    out[42:52] = packet[32:42]
    out[52:60] = packet[48:56] if code & 4 else b"\xff"*8
    out[60:66] = packet[42:48]
    out[66:70] = bytes(REGS)
    p = memoryview(packet)[head:-2]
    i = 0
    if code & 1:
        for _ in range(n//32):
            if p[i] == 255 and p[i+1] == 255:
                out.extend(p[i+2:i+50])
                i += 50
                continue
            word, = struct.unpack_from("<H", p, i)
            w, low = word >> 12, word & 4095
            if w > 11:
                raise ValueError
            bits = int.from_bytes(p[i+2:i+2+4*w], "little")
            i += 2+4*w
            mask = (1 << w)-1
            for _ in range(16):
                a, b = low+(bits & mask), low+((bits >> w) & mask)
                if max(a,b) > 4095:
                    raise ValueError
                out.extend((a & 255, (a >> 8) | ((b & 15) << 4), b >> 4))
                bits >>= 2*w
    else:
        i = n*3//2
        out.extend(p[:i])
    if code & 2:
        for j in range(rows):
            for _ in range(4):
                rel = p[i]
                i += 1
                if rel == 255:
                    out.extend(b"\xff"*4)
                else:
                    out.extend(struct.pack("<H", j*step+rel))
                    out.extend(p[i:i+2])
                    i += 2
    else:
        out.extend(p[i:i+rows*16])
        i += rows*16
    if i != len(p) or len(out) != HEADER + n*3//2 + rows*16:
        raise ValueError
    return out + _crc(out)


def frames(buf, wire_size=False):
    """Receive either wire version. Always return canonical AIRREC2."""
    while True:
        i = buf.find(b"AIRREC")
        if i < 0:
            del buf[:max(0, len(buf)-7)]
            return
        del buf[:i]
        if len(buf) < 8:
            return
        if buf[:8] == MAGIC3:
            if len(buf) < 32:
                return
            head = 58 if buf[28] & 4 else 50
            if len(buf) < head:
                return
            n, cap = struct.unpack_from("<HH", buf, 18)
            size = int.from_bytes(buf[29:32], "little")
            if (buf[28] > 7 or not 1 <= buf[26] <= 5 or not 0 <= n <= cap <= 65408
                    or n % BLOCK or size > n*3//2 + ((n+9)//10)*16
                    or _crc(buf[:head-2]) != buf[head-2:head]):
                del buf[0]
                continue
            end = head+size
            if len(buf) < end+2:
                return
            if _crc(buf[:end]) != buf[end:end+2]:
                del buf[0]
                continue
            try:
                legacy = _expand(bytes(buf[:end+2]), head)
            except (IndexError, ValueError, struct.error):
                del buf[0]
                continue
            del buf[:end+2]
            for m, f in frames(legacy):
                yield (m, f, end+2) if wire_size else (m, f)
            continue
        if buf[:8] != MAGIC:
            del buf[0]
            continue
        if len(buf) < HEADER:
            return
        seq, ms, hz, timer = struct.unpack_from("<4I", buf, 8)
        div, rate, n, cap, rows, step, batch = struct.unpack_from("<7H", buf, 24)
        flags, mode, sps, settle = struct.unpack_from("<4B", buf, 38)
        if not (1 <= seq <= batch <= 1000 and 64000010 <= hz <= 600000000 and hz % 10 == 0
                and timer == 75000000 and 1 <= sps <= 5
                and div == (timer + 4800 * sps) // (9600 * sps)
                and rate == (timer + div // 2) // div
                and step == (rate + 500) // 1000
                and 0 < cap <= 65408 and cap % BLOCK == 0 and 0 <= n <= cap
                and n % BLOCK == 0 and rows == (n + step - 1) // step
                and flags <= 15 and (n == cap or flags) and mode <= 2
                and 10 <= settle <= 100 and tuple(buf[66:70]) == REGS):
            del buf[0]
            continue
        end = HEADER + n * 3 // 2 + rows * 16
        if len(buf) < end + 2:
            return
        frame = bytes(buf[:end + 2])
        if binascii.crc_hqx(frame[:-2], 0xffff) != int.from_bytes(frame[-2:], "little"):
            del buf[0]
            continue
        bk = tuple(struct.iter_unpack("<8H", frame[HEADER + n * 3 // 2:end]))
        if any((a == 65535) != (v == 65535) or (a != 65535 and a >= n)
               for row in bk for a, v in zip(row[::2], row[1::2])):
            del buf[0]
            continue
        cfg = dict(zip(CONFIG_REGS, struct.unpack_from("<12H", frame, 42)))
        gain, bandwidth, agc = cfg[0x48], cfg[0x43], cfg[0x7e]
        if all(cfg[k] == 0xffff for k in CONFIG_REGS[5:9]):
            agc = None
            for k in CONFIG_REGS[5:9]:
                del cfg[k]
        meta = dict(seq=seq, uptime_ms=ms, frequency_hz=hz, timer_hz=timer,
                    timer_divider=div, sample_rate_hz=timer / div, rate=rate, n=n,
                    capacity=cap, rows=rows, step=step, batch=batch, flags=flags,
                    mode=("DISC", "FM AF", "AM AF")[mode], nominal_sps_9600=sps,
                    settle_ms=settle, duration_ms=n * div * 1000 / timer,
                    config_regs={f"0x{k:02X}": f"0x{v:04X}" for k, v in cfg.items()},
                    sampled_regs=[f"0x{k:02X}" for k in REGS],
                    af_gain_db_relative_stock=((gain >> 4) & 63) / 2 - 5,
                    af_gain1_db=-6 * ((gain >> 10) & 3), dac_gain_index=gain & 15,
                    alc_enabled=not bool(cfg[0x4b] & 32),
                    agc_fixed=None if agc is None else bool(agc & 0x8000), agc_index=None if agc is None else (agc >> 12) & 7,
                    rf_bw_index=(bandwidth >> 12) & 7, weak_bw_index=(bandwidth >> 9) & 7,
                    bandwidth_mode=(bandwidth >> 4) & 3, demod_gain_db=6 if bandwidth & 4 else 0,
                    rx_filter_bypass=(cfg[0x2b] >> 8) & 7, rx_dc_index=None if agc is None else agc & 7,
                    bk_valid=sum(a != 65535 for row in bk for a in row[::2]), bk=bk)
        del buf[:end+2]
        yield (meta, frame, end+2) if wire_size else (meta, frame)


def unpack_adc(meta, frame):
    for i in range(HEADER, HEADER + meta["n"] * 3 // 2, 3):
        a, b, c = frame[i:i+3]
        yield a | ((b & 15) << 8)
        yield (b >> 4) | (c << 4)


def metadata(meta):
    return {k: v for k, v in meta.items() if k != "bk"}


def offline(path):
    buf, valid, size = bytearray(), 0, 0
    with path.open("rb") as src:
        for chunk in iter(lambda: src.read(65536), b""):
            size += len(chunk)
            buf.extend(chunk)
            for meta, frame in frames(buf):
                valid += len(frame)
                print(json.dumps(metadata(meta), ensure_ascii=False))
    if valid != size or not valid:
        raise SystemExit(f"Invalid/truncated bytes: {size-valid}; valid bytes {valid}")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("port", nargs="?", help="COM port or /dev/ttyUSB0")
    p.add_argument("--input", type=pathlib.Path, help="Verify existing .bin and print per-packet JSON")
    p.add_argument("--out", type=pathlib.Path, default=pathlib.Path("air.bin"))
    p.add_argument("--baud", type=int, default=115200)
    p.add_argument("--count", type=int, help="Optional expected count; by default read firmware batch")
    p.add_argument("--idle-timeout", type=float, default=120, help="Seconds without a complete packet")
    args = p.parse_args()
    if args.input:
        offline(args.input)
        return
    if not args.port or (args.count is not None and not 1 <= args.count <= 1000) or args.idle_timeout <= 0:
        p.error("port, count (1..1000), positive idle-timeout required")
    import serial
    path = args.out
    if path.exists() or path.with_suffix(".jsonl").exists():
        path = path.with_name(f"{path.stem}-{time.time_ns()}{path.suffix}")
    side = path.with_suffix(".jsonl")
    if side == path:
        p.error("choose a binary output filename, not .jsonl")
    buf, seen, expected, failed = bytearray(), 0, args.count, False
    print("SERVICE -> TELEMET. -> AIR REC -> START (M). EXIT stops after current packet.", flush=True)
    with serial.Serial(args.port, args.baud, timeout=.05) as port, path.open("xb") as out, side.open("x", encoding="utf-8") as js:
        deadline = time.monotonic() + args.idle_timeout
        try:
            while time.monotonic() < deadline and (expected is None or seen < expected):
                buf.extend(port.read(min(4096, port.in_waiting or 1)))
                for meta, frame in frames(buf):
                    if meta["seq"] <= seen:
                        failed = True
                        print("New/duplicate series detected. Previous data preserved.", flush=True)
                        break
                    if expected is None:
                        expected = meta["batch"]
                    if meta["batch"] != expected or meta["seq"] != seen + 1:
                        failed = True
                        print("Sequence/batch mismatch. Valid received packet is preserved.", flush=True)
                    out.write(frame)
                    out.flush()
                    js.write(json.dumps(metadata(meta), ensure_ascii=False) + "\n")
                    js.flush()
                    seen = meta["seq"]
                    print(f'{seen}/{expected}: {meta["frequency_hz"]} Hz, {meta["n"]} samples, '
                          f'{meta["duration_ms"]:.1f} ms, flags={meta["flags"]}', flush=True)
                    deadline = time.monotonic() + args.idle_timeout
                    if meta["flags"]:
                        failed = True
                    if failed or seen >= expected:
                        break
                if failed:
                    break
        except KeyboardInterrupt:
            failed = True
            print("Stopped by operator; press EXIT on the radio.", flush=True)
    print(f"Saved {seen}/{expected}: {path}; {side}", flush=True)
    if not seen:
        path.unlink(missing_ok=True)
        side.unlink(missing_ok=True)
    if failed or seen != expected:
        raise SystemExit("Incomplete series; received valid packets preserved.")


if __name__ == "__main__":
    main()
