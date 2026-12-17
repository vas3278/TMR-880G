/* TMR functional bench. Proven early startup, 150 MHz, primary RX only. */
#include "diagnostics/bsp_target.h"
#include "tmr_radio.h"
#include "tmr_ui.h"
#include "../../triple/integration.h"
#include "../../triple/loop.h"
#include "diagnostics/bsp_panel.h"
#include "diagnostics/bsp_gps.h"

#include <stdio.h>
#include <string.h>
static bsp_boot boot;
static bsp_gps gps;
static unsigned gps_ok;
static unsigned lcd,keys,ptt_ok,adc,rf;
static uint32_t core_hz=8000000u,cycles_per_ms=8000u;
static RtTmrRadio radio;
static TrRuntime runtime;
static TrLoop loop;
static RtTmrUi ui;
static TrDisplayView view;
static TrRxIO rx;
static uint32_t last_counter,cycle_total,us,us_rem,beat_at,draw_at,seq,loop_peak;
static uint16_t matrix;
static unsigned adc_value=65535;
static bool timed,lit=true,reported_fault;
static int low(void){return bsp_mmio_low(&bsp_target_mmio,2,0x8030)||bsp_mmio_low(&bsp_target_mmio,1,0x800)||bsp_mmio_low(&bsp_target_mmio,5,0x100)||bsp_mmio_low(&bsp_target_mmio,0,0x10);}
static int rf_gates(void){return bsp_mmio_check_low(&bsp_target_mmio,2,0x8030)||bsp_mmio_check_low(&bsp_target_mmio,1,0x800);}
static uint32_t counter(void){return bsp_target_mmio.read(0,0xe000e018u)&0xffffffu;}
static void delay(void *ctx,unsigned duration){
 (void)ctx;
 if(timed){uint32_t t=counter(),cycles=duration*(core_hz/1000000u);while(((t-counter())&0xffffffu)<cycles){}}
 else for(unsigned n=0;n<duration;n++)for(unsigned i=0;i<core_hz/1000000u;i++)__asm volatile("nop");
}
static uint32_t update_time(void){
 uint32_t cur=counter(),delta=(last_counter-cur)&0xffffffu;last_counter=cur;cycle_total+=delta;
 unsigned scale=core_hz/1000000u;uint32_t n=us_rem+delta;us+=n/scale;us_rem=n%scale;return us;
}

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

static bool tx_start(void *ctx,unsigned slot,TrPower power){(void)ctx;(void)slot;(void)power;return false;}
static bool tx_active(void *ctx){(void)ctx;return false;}
static void tx_stop(void *ctx){(void)ctx;}
static const TrTxIO tx={.start=tx_start,.active=tx_active,.stop=tx_stop};
int bsp_target_boot(void){
 diag_app_init(&boot.app,0);
 if(!hick_ok()||bsp_uart6_init(&boot.uart,&bsp_target_mmio,8000000,115200))return -1;
 stage("TMR_B06",0);
 int e=bsp_target_prepare(&boot.identity);stage("cpu",e);if(e)return -1;
 if(low()||bsp_watchdog_reload(&bsp_target_mmio))return -1;
 e=bsp_rf_prepare(&boot.rf,&bsp_target_mmio,delay);stage("rf_bus",e);
 if(!e){const bsp_io io={.ctx=&boot.rf,.rf_read=bsp_rf_read,.rf_write=bsp_rf_off_write};e=bsp_rf_verify_off(&io);}
 rf=!e;stage("rf_off_readback",e);if(!rf||rf_gates())return -1;
 e=fast_clock(150000000u);if(e<0)return -1;
 if(bsp_panel_set_clock(core_hz))return -1;
 /* Recheck RF off after the clock transition, before backlight/audio. */
 const bsp_io io={.ctx=&boot.rf,.rf_read=bsp_rf_read,.rf_write=bsp_rf_off_write};
 e=bsp_rf_verify_off(&io);stage("rf_clock_readback",e);if(e)return -1;
 e=bsp_panel_init();lcd=e==0;if(lcd&&bsp_panel_spi_div(spi_div()))lcd=0;stage("tft",lcd?0:-1);
 e=bsp_panel_keys_init();keys=e==0;stage("keyboard",e);
 e=bsp_panel_ptt_init();ptt_ok=e==0;stage("ptt",e);
 e=bsp_panel_adc_init();adc=e==0;stage("side_adc",e);
 if(!lcd||!keys||!ptt_ok||!adc)return -1;
 TRIPLE_InitOnce();
 /* Keep all original semantics; default marine 16, river 22,
    direct/aviation initialized by the shared core, not local channel tables. */
 gTriple.selected=0;
 (void)tr_channel_select(&gTriple,16);
 gTriple.selected=1;gTriple.slot[1].mode=TR_RIVER;
 (void)tr_channel_select(&gTriple,22);
 gTriple.selected=2;gTriple.slot[2].mode=TR_AVIA;
 (void)tr_channel_select(&gTriple,1);
 gTriple.selected=0;
 gTriple.language=1; /* Existing core language setting; native labels temporary. */
 gTriple.diag_mode=TR_DIAG_OFF;
 /* Unknown calibration, no persistent stores and TX never enabled. */
 tr_runtime_init(&runtime);rt_tmr_radio_init(&radio,&boot.rf);rx=rt_tmr_radio_io(&radio);
 e=bsp_gps_init(&gps,&bsp_target_mmio,&boot.app.stream,&boot.app.log,bus_hz(),0);gps_ok=e==0;stage("gps_rx",e);
 bsp_target_mmio.write(0,0xe000e014u,0xffffffu);bsp_target_mmio.write(0,0xe000e018u,0);bsp_target_mmio.write(0,0xe000e010u,5);
 last_counter=counter();timed=true;tr_loop_init(&loop,0);
 tr_runtime_view(&runtime,&gTriple,0,0,&view);
 if(rt_tmr_ui_update(&ui,&view,false))return -1;
 boot.ready=1;stage("TMR_READY_TX_INHIBITED",0);return 0;
}
int bsp_target_service(void){
 if(!boot.ready||rf_gates()||bsp_watchdog_reload(&bsp_target_mmio))return -1;
 uint32_t start=update_time(),gap=tr_loop_clock(&loop,start);
 if(gap>loop_peak)loop_peak=gap;
 /* Cooperative panel input; raw PTT sampled independently every iteration. */
 uint16_t m=0;int e=bsp_panel_key_step(cycle_total,&m);
 if(e>0)matrix=m;
 else if(e<0)matrix=0; /* ambiguous scan cannot generate a key */
 if(adc){unsigned v;e=bsp_panel_adc_step(cycle_total,&v);if(e>0)adc_value=v;
  else if(e<0){adc=0;adc_value=65535;}}
 uint8_t raw=rt_tmr_ptt(bsp_panel_ptt(),adc_value);
 if(tr_loop_keys_due(&loop,start))tr_loop_key(&loop,rt_tmr_key(matrix),raw);
 TrRxPhase phase=runtime.rx.phase;
 uint32_t tunes=radio.tunes;
 TrEvent event=tr_runtime_tick_tx(&runtime,&gTriple,&rx,&tx,start,loop.ms,loop.key,raw,true);
 uint32_t after=update_time();
 /* Shared scheduler's tune API is synchronous. Its settle origin must be
    after actual hardware writes, not before them. */
 if(runtime.rx.phase==TR_SETTLE&&(phase!=TR_SETTLE||radio.tunes!=tunes))runtime.rx.since=after;
 if(raw&&radio.tuned)rt_tmr_radio_off(&radio);
 if(event==EV_SAVE){runtime.notice=2;runtime.notice_since=loop.ms;stage_record("settings_ram_only",0);}
 if(radio.fault&&!reported_fault){reported_fault=true;stage_record("primary_rx_fault",1);}
 if(gps_ok){e=bsp_gps_poll(&gps,loop.ms);if(e)gps_ok=0;}
 bool light=tr_loop_light(&loop,&gTriple,&runtime,event,false)!=0;
 if(light!=lit){bsp_panel_light(light);lit=light;}
 if(lcd&&loop.ms-draw_at>=100u){
  draw_at=loop.ms;tr_runtime_view(&runtime,&gTriple,loop.ms,0,&view);
  /* Provisional calibration must never be shown as measured dBm. */
  for(unsigned i=0;i<3;i++)view.row[i].dbm_valid=false;
  if(rt_tmr_ui_update(&ui,&view,radio.fault))lcd=0;
 }
 if(lcd&&bsp_panel_service(loop.ms)){lcd=0;stage_record("lcd_fault",1);}
 if(loop.ms-beat_at>=1000u){
  beat_at=loop.ms;char s[300];
  int n=snprintf(s,sizeof s,"{\"event\":\"tmr_heartbeat\",\"seq\":%lu,\"cpu_hz\":%lu,\"slot\":%d,\"phase\":%u,\"hz\":%lu,\"tunes\":%lu,\"samples\":%lu,\"rf_errors\":%lu,\"raw_ptt\":%u,\"matrix\":%u,\"adc\":%u,\"loop_max_us\":%lu,\"tx_inhibit\":true}",(unsigned long)++seq,(unsigned long)core_hz,runtime.rx.slot,(unsigned)runtime.rx.phase,(unsigned long)radio.hz,(unsigned long)radio.tunes,(unsigned long)radio.samples,(unsigned long)radio.errors,(unsigned)raw,(unsigned)matrix,adc_value,(unsigned long)loop_peak);
  if(n>0&&(size_t)n<sizeof s)diag_log_push(&boot.app.log,s,(size_t)n);
 }
 bsp_uart6_drain(&boot.uart,&boot.app.log,8);
 return 0;
}
