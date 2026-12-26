import argparse, csv, struct, time, zlib
import serial
p=argparse.ArgumentParser()
p.add_argument("port")
p.add_argument("--baud",type=int,default=115200,choices=[9600,19200,38400,57600,115200,230400,460800])
p.add_argument("--output",default=time.strftime("tdr4_%Y%m%d_%H%M%S.csv"))
a=p.parse_args()
names="magic seq ms hz rssi_voice noise_glitch_phase_slot sql_flags diag_seq window_count diag_ms missed late trace_seq trace_flags r n g v a c d bg_r bg_n bg_k acc af_packed af_sum af_count af_epoch".split()
names += [f"{k}_{s}" for k in ("period_us","dwell_us","period_max_us","visits") for s in "ABC"]
names += "loop_us loop_max_us tune_us read_us lcd_us tick_us uart_us render_us adc_us key_us gap_min_us gap_max_us read_max_us tune_max_us tick_max_us lcd_max_us uart_skipped tone_flags tone_wait_us current_window_count phase_age_us cycle_max_us gap_count crc".split()
magic=b"TDR4"
buf=bytearray()
bad=0
with serial.Serial(a.port,a.baud,timeout=.1) as ser, open(a.output,"w",newline="") as f:
 w=csv.writer(f);w.writerow(["host_s","crc_errors"]+names);start=time.monotonic()
 try:
  while True:
   buf.extend(ser.read(ser.in_waiting or 1))
   while True:
    i=buf.find(magic)
    if i<0:
     del buf[:-3];break
    del buf[:i]
    if len(buf)<260:break
    packet=buf[:260]
    if zlib.crc32(packet[:256])!=struct.unpack_from("<I",packet,256)[0]:
     bad+=1;del buf[:1];continue
    values=struct.unpack("<14I11f40I",packet)
    w.writerow([round(time.monotonic()-start,6),bad,*values]);f.flush()
    del buf[:260]
 except KeyboardInterrupt:
  pass
