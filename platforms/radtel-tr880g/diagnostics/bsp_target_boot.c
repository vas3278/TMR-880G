/* DIAG01 panel bench: normalized HICK8, early UART, fail-closed RF.
 * Readback failure is reported; panel is allowed only with external RF gates low.
 * No TX application, NOR writes or GPS commands. */
#include "bsp_target.h"
#include "bsp_panel.h"
#include <stdio.h>
#include <string.h>
static bsp_boot boot;
static unsigned lcd,keys,ptt_ok,adc,rf,raw_last=65535,raw_draw=65535;
static uint32_t ticks,seq,stable,pending,seen,changed;
static uint32_t last_counter,cycle_rem,cycle_total,ms,scan_at,beat_at,raw_at,draw_at;
static unsigned adc_value=65535;
static uint32_t core_hz=8000000u,cycles_per_ms=8000u;
static uint32_t lcd_cpu_cycles;
static uint32_t dirty,lcd_peak_cycles,lcd_first_frame_ms;
static uint32_t matrix_last,scan_error_at;
static int scan_error_last;
static int low(void){return bsp_mmio_low(&bsp_target_mmio,2,0x8030)||bsp_mmio_low(&bsp_target_mmio,1,0x800)||bsp_mmio_low(&bsp_target_mmio,5,0x100)||bsp_mmio_low(&bsp_target_mmio,0,0x10);}
static int rf_gates(void){return bsp_mmio_check_low(&bsp_target_mmio,2,0x8030)||bsp_mmio_check_low(&bsp_target_mmio,1,0x800)||bsp_mmio_check_low(&bsp_target_mmio,5,0x100);}
static void delay(void *ctx,unsigned us){(void)ctx;for(unsigned n=0;n<us;n++)for(unsigned i=0;i<8;i++)__asm volatile("nop");}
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
static int fast_clock(void){
 stage("clock48_begin",0);
 if(uart_idle())return -1;
 /* Disable the transmitter only after TC; PA11 remains muxed. */
 bsp_target_mmio.write(0,0x4001140cu,0);boot.uart.ready=0;
 bsp_clock_profile cp;
 bsp_clock_result e=bsp_clock_init(&bsp_target_mmio,clock_settle,100000u,&cp);
 if(e!=CLOCK_OK){
  /* Restore UART only if the original HICK8 and APB2 profile are
     still positively identified. Never assume a partially switched clock. */
  if(!hick_ok())return -1;
  if(bsp_uart6_init(&boot.uart,&bsp_target_mmio,8000000u,115200u))return -1;
  stage("clock48_fallback",-(int)e);return 0;
 }
 if(cp.core!=48000000u||cp.apb1!=24000000u||cp.apb2!=48000000u)return -1;
 core_hz=cp.core;cycles_per_ms=core_hz/1000u;
 if(bsp_uart6_init(&boot.uart,&bsp_target_mmio,cp.apb2,115200u))return -1;
 stage("clock48_ready",0);return 0;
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
 if(rf&&fast_clock())return -1;
 if(bsp_panel_set_clock(core_hz))return -1;
 stage("B07_panel_begin",0);
 unsigned apb1_code=(bsp_target_mmio.read(0,0x40023808u)>>10)&7u;
 unsigned apb1_hz=core_hz>>(apb1_code<4?0:apb1_code-3);
 char clock_info[128];int cn=snprintf(clock_info,sizeof clock_info,"{\"event\":\"lcd_clock\",\"hclk_hz\":%lu,\"pclk1_hz\":%u,\"spi_hz\":%u}",(unsigned long)core_hz,apb1_hz,apb1_hz/2u);
 if(cn>0&&(size_t)cn<sizeof clock_info)diag_log_push(&boot.app.log,clock_info,(size_t)cn);
 e=bsp_panel_keys_init();keys=e==0;stage("keyboard",e);
 e=bsp_panel_ptt_init();ptt_ok=e==0;stage("ptt",e);
 e=bsp_panel_adc_init();adc=e==0;stage("side_adc",e);
 e=bsp_panel_init();lcd=e==0;stage("tft",e);
 if(lcd){e=bsp_panel_status(rf,keys,adc);if(e){lcd=0;stage("lcd_queue",e);}}
 bsp_target_mmio.write(0,0xe000e014u,0xffffffu);
 bsp_target_mmio.write(0,0xe000e018u,0);
 bsp_target_mmio.write(0,0xe000e010u,5);
 last_counter=bsp_target_mmio.read(0,0xe000e018u)&0xffffffu;
 boot.ready=1;stage("B09_ready",0);return 0;
}
int bsp_target_service(void){
 if(!boot.ready||rf_gates()||bsp_watchdog_reload(&bsp_target_mmio))return -1;
 /* Free-running downcounter; retain elapsed time even during LCD updates
    (each individual update must be shorter than the ~2.1 s counter period). */
 uint32_t cur=bsp_target_mmio.read(0,0xe000e018u)&0xffffffu;
 uint32_t delta=(last_counter-cur)&0xffffffu;last_counter=cur;cycle_total+=delta;
 uint32_t cycles=delta+cycle_rem;ms+=cycles/cycles_per_ms;cycle_rem=cycles%cycles_per_ms;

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
   char s[256];int n=snprintf(s,sizeof s,"{\"event\":\"heartbeat\",\"seq\":%lu,\"rf_readback\":%s,\"tft\":%u,\"keys\":%u,\"adc\":%u,\"lcd_bytes\":%lu,\"lcd_strips\":%lu,\"lcd_pending\":%u,\"lcd_slice_max_us\":%lu}",(unsigned long)++seq,rf?"true":"false",lcd,keys,adc,(unsigned long)bytes,(unsigned long)strips,pending_count,(unsigned long)((lcd_peak_cycles+core_hz/1000000u-1u)/(core_hz/1000000u)));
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
   if(bytes>=153600u){lcd_first_frame_ms=ms?ms:1;char s[160];int n=snprintf(s,sizeof s,"{\"event\":\"lcd_first_frame\",\"ms\":%lu,\"bytes\":%lu,\"strips\":%lu,\"cpu_us\":%lu}",(unsigned long)lcd_first_frame_ms,(unsigned long)bytes,(unsigned long)strips,(unsigned long)(lcd_cpu_cycles/(core_hz/1000000u)));if(n>0&&(size_t)n<sizeof s)diag_log_push(&boot.app.log,s,(size_t)n);}
  }
 }
 diag_app_report_losses(&boot.app,ms);return 0;
}
