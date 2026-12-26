/* DIAG01 panel bench: normalized HICK8, early UART, fail-closed RF.
 * Readback failure is reported; panel is allowed only with external RF gates low.
 * No TX application, NOR writes or GPS commands. */
#include "bsp_target.h"
#include "bsp_panel.h"
#include "bsp_gps.h"
#include "bsp_nor_id.h"
#include <stdio.h>
#include <string.h>
static bsp_boot boot;
static bsp_gps gps;
static unsigned gps_ok;
static unsigned lcd,keys,ptt_ok,adc,rf,raw_last=65535,raw_draw=65535;
static uint32_t ticks,seq,stable,pending,seen,changed;
static uint32_t last_counter,cycle_rem,cycle_total,ms,scan_at,beat_at,raw_at,draw_at;
static unsigned adc_value=65535;
static uint32_t core_hz=8000000u,cycles_per_ms=8000u;
static uint32_t lcd_cpu_cycles,lcd_base_bytes,lcd_base_strips;
static uint32_t dirty,lcd_peak_cycles,lcd_first_frame_ms,loop_peak_cycles;
static uint32_t matrix_last,scan_error_at;
static int scan_error_last;
static int low(void){return bsp_mmio_low(&bsp_target_mmio,2,0x8030)||bsp_mmio_low(&bsp_target_mmio,1,0x800)||bsp_mmio_low(&bsp_target_mmio,5,0x100)||bsp_mmio_low(&bsp_target_mmio,0,0x10);}
static int rf_gates(void){return bsp_mmio_check_low(&bsp_target_mmio,2,0x8030)||bsp_mmio_check_low(&bsp_target_mmio,1,0x800)||bsp_mmio_check_low(&bsp_target_mmio,5,0x100);}
static void delay(void *ctx,unsigned us){(void)ctx;for(unsigned n=0;n<us;n++)for(unsigned i=0;i<core_hz/1000000u;i++)__asm volatile("nop");}
static void flush(void){
 for(unsigned n=0;n<100000u&&boot.app.log.used;n++){bsp_uart6_drain(&boot.uart,&boot.app.log,128);if(!(n&255u))(void)bsp_watchdog_reload(&bsp_target_mmio);}
}
static void stage_record(const char *name,int status){
 char s[128];int n=snprintf(s,sizeof s,"{\"event\":\"startup\",\"stage\":\"%s\",\"status\":%d}",name,status);
 if(n>0&&(size_t)n<sizeof s)diag_log_push(&boot.app.log,s,(size_t)n);
}
static void stage(const char *name,int status){stage_record(name,status);flush();}
static int hick_ok(void){
 const bsp_mmio *m=&bsp_target_mmio;
 return (m->read(0,0x40023800u)&3u)==3u&&!(m->read(0,0x40023808u)&0xe0ffu)&&
 !(m->read(0,0x400238a0u)&0x4000u)&&!(m->read(0,0x400238a4u)&0x70030u);
}
/* Keep the proven HICK8 entry and RF shutdown. Change clock only after
 * all early checks and a fully transmitted diagnostic marker. */
static void clock_settle(void *ctx){
 (void)ctx;
 for(unsigned i=0;i<64;i++)__asm volatile("nop");
 __asm volatile("dsb sy\nisb sy" ::: "memory");
}
static int uart_idle(void){
 flush();
 if(boot.app.log.used)return -1;
 for(unsigned i=0;i<100000u;i++){
  if(bsp_target_mmio.read(0,0x40011400u)&0x40u)return 0;
  if(!(i&255u)&&bsp_watchdog_reload(&bsp_target_mmio))return -1;
 }
 return -1;
}
static int fast_clock(uint32_t hz){
 stage("clock_begin",(int)(hz/1000000u));
 if(uart_idle())return -1;
 /* Disable the transmitter only after TC; PA11 remains muxed. */
 bsp_target_mmio.write(0,0x4001140cu,0);boot.uart.ready=0;
 bsp_clock_profile cp;
 bsp_clock_result e=bsp_clock_select(&bsp_target_mmio,clock_settle,100000u,hz,&cp);
 if(e!=CLOCK_OK){
  /* Restore UART only if the original HICK8 and APB2 profile are
     still positively identified. Never assume a partially switched clock. */
  if(!hick_ok()&&bsp_clock_recover_hick(&bsp_target_mmio,clock_settle,100000u)!=CLOCK_OK)return -1;
  if(!hick_ok())return -1;
  if(bsp_uart6_init(&boot.uart,&bsp_target_mmio,8000000u,115200u))return -1;
  core_hz=8000000u;cycles_per_ms=8000u;stage("clock_fallback",-(int)e);return 1;
 }
 if(cp.core!=hz||cp.apb2!=hz)return -1;
 core_hz=cp.core;cycles_per_ms=core_hz/1000u;
 if(bsp_uart6_init(&boot.uart,&bsp_target_mmio,cp.apb2,115200u))return -1;
 stage("clock_ready",(int)(hz/1000000u));return 0;
}
static unsigned bus_hz(void){
 unsigned code=(bsp_target_mmio.read(0,0x40023808u)>>10)&7u;
 return core_hz>>(code<4?0:code-3);
}
static unsigned spi_div(void){return bus_hz()>24000000u?4u:2u;}
static uint32_t bench_check(uint32_t v){
 /* Deterministic integer workload, independent reference result. */
 return v*1664525u+1013904223u;
}
static int frame_bench(unsigned pattern,unsigned value){
 uint32_t bytes,strips;unsigned pending_count;
 bsp_panel_metrics(&bytes,&strips,&pending_count);
 uint32_t base_bytes=bytes,base_strips=strips,elapsed=0,cpu=0,peak=0,loop_peak=0,loops=0;
 uint32_t last=bsp_target_mmio.read(0,0xe000e018u)&0xffffffu;
 if(bsp_panel_bench(pattern,value))return -1;
 uint32_t x=0x12345678u;
 for(;;){
  uint32_t start=bsp_target_mmio.read(0,0xe000e018u)&0xffffffu;
  uint32_t gap=(last-start)&0xffffffu;last=start;elapsed+=gap;if(gap>loop_peak)loop_peak=gap;
  if(elapsed/core_hz>=8u||loops>=2000000u||rf_gates()||bsp_watchdog_reload(&bsp_target_mmio))return -2;
  for(unsigned i=0;i<16;i++)x=bench_check(x);
  loops++;
  bsp_uart6_drain(&boot.uart,&boot.app.log,8);
  uint32_t begin=bsp_target_mmio.read(0,0xe000e018u)&0xffffffu;
  int e=bsp_panel_service(elapsed/cycles_per_ms);
  uint32_t cost=(begin-bsp_target_mmio.read(0,0xe000e018u))&0xffffffu;
  cpu+=cost;if(cost>peak)peak=cost;
  if(e)return e;
  bsp_panel_metrics(&bytes,&strips,&pending_count);
  if(!pending_count)break;
 }
 elapsed+=(last-(bsp_target_mmio.read(0,0xe000e018u)&0xffffffu))&0xffffffu;
 /* Verify actual transfer counts and CPU arithmetic for every profile. */
 uint32_t expect=0x12345678u,a=1664525u,k=1013904223u,n=loops*16u;
 while(n){if(n&1u)expect=expect*a+k;k=k*(a+1u);a=a*a;n>>=1;}
 if(x!=expect||bytes-base_bytes!=153600u||strips-base_strips!=80u)return -3;
 char s[256];unsigned scale=core_hz/1000000u;
 int len=snprintf(s,sizeof s,"{\"event\":\"clock_frame\",\"cpu_hz\":%lu,\"spi_hz\":%u,\"pattern\":%u,\"elapsed_us\":%lu,\"cpu_us\":%lu,\"slice_max_us\":%lu,\"loop_max_us\":%lu,\"loops\":%lu,\"bytes\":%lu,\"check\":%lu}",(unsigned long)core_hz,bus_hz()/spi_div(),pattern,(unsigned long)(elapsed/scale),(unsigned long)(cpu/scale),(unsigned long)(peak/scale),(unsigned long)(loop_peak/scale),(unsigned long)loops,(unsigned long)(bytes-base_bytes),(unsigned long)x);
 if(len>0&&(size_t)len<sizeof s)diag_log_push(&boot.app.log,s,(size_t)len);
 flush();return 0;
}
static int clock_sweep(void){
 static const uint32_t hz[]={8000000u,24000000u,48000000u,72000000u,96000000u,120000000u,135000000u,150000000u};
 if(bsp_panel_init())return -1;
 bsp_target_mmio.write(0,0xe000e014u,0xffffffu);
 bsp_target_mmio.write(0,0xe000e018u,0);bsp_target_mmio.write(0,0xe000e010u,5);
 unsigned passed=0;
 for(unsigned i=0;i<sizeof hz/sizeof hz[0];i++){
  if(i){
   if(bsp_panel_suspend())return -2;
   int e=fast_clock(hz[i]);if(e<0)return -3;
   if(bsp_panel_set_clock(core_hz))return -4;
   if(!e){const bsp_io io={.ctx=&boot.rf,.rf_read=bsp_rf_read,.rf_write=bsp_rf_off_write};int re=bsp_rf_verify_off(&io);stage("clock_rf_readback",re);if(re)return -6;}
   if(bsp_panel_resume(spi_div()))return -4;
   if(e>0){stage("clock_sweep_recovered",(int)(hz[i]/1000000u));break;}
  }
  int e=frame_bench(1,0x2104u);if(!e)e=frame_bench(2,core_hz/1000000u);
  if(e){stage("clock_frame_fail",e);return -5;}
  passed++;
 }
 stage("clock_sweep_passed",(int)passed);
 return 0;
}
int bsp_target_boot(void){
 diag_app_init(&boot.app,0);
 if(!hick_ok())return -1;
 if(bsp_uart6_init(&boot.uart,&bsp_target_mmio,8000000,115200))return -1;
 stage("B06_ram_hick8",0);
 int e=bsp_target_prepare(&boot.identity);stage("cpu",e);if(e)return -1;
 e=low();stage("external_low",e);if(e)return -1;
 e=bsp_watchdog_reload(&bsp_target_mmio);stage("watchdog",e);if(e)return -1;
 e=bsp_rf_prepare(&boot.rf,&bsp_target_mmio,delay);stage("rf_bus",e);
 if(!e){const bsp_io io={.ctx=&boot.rf,.rf_read=bsp_rf_read,.rf_write=bsp_rf_off_write};e=bsp_rf_verify_off(&io);}
 rf=!e;stage("rf_off_readback",e);
 if(rf_gates())return -1;
 /* RF write-only shutdown already attempted in ASM; never enable TX even if
    readback failed. Do not retry RF writes after turning on the backlight. */
 char id[160];int n=snprintf(id,sizeof id,"{\"event\":\"target_identity\",\"pid\":%lu,\"series\":%lu,\"flash_kib\":%lu,\"core_hz_nominal\":8000000}",(unsigned long)boot.identity.pid,(unsigned long)boot.identity.series,(unsigned long)boot.identity.flash_kib);
 if(n>0&&(size_t)n<sizeof id)diag_log_push(&boot.app.log,id,(size_t)n);
 if(rf){e=clock_sweep();if(e){stage("clock_sweep_fail",e);return -1;}lcd=1;}
 else {e=bsp_panel_init();lcd=e==0;}
 if(bsp_panel_set_clock(core_hz))return -1;
 stage("B07_panel_begin",0);
 unsigned apb1_code=(bsp_target_mmio.read(0,0x40023808u)>>10)&7u;
 unsigned apb1_hz=core_hz>>(apb1_code<4?0:apb1_code-3);
 char clock_info[128];int cn=snprintf(clock_info,sizeof clock_info,"{\"event\":\"lcd_clock\",\"hclk_hz\":%lu,\"pclk1_hz\":%u,\"spi_hz\":%u}",(unsigned long)core_hz,apb1_hz,apb1_hz/spi_div());
 if(cn>0&&(size_t)cn<sizeof clock_info)diag_log_push(&boot.app.log,clock_info,(size_t)cn);
 e=bsp_panel_keys_init();keys=e==0;stage("keyboard",e);
 e=bsp_panel_ptt_init();ptt_ok=e==0;stage("ptt",e);
 e=bsp_panel_adc_init();adc=e==0;stage("side_adc",e);
 stage("tft",lcd?0:-1);
 /* Read-only NOR identification once, no storage mutation. */
 uint8_t jedec[3]={0};e=bsp_nor_id(&bsp_target_mmio,delay,jedec);
 char nor[112];int nn=snprintf(nor,sizeof nor,"{\"event\":\"nor_jedec\",\"status\":%d,\"id\":\"%02X%02X%02X\"}",e,(unsigned)jedec[0],(unsigned)jedec[1],(unsigned)jedec[2]);
 if(nn>0&&(size_t)nn<sizeof nor)diag_log_push(&boot.app.log,nor,(size_t)nn);
 /* GPS power and RX only after the clock sweep; no commands to GNSS. */
 if(rf){e=bsp_gps_init(&gps,&bsp_target_mmio,&boot.app.stream,&boot.app.log,bus_hz(),0);gps_ok=e==0;stage("gps_rx",e);}
 if(lcd){unsigned count;bsp_panel_metrics(&lcd_base_bytes,&lcd_base_strips,&count);e=bsp_panel_status(rf,keys,adc);if(e){lcd=0;stage("lcd_queue",e);}}
 bsp_target_mmio.write(0,0xe000e014u,0xffffffu);
 bsp_target_mmio.write(0,0xe000e018u,0);
 bsp_target_mmio.write(0,0xe000e010u,5);
 last_counter=bsp_target_mmio.read(0,0xe000e018u)&0xffffffu;
 boot.ready=1;stage("B09_ready",0);return 0;
}
int bsp_target_service(void){
 if(!boot.ready||rf_gates()||bsp_watchdog_reload(&bsp_target_mmio))return -1;
 /* Free-running 24-bit counter; every foreground visit must be shorter
    than the wrap interval (111.8 ms at the highest nominal clock). */
 uint32_t cur=bsp_target_mmio.read(0,0xe000e018u)&0xffffffu;
 uint32_t delta=(last_counter-cur)&0xffffffu;last_counter=cur;cycle_total+=delta;if(delta>loop_peak_cycles)loop_peak_cycles=delta;
 uint32_t cycles=delta+cycle_rem;ms+=cycles/cycles_per_ms;cycle_rem=cycles%cycles_per_ms;
 if(gps_ok){int e=bsp_gps_poll(&gps,ms);if(e){gps_ok=0;stage_record("gps_poll_fail",e);}}

 /* Service physical inputs on every loop; only timestamp checks during
    electrical settling or ADC conversion. UI sample cadence is 10 ms. */
 if(keys){
  uint16_t matrix=0;int e=bsp_panel_key_step(cycle_total,&matrix);
  if(e>0){
   diag_app_key(&boot.app,matrix,ms);
   matrix_last=0;
   for(unsigned i=0;i<16;i++)if(matrix&(1u<<i)){int k=diag_key((uint16_t)(1u<<i));if(k>=0)matrix_last|=1u<<k;}
  }
  if(e!=0){
   int status=e<0?e:0;
   if(status!=scan_error_last||(status&&ms-scan_error_at>=1000u)){
    char s[96];int n=snprintf(s,sizeof s,"{\"event\":\"matrix_scan\",\"status\":%d,\"ms\":%lu}",status,(unsigned long)ms);
    if(n>0&&(size_t)n<sizeof s)diag_log_push(&boot.app.log,s,(size_t)n);
    scan_error_at=ms;scan_error_last=status;
   }
  }
 }
 if(adc){
  unsigned v;int e=bsp_panel_adc_step(cycle_total,&v);
  if(e>0)adc_value=v;
  else if(e<0){adc=0;adc_value=65535;stage_record("side_adc_timeout",e);}
 }
 if(ms-scan_at>=10u){
  scan_at=ms;ticks++;
  unsigned raw=adc_value;uint32_t mask=matrix_last;
  if(ptt_ok&&bsp_panel_ptt())mask|=1u<<16;
  if(adc&&raw<=4095){
   if(raw>=1300&&raw<2000)mask|=1u<<17;
   if(raw>=2000&&raw<2850)mask|=1u<<18;
   if(raw>=2850&&raw<=3100)mask|=1u<<19;
   unsigned delta=raw>raw_last?raw-raw_last:raw_last-raw;
   if(delta>=16||ms-raw_at>=1000u){char s[100];int n=snprintf(s,sizeof s,"{\"event\":\"side_adc\",\"raw\":%u,\"tick\":%lu}",raw,(unsigned long)ticks);if(n>0&&(size_t)n<sizeof s)diag_log_push(&boot.app.log,s,(size_t)n);raw_last=raw;raw_at=ms;}
  }
  if(mask!=pending){pending=mask;changed=ms;}
  else if(mask!=stable&&ms-changed>=20u){
   uint32_t diff=stable^mask;stable=mask;seen|=mask;dirty|=diff;
   char s[160];int n=snprintf(s,sizeof s,"{\"event\":\"panel_keys\",\"mask\":%lu,\"changed\":%lu,\"seen\":%lu,\"adc\":%u,\"tick\":%lu}",(unsigned long)stable,(unsigned long)diff,(unsigned long)seen,raw,(unsigned long)ticks);
   if(n>0&&(size_t)n<sizeof s)diag_log_push(&boot.app.log,s,(size_t)n);
  }
  if(ms-beat_at>=1000u){
   beat_at=ms;uint32_t bytes,strips;unsigned pending_count;
   bsp_panel_metrics(&bytes,&strips,&pending_count);
   char s[352];int n=snprintf(s,sizeof s,"{\"event\":\"heartbeat\",\"seq\":%lu,\"rf_readback\":%s,\"tft\":%u,\"keys\":%u,\"adc\":%u,\"lcd_bytes\":%lu,\"lcd_strips\":%lu,\"lcd_pending\":%u,\"lcd_slice_max_us\":%lu,\"loop_max_us\":%lu,\"gps_bytes\":%lu,\"gps_errors\":%lu}",(unsigned long)++seq,rf?"true":"false",lcd,keys,adc,(unsigned long)bytes,(unsigned long)strips,pending_count,(unsigned long)((lcd_peak_cycles+core_hz/1000000u-1u)/(core_hz/1000000u)),(unsigned long)((loop_peak_cycles+core_hz/1000000u-1u)/(core_hz/1000000u)),(unsigned long)gps.bytes,(unsigned long)gps.errors);
   if(n>0&&(size_t)n<sizeof s)diag_log_push(&boot.app.log,s,(size_t)n);
  }
 }
 bsp_uart6_drain(&boot.uart,&boot.app.log,128);
 /* Publish at most one zone; transfer and rendering advance independently. */
 if(lcd&&dirty){unsigned i=0;while(!(dirty&(1u<<i)))i++;dirty&=~(1u<<i);if(bsp_panel_draw(i,(stable>>i)&1u,(seen>>i)&1u))lcd=0;}
 else if(lcd&&raw_last!=65535&&(raw_draw==65535||ms-draw_at>=200u)&&(raw_draw==65535||((raw_draw>raw_last?raw_draw-raw_last:raw_last-raw_draw)>=8u))){raw_draw=raw_last;draw_at=ms;if(bsp_panel_raw(raw_draw))lcd=0;}
 if(lcd){
  uint32_t start=bsp_target_mmio.read(0,0xe000e018u)&0xffffffu;
  int e=bsp_panel_service(ms);
  uint32_t elapsed=(start-bsp_target_mmio.read(0,0xe000e018u))&0xffffffu;
  if(elapsed>lcd_peak_cycles)lcd_peak_cycles=elapsed;
  lcd_cpu_cycles+=elapsed;
  if(e){lcd=0;stage_record("lcd_dma_fault",e);}
  else if(!lcd_first_frame_ms){uint32_t bytes,strips;unsigned pending_count;bsp_panel_metrics(&bytes,&strips,&pending_count);
   if(bytes-lcd_base_bytes>=153600u){lcd_first_frame_ms=ms?ms:1;char s[160];int n=snprintf(s,sizeof s,"{\"event\":\"lcd_first_frame\",\"ms\":%lu,\"bytes\":%lu,\"strips\":%lu,\"cpu_us\":%lu}",(unsigned long)lcd_first_frame_ms,(unsigned long)(bytes-lcd_base_bytes),(unsigned long)(strips-lcd_base_strips),(unsigned long)(lcd_cpu_cycles/(core_hz/1000000u)));if(n>0&&(size_t)n<sizeof s)diag_log_push(&boot.app.log,s,(size_t)n);}
  }
 }
 diag_app_report_losses(&boot.app,ms);return 0;
}
