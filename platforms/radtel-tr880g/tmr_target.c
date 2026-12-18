/* TMR functional bench. Proven early startup, 150 MHz, primary RX only. */
#include "diagnostics/bsp_target.h"
#include "tmr_radio.h"
#include "tmr_ui.h"
#include "tmr_telemetry.h"
#include "tmr_tx.h"
#include "tmr_input.h"
#include "tmr_ais.h"
#include "diagnostics/bsp_nor_id.h"
#include "../../triple/integration.h"
#include "../../triple/loop.h"
#include "diagnostics/bsp_panel.h"
#include "diagnostics/bsp_gps.h"
#include "diagnostics/bsp_cmx868.h"

#include <stdio.h>
#include <string.h>
static bsp_identity identity;
static bsp_rf rf_bus;
static bsp_uart uart;
static diag_stream gps_stream;
static uint8_t ready;
static RtTmrTelemetry telemetry;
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
static RtTmrCal cal;
static RtTmrTx transmitter;
static TrTxIO tx;
static RtTmrPttInputs ptt_inputs;
static RtTmrAis ais;
static bsp_rf_ais_state ais_rf;
static bsp_cmx868 ais_modem;
static bool ais_mode,ais_adc,tmr_detail_before_ais;
static TrKey mode_key=KNONE;
static unsigned ais_first;
static uint32_t ais_rssi_at;
static uint32_t last_counter,cycle_total,us,us_rem,draw_at;
static uint32_t key_good_us,key_error_log_us;
static bool key_valid;
static TrKey logged_key=KNONE;
static unsigned adc_value=65535;
static uint32_t adc_sample_us,adc_begin_us;
static bool adc_pending,adc_sample_valid;
static uint8_t logged_ptt;
static bool logged_pa;
static bool timed,lit=true;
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

/* Startup markers only: preserve recovery evidence without a resident log ring.
 * Normal runtime UART is exclusively the V3 W83 stream, default OFF. */
static void stage(const char *name,int status){
 char s[128];int n=snprintf(s,sizeof s,"{\"event\":\"startup\",\"stage\":\"%s\",\"status\":%d}\n",name,status);
 if(n<=0||(size_t)n>=sizeof s)return;
 size_t sent=0;
 for(unsigned i=0;i<100000u&&sent<(size_t)n;i++){
  sent+=bsp_uart6_write(&uart,(const uint8_t *)s+sent,(size_t)n-sent);
  if(!(i&255u))(void)bsp_watchdog_reload(&bsp_target_mmio);
 }
}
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
 bsp_target_mmio.write(0,0x4001140cu,0);uart.ready=0;
 bsp_clock_profile cp;
 bsp_clock_result e=bsp_clock_select(&bsp_target_mmio,clock_settle,100000u,hz,&cp);
 if(e!=CLOCK_OK){
  /* Restore UART only if the original HICK8 and APB2 profile are
     still positively identified. Never assume a partially switched clock. */
  if(!hick_ok()&&bsp_clock_recover_hick(&bsp_target_mmio,clock_settle,100000u)!=CLOCK_OK)return -1;
  if(!hick_ok())return -1;
  if(bsp_uart6_init(&uart,&bsp_target_mmio,8000000u,115200u))return -1;
  core_hz=8000000u;cycles_per_ms=8000u;stage("clock_fallback",-(int)e);return 1;
 }
 if(cp.core!=hz||cp.apb2!=hz)return -1;
 core_hz=cp.core;cycles_per_ms=core_hz/1000u;
 if(bsp_uart6_init(&uart,&bsp_target_mmio,cp.apb2,115200u))return -1;
 stage("clock_ready",(int)(hz/1000000u));return 0;
}
static unsigned bus_hz(void){
 unsigned code=(bsp_target_mmio.read(0,0x40023808u)>>10)&7u;
 return core_hz>>(code<4?0:code-3);
}
static unsigned spi_div(void){return bus_hz()>24000000u?4u:2u;}

/* Read only the factory fields used by VHF/river/UHF. Two identical reads
 * per chunk; primary marker preferred, secondary only if primary invalid.
 * No synthetic default and no NOR writes. */
static bool read_cal_copy(uint32_t base){
 uint8_t check[32];
 for(unsigned i=0;i<RT_CAL_BYTES;i+=32u){
  unsigned n=RT_CAL_BYTES-i;if(n>32u)n=32u;
  if(bsp_nor_read_cal(&bsp_target_mmio,delay,base+i,cal.data+i,n)||
     bsp_nor_read_cal(&bsp_target_mmio,delay,base+i,check,n)||
     memcmp(cal.data+i,check,n)||bsp_watchdog_reload(&bsp_target_mmio))return false;
  if(!i&&cal.data[0]!=0x9a)return false;
 }
 return true;
}
static bool load_cal(void){
 uint8_t id[3];
 if(bsp_nor_id(&bsp_target_mmio,delay,id))return false;
 /* JEDEC-compatible serial NOR; 03 read only, within the first 8 KiB.
    Do not require a particular manufacturer or exact 4 MiB capacity.
    Factory marker and double-read validation remain mandatory. */
 if(!id[0]||id[0]==0xff||!id[1]||id[1]==0xff||id[2]<0x13||id[2]>0x19)return false;
 return read_cal_copy(0)||read_cal_copy(0x1000);
}
int bsp_target_boot(void){
 if(!hick_ok()||bsp_uart6_init(&uart,&bsp_target_mmio,8000000,115200))return -1;
 stage("TMR_B08",0);
 int e=bsp_target_prepare(&identity);stage("cpu",e);if(e)return -1;
 if(low()||bsp_watchdog_reload(&bsp_target_mmio))return -1;
 e=bsp_rf_prepare(&rf_bus,&bsp_target_mmio,delay);stage("rf_bus",e);
 if(!e){const bsp_io io={.ctx=&rf_bus,.rf_read=bsp_rf_read,.rf_write=bsp_rf_off_write};e=bsp_rf_verify_off(&io);}
 rf=!e;stage("rf_off_readback",e);if(!rf||rf_gates())return -1;
 e=fast_clock(150000000u);if(e<0)return -1;
 if(bsp_panel_set_clock(core_hz))return -1;
 /* Recheck RF off after the clock transition, before backlight/audio. */
 const bsp_io io={.ctx=&rf_bus,.rf_read=bsp_rf_read,.rf_write=bsp_rf_off_write};
 e=bsp_rf_verify_off(&io);stage("rf_clock_readback",e);if(e)return -1;
 e=bsp_panel_init();lcd=e==0;if(lcd&&bsp_panel_spi_div(spi_div()))lcd=0;stage("tft",lcd?0:-1);
 e=bsp_panel_keys_init();keys=e==0;stage("keyboard",e);
 e=bsp_panel_ptt_init();ptt_ok=e==0;stage("ptt",e);
 e=bsp_panel_adc_init();adc=e==0;stage("side_adc",e);
 if(!lcd||!keys)return -1; /* TX input failure is not a UI/RX boot failure */
 TRIPLE_InitOnce();
 /* Keep all original semantics; default marine 16, river 22,
    direct 145.620 MHz using shared core API, no local channel tables. */
 gTriple.selected=0;
 (void)tr_channel_select(&gTriple,16);
 gTriple.selected=1;gTriple.slot[1].mode=TR_RIVER;
 (void)tr_channel_select(&gTriple,22);
 gTriple.selected=2;
 (void)tr_direct_commit(&gTriple,145620000u);
 gTriple.selected=0;
 gTriple.language=1; /* Existing core language setting; native labels temporary. */
 gTriple.diag_mode=TR_DIAG_OFF;
 /* TX uses read-only factory calibration; settings still RAM-only. */
 tr_mic_configure(&gTriple,8,4);
 tr_runtime_init(&runtime);rt_tmr_radio_init(&radio,&rf_bus);rx=rt_tmr_radio_io(&radio);
 cal.valid=load_cal();stage("factory_cal",cal.valid?0:-1);
 /* Accurate SysTick timing for RF cold reset; no early software-loop delays. */
 bsp_target_mmio.write(0,0xe000e014u,0xffffffu);bsp_target_mmio.write(0,0xe000e018u,0);bsp_target_mmio.write(0,0xe000e010u,5);
 last_counter=counter();timed=true;
 uint16_t r3b=0xffffu,r3c=0xffffu;
 if(!bsp_rf_rx_read(&rf_bus,0x3b,&r3b))stage("rf_ref_before_3b",r3b);
 if(!bsp_rf_rx_read(&rf_bus,0x3c,&r3c))stage("rf_ref_before_3c",r3c);
 e=bsp_rf_cold_init(&rf_bus);stage("rf_cold_init",e);
 if(e)radio.fault=true; /* UI stays usable; both RX/TX fail closed. */
 if(!bsp_rf_rx_read(&rf_bus,0x3b,&r3b))stage("rf_ref_after_3b",r3b);
 if(!bsp_rf_rx_read(&rf_bus,0x3c,&r3c))stage("rf_ref_after_3c",r3c);
 rt_tmr_tx_init(&transmitter,&radio,&gTriple,&cal);tx=rt_tmr_tx_io(&transmitter);
 e=bsp_gps_init(&gps,&bsp_target_mmio,&gps_stream,0,bus_hz(),0);gps_ok=e==0;stage("gps_rx",e);
 bsp_target_mmio.write(0,0xe000e014u,0xffffffu);bsp_target_mmio.write(0,0xe000e018u,0);bsp_target_mmio.write(0,0xe000e010u,5);
 last_counter=counter();timed=true;tr_loop_init(&loop,0);
 tr_runtime_view(&runtime,&gTriple,0,0,&view);
 if(rt_tmr_ui_update(&ui,&view,radio.fault,!radio.fault&&cal.valid&&(ptt_ok||adc)))return -1;
 stage("TMR_READY_RX_TX",!radio.fault&&cal.valid?0:-1);last_counter=counter();ready=1;return 0;
}
/* PTT is sampled again after bounded synchronous RF calls, before any
 * transition that can enable PA. Old ADC conversions are not fresh samples. */
static uint8_t sample_ptt(bool force_fresh){
 uint32_t now=update_time();
 if(adc){
  unsigned v=0;int e;
  bool stale=!adc_sample_valid||now-adc_sample_us>5000u||
                 (adc_pending&&now-adc_begin_us>5000u);
  if(stale||force_fresh){
   e=bsp_panel_adc_fresh(update_time,&v);adc_pending=false;
  }else{
   if(!adc_pending)adc_begin_us=now;
   e=bsp_panel_adc_step(cycle_total,&v);adc_pending=e==0;
  }
  if(e>0){
   adc_value=v;adc_sample_valid=true;adc_sample_us=update_time();
   /* Start next conversion now, not a foreground visit later. */
   adc_begin_us=adc_sample_us;
   e=bsp_panel_adc_step(cycle_total,&v);adc_pending=e==0;
  }
  if(e<0){adc=0;adc_value=65535;adc_sample_valid=false;adc_pending=false;}
 }
 now=update_time();
 bool side_ok=adc&&adc_sample_valid&&now-adc_sample_us<=5000u;
 return rt_tmr_ptt_inputs(&ptt_inputs,ptt_ok&&bsp_panel_ptt(),ptt_ok,
                          side_ok?rt_tmr_ptt(0,adc_value):0xff,side_ok,now);
}
static void ptt_trace(uint32_t now,uint8_t raw){
 if(runtime.rx.windows_diag){
  for(unsigned i=0;i<3;i++)if((raw^logged_ptt)&(1u<<i))
   tr_wd_event(&runtime.rx.wd,now,(uint8_t)i,(raw&(1u<<i))?40:41);
  if(transmitter.active!=logged_pa){
   tr_wd_event(&runtime.rx.wd,now,(uint8_t)transmitter.owner,transmitter.active?42:43);
   if(transmitter.active){
    tr_wd_event(&runtime.rx.wd,now,(uint8_t)transmitter.owner,(uint8_t)(50u+gTriple.power));
    tr_wd_event(&runtime.rx.wd,now,(uint8_t)transmitter.owner,(uint8_t)(64u+(transmitter.plan.pa>>10)));
   }
  }
 }
 logged_ptt=raw;logged_pa=transmitter.active;
}
static bool ais_tune(void *ctx,uint32_t hz){
 (void)ctx;
 /* Existing primary receiver only. No TX path or chip B. */
 if(hz!=161975000u&&hz!=162025000u)return false;
 /* Force a real voice-profile retune even when changing to the same frequency. */
 rt_tmr_radio_off(&radio);
 if(radio.fault||!rx.tune(rx.ctx,hz,TR_FMW)||bsp_rf_ais_config(&rf_bus,&ais_rf,(unsigned)ais.profile))return false;
 radio.muted=false;return true;
}
static bool ais_capture(void *ctx){(void)ctx;return ais_adc&&!bsp_panel_ais_start();}
static void ais_pause(void *ctx){(void)ctx;bsp_cmx868_rearm(&ais_modem);rt_tmr_ais_modem_reset(&ais);if(ais_adc)bsp_panel_ais_pause();}
static const RtTmrAisIO ais_io={.tune=ais_tune,.capture=ais_capture,.pause=ais_pause};
static void enter_ais(void){
 tx.stop(tx.ctx);transmitter.inhibited=true;rt_tmr_radio_off(&radio);
 tmr_detail_before_ais=runtime.keys.diagnostic;
 tr_runtime_init(&runtime);gTriple.tx_owner=-1;
 memset(&ptt_inputs,0,sizeof ptt_inputs);adc_pending=adc_sample_valid=false;
 bsp_cmx868_stop(&ais_modem);rt_tmr_ais_enter(&ais);ais_mode=true;ais_first=0;ais_rssi_at=0;
 if(radio.fault||transmitter.fault||bsp_rf_ais_begin(&rf_bus,&ais_rf)){ais.fault=true;ais.fault_code=1;return;}
 if(!adc||bsp_panel_ais_acquire(core_hz,bus_hz()*2u)){ais.fault=true;ais.fault_code=2;return;}
 ais_adc=true;adc=0;
}
static bool leave_ais(void){
 bsp_cmx868_stop(&ais_modem);rt_tmr_ais_leave(&ais,&ais_io);rt_tmr_radio_off(&radio);
 if(bsp_rf_ais_end(&rf_bus,&ais_rf)||radio.fault)return false;
 if(ais_adc){int e=bsp_panel_ais_release();ais_adc=false;adc=e==0;if(e)return false;}
 adc_pending=adc_sample_valid=false;adc_value=65535;
 memset(&ptt_inputs,0,sizeof ptt_inputs);tr_runtime_init(&runtime);gTriple.tx_owner=-1;
 runtime.keys.diagnostic=tmr_detail_before_ais;
 ais_mode=false;transmitter.inhibited=false;return true;
}
/* Poll between small ADC chunks in raw FSK mode. Tone hints are polled only
   at full DMA-half boundaries because their producer cursor uses that unit.
   E6 is untimestamped; use measured transaction start/end midpoint, not a
   synthetic 9600-baud clock. Missing intervals invalidate the modem frame. */
static void ais_modem_poll(void){
 if(ais_modem.owned){
  uint32_t t=update_time();int event=bsp_cmx868_service(&ais_modem,t);
  if(event<0)rt_tmr_ais_modem_reset(&ais);
  else if(event>0&&ais.capture&&ais.profile!=RT_AIS_VOICE){
   if(event==1){uint32_t position;
    if(!bsp_panel_ais_position(ais.demod.samples,&position))rt_tmr_ais_modem_hint(&ais,ais.epoch,position);
   }else if(event==2){
    uint32_t end=update_time();rt_tmr_ais_modem_sample(&ais,ais.epoch,t+(end-t)/2u,(ais_modem.status&1u)!=0,loop.ms);
   }
  }
  if(!ais.capture||ais.profile==RT_AIS_VOICE){bsp_cmx868_rearm(&ais_modem);rt_tmr_ais_modem_reset(&ais);}
 }
 ais.modem_state=(uint8_t)ais_modem.state;ais.modem_poll_gap=ais_modem.max_poll_gap;
}
static int ais_service(uint32_t start,TrKey click){
 if(click==K1){if(!leave_ais())return -1;return 0;}
 if(click==K2)rt_tmr_ais_mode(&ais,RT_AIS_CH1);
 if(click==K3)rt_tmr_ais_mode(&ais,RT_AIS_CH2);
 if(click==K4)rt_tmr_ais_mode(&ais,RT_AIS_ALTERNATE);
 if(click==K5)rt_tmr_ais_profile(&ais,&ais_io,(RtAisProfile)((ais.profile+1u)%3u));
 /* K6 selects OFF -> tone cue -> Bell202 raw -> V23 raw -> OFF.
    Starting the modem remains an explicit opt-in, only in AIS RX bench. */
 if(click==K6&&!ais.fault){
  uint8_t mode=(uint8_t)((ais.modem_mode+1u)%4u);
  bsp_cmx868_stop(&ais_modem);rt_tmr_ais_modem_reset(&ais);
  ais.modem_mode=mode;rt_tmr_ais_compare_clear(&ais);ais_modem.max_poll_gap=0;
  if(mode)(void)bsp_cmx868_start_mode(&ais_modem,&bsp_target_mmio,delay,update_time(),true,(bsp_cmx_mode)(mode-1u));
 }
 if(click==K7){rt_tmr_ais_compare_clear(&ais);ais_modem.max_poll_gap=0;rt_tmr_ais_modem_reset(&ais);}
 if(click==K8)ais.compare=!ais.compare;
 if(click==K9&&!ais.fault){rt_tmr_ais_baseline(&ais,&ais_io,!ais.baseline_enabled);ais_modem.max_poll_gap=0;}
 ais_modem_poll();
 if(click==KUP&&ais_first)ais_first--;
 if(click==KDOWN){unsigned count=0;for(unsigned i=0;i<RT_NAV_CAP;i++)if(ais.store.records[i].mmsi)count++;if(ais_first+RT_AIS_VISIBLE_TARGETS<count)ais_first++;}
 if(ais.capture){
  uint16_t block[BSP_AIS_BLOCK];int n=bsp_panel_ais_read(block);
  if(n>0){
   uint32_t gaps=ais.gaps;
   if(ais_modem.state==CMX_WATCH&&ais_modem.mode!=CMX_TONES){
    /* Preserve whole DMA-half validation before any partial decoding. */
    bool valid=true;for(unsigned i=0;i<BSP_AIS_BLOCK;i++)if(block[i]>4095u)valid=false;
    if(!valid)rt_tmr_ais_gap(&ais);
    else for(unsigned i=0;i<BSP_AIS_BLOCK;i+=8u){
     rt_tmr_ais_block(&ais,block+i,8u,loop.ms);ais_modem_poll();
    }
   }else rt_tmr_ais_block(&ais,block,BSP_AIS_BLOCK,loop.ms);
   if(ais.gaps!=gaps){ais_pause(0);if(!ais_capture(0)){ais.fault=true;ais.fault_code=6;ais.capture=false;}}
  }
  else if(n==-2){
   /* Restart the DMA epoch, not just DSP: cursor origin must agree with
      decoder after lost halves. Keep cumulative accepted target records. */
   ais_pause(0);rt_tmr_ais_gap(&ais);
   if(!ais_capture(0)){ais.fault=true;ais.fault_code=6;ais.capture=false;}
  }
  else if(n<0){ais.fault=true;ais.fault_code=6;ais_pause(0);ais.capture=false;}
 }
 rt_tmr_ais_step(&ais,&ais_io,loop.ms);
 /* Display/RSSI window: off interval 200ms stays below LCD DMA's 250ms
    deadline, leaving time to drain its in-flight stripe on next window. */
 bool housekeeping=ais_modem.state!=CMX_WATCH||ais_modem.mode==CMX_TONES||loop.ms%300u<100u;
 if(housekeeping&&ais.capture&&(!ais.rssi_valid||loop.ms-ais_rssi_at>=100u)){
  uint16_t raw;
  ais_rssi_at=loop.ms;
  if(!bsp_rf_rx_read(&rf_bus,0x67,&raw)&&raw!=0xffffu){ais.rssi=raw&511u;ais.rssi_valid=true;}
  else {ais.rssi_valid=false;ais.fault=true;ais.fault_code=7;ais_pause(0);ais.capture=false;}
 }
 if(ais.fault){bsp_cmx868_stop(&ais_modem);if(radio.tuned)rt_tmr_radio_off(&radio);}
 if(gps_ok&&bsp_gps_poll(&gps,loop.ms))gps_ok=0;
 loop.raw=0;
 bool light=tr_loop_light(&loop,&gTriple,&runtime,EV_NONE,false)!=0;
 if(light!=lit){bsp_panel_light(light);lit=light;}
 if(housekeeping&&lcd&&loop.ms-draw_at>=150u){draw_at=loop.ms;if(rt_tmr_ui_ais(&ui,&ais,ais_first))lcd=0;}
 if(housekeeping&&lcd&&bsp_panel_service(loop.ms))lcd=0;
 if(ais_modem.mode!=CMX_TONES)ais_modem_poll();
 (void)start;return 0;
}
int bsp_target_service(void){
 if(!ready||rf_gates()||bsp_watchdog_reload(&bsp_target_mmio)){if(ready){tx.stop(tx.ctx);bsp_cmx868_stop(&ais_modem);}return -1;}
 uint32_t start=update_time();tr_loop_clock(&loop,start);
 /* Cooperative panel input; raw PTT sampled independently every iteration. */
 uint16_t m=0;int e=bsp_panel_key_step(cycle_total,&m);
 if(e>0){
  /* The scanner already confirms a nonzero key electrically. A second
     generic 20ms debounce here discards short presses on a slow sweep. */
  loop.key=loop.candidate=rt_tmr_key(m);loop.key_since=loop.ms;
  key_good_us=start;key_valid=true;
 }else if(e<0){
  /* Rejected scan is not release. Abort a prolonged invalid hold without
     synthesizing a short-click action in tr_controls_tick. */
  if(key_valid&&start-key_good_us>=100000u){
   tr_controls_cancel(&runtime.keys,&gTriple);
   runtime.keys.held=KNONE;runtime.keys.fired=true;
   loop.key=loop.candidate=KNONE;key_valid=false;
  }
  if(runtime.rx.windows_diag&&start-key_error_log_us>=100000u){
   tr_wd_event(&runtime.rx.wd,start,255,46);key_error_log_us=start;
  }
 }
 if(loop.key!=logged_key){
  if(runtime.rx.windows_diag){
   if(logged_key!=KNONE)tr_wd_event(&runtime.rx.wd,start,(uint8_t)logged_key,45);
   if(loop.key!=KNONE)tr_wd_event(&runtime.rx.wd,start,(uint8_t)loop.key,44);
  }
  logged_key=loop.key;
 }
 /* Mode key edge; ignore K1 in TMR menu/editor or during TX.
    In AIS no call to tr_runtime_tick_tx or side-ADC/PTT sampling. */
 TrKey click=loop.key!=mode_key?loop.key:KNONE;mode_key=loop.key;
 if(ais_mode)return ais_service(start,click);
 uint8_t raw=sample_ptt(false);
 if(click==K1&&!raw&&!bsp_panel_ptt()&&!transmitter.dirty&&runtime.tx.phase==TX_RX&&
    !runtime.keys.menu&&!runtime.keys.station_control&&!runtime.keys.edit&&!runtime.keys.locked&&!runtime.keys.channel_open&&!runtime.keys.channel_list&&!runtime.keys.channel_delete){
  enter_ais();return ais_service(start,KNONE);
 }
 start=update_time();tr_loop_clock(&loop,start);
 ptt_trace(start,raw);
 bool tx_available=cal.valid&&(ptt_ok||adc)&&!transmitter.fault&&!radio.fault;
 loop.raw=raw;
 TrRxPhase phase=runtime.rx.phase;
 uint32_t tunes=radio.tunes;
 TrEvent event=tr_runtime_tick_tx(&runtime,&gTriple,&rx,&tx,start,loop.ms,loop.key,raw,false); /* TX admission belongs to the independent PTT gate */
 uint32_t after=update_time();
 /* Shared scheduler's tune API is synchronous. Its settle origin must be
    after actual hardware writes, not before them. */
 if(runtime.rx.phase==TR_SETTLE&&(phase!=TR_SETTLE||radio.tunes!=tunes))runtime.rx.since=after;
 if(raw&&radio.tuned)rt_tmr_radio_off(&radio);
 /* No stale PTT from before TX configuration or RX retune. */
 if(transmitter.dirty){
  uint8_t current=sample_ptt(transmitter.pending&&transmitter.link_ready&&transmitter.owner!=0);
  after=update_time();tr_loop_clock(&loop,after);
  if(!(current&(1u<<transmitter.owner))){
   /* Deliver this release to BOTH state machines now. Otherwise a quick
      re-press before the next visit sees TX_ACTIVE with hardware off. */
   (void)tr_runtime_tick_tx(&runtime,&gTriple,&rx,&tx,after,loop.ms,KNONE,current,false);
  }
  raw=current;
 }
 rt_tmr_tx_service(&transmitter,after,raw);
 ptt_trace(update_time(),raw);
 if(transmitter.fault)return -1;
 if(lcd&&rt_tmr_ui_tx_status(&ui,transmitter.active))lcd=0;
 if(event==EV_SAVE){runtime.notice=2;runtime.notice_since=loop.ms;}
 if(gps_ok){e=bsp_gps_poll(&gps,loop.ms);if(e)gps_ok=0;}
 bool light=tr_loop_light(&loop,&gTriple,&runtime,event,transmitter.active)!=0;
 if(light!=lit){bsp_panel_light(light);lit=light;}
 if(lcd&&loop.ms-draw_at>=100u){
  draw_at=loop.ms;tr_runtime_view(&runtime,&gTriple,loop.ms,0,&view);
  /* Native TFT marks the common conversion as provisional (~dBm). */
  if(rt_tmr_ui_update(&ui,&view,radio.fault,tx_available))lcd=0;
 }
 if(lcd&&bsp_panel_service(loop.ms))lcd=0;
 rt_tmr_telemetry(&telemetry,&uart,&runtime.rx.wd,gTriple.diag_mode==TR_DIAG_WINDOWS,
                  tr_uart_baud(gTriple.baud_index),core_hz);
 return 0;
}

