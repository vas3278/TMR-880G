/* TMR functional bench. Proven early startup, 150 MHz, primary RX only. */
#include "../../triple/feature.h"
#include "diagnostics/bsp_target.h"
#include "tmr_radio.h"
#include "tmr_ui.h"
#include "tmr_battery.h"
#include "tmr_store.h"
#include "diagnostics/bsp_nv.h"
#if TR_FEATURE_TELEMETRY
#include "tmr_telemetry.h"
#endif
#include "tmr_tx.h"
#include "tmr_input.h"
#include "tmr_ais.h"
#ifdef RT_AIS_LIVE
#include "ais_smart_exec.h"
#ifdef RT_AIS_UNIFIED
#include "rx_unified.h"
#include "air_record.h"
#if TR_FEATURE_TELEMETRY
#include "ais_window_log.h"
static RtWindowLog ais_window;
#endif
_Static_assert(BSP_RF_AIR_REGS==RT_AIR_REGS,"record RF metadata must match");
_Static_assert(RT_RX_TMR_FRAME_US(TR_RX_DEFAULT_SETTLE_MS,TR_RX_DEFAULT_WINDOW_MS)<RT_RX_AIS_SLOT_US,
               "Default TMR acquisition must fit within an AIS slot");
#endif
#endif
#include "diagnostics/bsp_nor_id.h"
#include "../../triple/integration.h"
#include "../../triple/loop.h"
#include "../../triple/menu.h"
#include "diagnostics/bsp_panel.h"
#include "diagnostics/bsp_gps.h"
#include "diagnostics/bsp_time.h"
#include "time_sync.h"
#ifdef RT_AIS_UNIFIED
_Static_assert(BSP_AIS_BLOCK==RT_AIR_BLOCK,"record DMA block must match");
#endif

#include <stdio.h>
#include <string.h>
static bsp_identity identity;
static bsp_rf rf_bus;
static bsp_uart uart;
static diag_stream gps_stream;
static uint8_t ready;
#if TR_FEATURE_TELEMETRY
static RtTmrTelemetry telemetry;
#endif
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
static bool ais_mode,ais_adc,tmr_detail_before_ais;
#ifdef RT_AIS_UNIFIED
/* Mode 1 background lease is separate from mode 2 exclusive AIS and mode 3 voice-only. */
static RtRxUnified unified;
static RtStatus status;
static bool (*status_original_tune)(void *,uint32_t,TrMod);
static bool unified_fault,status_deferred_save;
static RtAisLease unified_lease;
static uint32_t unified_capture_at,unified_frames_at,unified_voice_at;
static bool unified_voice_timing,unified_ready_marked,unified_scan_phase_valid,unified_deadline_cancel;
static uint64_t scan_capture_start,mode2_scan_start,mode2_scan_next,mode2_watch_start;
static uint32_t mode2_scan_head,scan_proof_head;
static bool mode2_scan_valid,mode2_scan_first;
static uint32_t unified_scan_epoch,unified_scan_error,unified_scan_gaps,unified_scan_lost,unified_scan_overflow,unified_scan_drops;
static uint32_t ais_rf_ready_at,ais_settle_at;
static bool ais_settle_pending;
static bool settle_free_pending[2];
static uint32_t monitor_work_max_us;
static RtAirRecord air;
static uint16_t air_error;
static bsp_rf_air_state air_rf;
static uint16_t air_regs[RT_AIR_REGS],air_div;
static uint32_t air_ready_at,air_drain_at;
static uint8_t air_return_mode;
static bool air_active,air_return_view,air_return_diag;

#endif
#ifdef RT_AIS_LIVE
static bool ais_settings_open,ais_save_pause,ais_quick_dirty;
#ifdef RT_AIS_MONO
#define AIS_PLAN_PTR NULL
#define AIS_PLAN_RESET() ((void)0)
#else
static RtAisPlanExec ais_plan;
#define AIS_PLAN_PTR (&ais_plan)
#define AIS_PLAN_RESET() (ais_plan=(RtAisPlanExec){0})
#endif
#ifndef RT_AIS_UNIFIED
static uint32_t ais_quick_at;
#endif
#endif
static TrKey mode_key=KNONE;
static unsigned ais_first;
#ifdef RT_AIS_UNIFIED
/* UI selection and map zoom are session state, not persistent RF settings. */
static uint32_t ais_selected_mmsi;
static uint8_t ais_default_range;
static RtAlarmKey alarm_key;
static bool gps_defer_fix;static RtFix gps_pending_fix;
static uint32_t update_time(void);
static bool status_open(void){return runtime.keys.menu==TR_MENU_STATUS&&runtime.keys.submenu!=0;}
static bool status_passive(TrKey k){return status_open()&&(k==KUP||k==KDOWN||k==KM);}
static void status_mark(uint32_t now,unsigned next){
 if(!status.started||status.state!=next||now-status.at>=1000000u)rt_status_mark(&status,now,next);
}
static bool status_tune(void*ctx,uint32_t hz,TrMod mod){
 uint32_t t=update_time();status_mark(t,RT_STATUS_SWITCH);
 uint32_t old=radio.tunes;
 bool ok=status_original_tune(ctx,hz,mod);uint32_t d=update_time()-t;
 if(ok&&radio.tunes!=old){
  if(d>ui.switch_max_us)ui.switch_max_us=d;
  if(radio.last_tune_cold)rt_rx_unified_switch_sample(&unified,RT_RX_SW_COLD,d);
  else if(!unified.ais&&!ais_mode)rt_rx_unified_switch_sample(&unified,RT_RX_SW_WARM,d);
 }
 return ok;
}
static void set_rx_mode(RtRxMode mode){
 if(rt_rx_unified_set_mode(&unified,mode,update_time())){
  tr_controls_rx_mode(&runtime.keys,mode);
  if(mode!=RT_RX_MODE_SHARED)rt_survival_leave(&ais.survival);
 }
}
static void ui_ais_settings(void){
 unsigned scale=ais.scale;
 rt_tmr_ais_settings(&ais,&gTriple.ais);
 if(rt_rx_scan_bands(&unified)!=(ais.settings.rx_mode<2u?1u<<ais.settings.rx_mode:3u)){
  rt_rx_unified_scan_select(&unified,ais.settings.rx_mode,update_time());
  mode2_scan_valid=unified_scan_phase_valid=false;scan_proof_head=0;
 }
 if(ais.config.settle_ms!=gTriple.settle_ms)unified.ready_us=0;
 ais.config.settle_ms=gTriple.settle_ms;
 if(ais_default_range==gTriple.ais.range)ais.scale=(uint8_t)scale;
 else ais_default_range=gTriple.ais.range;
}
static unsigned ais_refresh_selection(void){
 /* The renderer's numeric index may be stale after a newly decoded frame. */
 rt_ais_analyze(&ais.store,loop.ms,(RtAisPolicy){30,2,500},&ais.analysis);
 ais.list_count=ais.analysis.count;
 return rt_ais_find_selection(&ais.analysis,ais_selected_mmsi,ais_first);
}
static void ais_select(unsigned i){
 if(i>=ais.analysis.count)return;
 ais_first=i;ais_selected_mmsi=ais.analysis.rows[ais.analysis.order[i]].mmsi;
 ais.detail_mmsi=ais_selected_mmsi;
}
/* Passive browse is safe to defer until the current bounded DMA lease
 * ends. All RF-changing keys and PTT retain the existing immediate path. */
static bool passive_browse(TrKey k){
 return status_passive(k)||(unified.mode==RT_RX_MODE_SHARED&&runtime.keys.ais_view&&!runtime.keys.menu&&
  !runtime.keys.locked&&!runtime.keys.edit&&!runtime.keys.station_control&&
  (k==KUP||k==KDOWN));
}
static void rescue_leave(void){
 if(ais.page!=3)return;
 ais.page=ais.rescue_return_page;ais.stats_page=ais.rescue_return_stats;
 runtime.keys.ais_view=ais.rescue_return_view||runtime.keys.ais_only;
 ais.rescue_mmsi=0;
}
static void rescue_enter(uint32_t mmsi){
 if(ais.page!=3){
  ais.rescue_return_page=ais.page;ais.rescue_return_stats=ais.stats_page;
  ais.rescue_return_view=runtime.keys.ais_view;
 }
 ais.page=3;ais.stats_page=false;ais.rescue_mmsi=mmsi;
 runtime.keys.ais_view=true;
 if(!mmsi)(void)rt_tmr_mob_mark(&ais,loop.ms);
}
static void rescue_toggle(void){
 if(ais.page==3)rescue_leave();else rescue_enter(0);
}
static void ais_page_event(TrEvent ev){
 if(ev==EV_AIS_MOB){rescue_toggle();return;}
 if(ais.page==3){
  if(ev==EV_AIS_MOB_CLEAR&&!ais.rescue_mmsi)ais.mob.valid=false;
  if(ev==EV_AIS_BACK||ev==EV_AIS_VIEW)rescue_leave();
  return;
 }
 if(ev==EV_SURVIVAL){
  if(ais.survival.mode==RT_SURV_WATCH)rt_survival_leave(&ais.survival);
  else if(unified.mode==RT_RX_MODE_SHARED)rt_survival_enter(&ais.survival,loop.ms);
  return;
 }
 if(ev==EV_AIS_VIEW)return;
 if(ev==EV_AIS_BACK){
  if(ais.stats_page)ais.stats_page=false;
  else if(ais.page==2)ais.page=1;
  else if(ais.page==1)ais.page=0;
  else if(!runtime.keys.ais_only)runtime.keys.ais_view=false;
  return;
 }
 if(ev==EV_AIS_STATS){ais.stats_page=!ais.stats_page;return;}
 if(ais.stats_page)return;
 if(ev==EV_AIS_PAGE){ais.page=ais.page==2?1:ais.page^1;return;}
 if(ev==EV_AIS_INFO){
  if(!ais.page)ais.page=1;
  else if(ais.page==1){
   unsigned i=ais_refresh_selection();
   if(i<ais.list_count)ais_select(i);
   if(ais_selected_mmsi){
    if(i<ais.list_count&&ais.store.records[ais.analysis.rows[ais.analysis.order[i]].slot].emergency)rescue_enter(ais_selected_mmsi);
    else {ais.detail_mmsi=ais_selected_mmsi;ais.page=2;}
   }
  }
  return;
 }
 if(ais.page<=2){
  if(ev==EV_AIS_ZOOM_IN&&ais.scale)ais.scale--;
  if(ev==EV_AIS_ZOOM_OUT&&ais.scale<RT_AIS_RANGE_AUTO)ais.scale++;
  if(ev==EV_AIS_ORIENTATION&&!ais.page)ais.north_up=!ais.north_up;
  if(ev==EV_AIS_UP||ev==EV_AIS_DOWN){
   unsigned i=ais_refresh_selection();
   if(i>=ais.list_count){if(ais.list_count)ais_select(rt_tmr_ais_list_selection(ais.list_count,ais_first));}
   else if(ev==EV_AIS_UP&&i)ais_select(i-1u);
   else if(ev==EV_AIS_DOWN&&i+1u<ais.list_count)ais_select(i+1u);
   else ais_select(i);
  }
 }
}
#endif
#ifdef RT_AIS_LIVE
static uint32_t ais_noise_at,ais_pump_at;
static bool ais_led_hw,ais_front_ready,ais_ui_priority;
static TrKey ais_deferred_key=KNONE;
static uint8_t ais_dma_retries;
static void gps_sentence(void *,const char *,size_t,uint32_t,int);
#else
static uint32_t ais_rssi_at,ais_noise_at;
static struct {char line[256];uint16_t size,off,crc,row;bool active;} cal_csv;
#endif
static uint32_t last_counter,cycle_total,us,us_rem,draw_at;
static RtTimeSync timesync;
static bool time_hw;
static uint32_t timing_clock(void){return bsp_time_read(&bsp_target_mmio);}
static uint32_t timer_stall_cycles;
static uint32_t decode_start;
static uint8_t ais_recovery_count;
static uint32_t ais_recovery_at;
static bool decode_timed_out;
volatile uint32_t rt_crash_mark __attribute__((section(".noinit")));
volatile uint32_t rt_crash_inverse __attribute__((section(".noinit")));
volatile uint32_t rt_crash_fault __attribute__((section(".noinit")));
extern uint32_t _stack_limit[];
static void progress(uint32_t code){rt_crash_mark=code;rt_crash_inverse=~code;}
static bool stack_ok(void){volatile uint32_t *p=_stack_limit;return p[0]==0x7ab9c341u&&p[1]==0x95463cbEu;}
static uint32_t key_good_us;
#if TR_FEATURE_TELEMETRY
static uint32_t key_error_log_us;
#endif
static bool key_valid;
static TrKey logged_key=KNONE;
static unsigned adc_value=65535;
static uint32_t adc_sample_us,adc_begin_us;
static bool adc_pending,adc_sample_valid;
static RtBattery battery;
static bool battery_hw,battery_polled;
static uint32_t battery_poll_us;
static RtNv nv;
static bool nv_ok,nv_force,nv_notify;
static uint32_t nv_seen,nv_changed_ms,nv_check_ms;
#if TR_FEATURE_TELEMETRY
static uint8_t logged_ptt;
static bool logged_pa;
#endif
static bool timed,lit=true;
#ifdef RT_AIS_UNIFIED
static unsigned status_rf_state(void){
 if(transmitter.active)return RT_STATUS_TX;
 if(air_active||radio.fault||transmitter.fault)return RT_STATUS_IDLE;
 if(unified.ais||ais_mode){
  if(ais.fault||ais_settings_open||ais_save_pause)return RT_STATUS_IDLE;
  if(ais.capture&&!ais.incomplete)return ais.schedule.channel?RT_STATUS_B:RT_STATUS_A;
  return RT_STATUS_SWITCH;
 }
 if(transmitter.dirty||runtime.rx.phase==TR_SETTLE)return RT_STATUS_SWITCH;
 if(runtime.rx.slot>=0&&runtime.rx.phase!=TR_IDLE&&radio.tuned)return RT_STATUS_RX;
 return RT_STATUS_IDLE;
}
#endif
/* Display-only observations. GPS checksum-valid sentences are evidence of
 * data, not a navigation fix. PA5 is owned only during an AIS grant. */
static void ui_observation(void){
 ui.gps_state=gps_ok?0u:2u;
 if(gps_ok)for(unsigned i=0;i<DIAG_NMEA_TYPES;i++)
  if(gps_stream.gps.rate[i].count&&loop.ms-gps_stream.gps.rate[i].last_ms<=5000u){ui.gps_state=1;break;}
 #ifdef RT_AIS_LIVE
 ui.ais_store=&ais;ui.now=loop.ms;ui.radio_view=&view;
 #ifdef RT_AIS_UNIFIED
 ui.status=&status;ui.time_qualified=rt_time_qualified(&timesync);ui.gps_uart_errors=gps.errors;ui.gps_stage_overruns=gps.stage_overruns;
 ui.timing_valid=time_hw;ui.stack_guard_ok=stack_ok();ui.gps_fifo_peak=gps.stage_peak;ui.gps_cap_max_us=gps.capture_max_us;ui.gps_parse_max_us=gps.parse_max_us;
 ui.rx_shared=&unified;ui.tmr_rx_off=ais_mode;ui.ais_rx_off=unified.mode==RT_RX_MODE_TMR;
 ui.ais_diag=TR_FEATURE_TELEMETRY&&gTriple.ais_log;
 ui.ais_paused=air_active||ais_settings_open||ais_save_pause||(runtime.keys.menu&&!status_open())||runtime.keys.station_control||runtime.keys.edit||
    runtime.monitor>=0||runtime.rx.phase==TR_ACTIVE||runtime.rx.phase==TR_ZERO||runtime.rx.tone_wait||
    runtime.tx.phase!=TX_RX||transmitter.dirty;
 ui.ais_fault=ais.fault||(!ais_mode&&unified_fault);
 ui.ais_selection_mmsi=ais_selected_mmsi;ui.ais_selection_index=ais_first;
 view.air_error=air_error;view.air_sent=air.sent;view.air_status=air.state;
 unsigned air_step=((9600u*gTriple.air.rate)+500u)/1000u;
 view.air_capacity=(uint16_t)rt_air_capacity(sizeof ais.record_mem,air_step);
 if(air_active){ui.tmr_rx_off=ui.ais_rx_off=true;view.rx=view.tx=-1;}

 #endif
 if(ui.gps_state==1u&&rt_fix_valid(&ais.store.own)&&loop.ms-ais.store.own.ms<=RT_FIX_AGE_MS)ui.gps_state=3;
 #endif
#ifndef RT_AIS_LIVE
 ui.ais_saved=0;for(unsigned i=0;i<RT_NAV_CAP;i++)if(ais.store.records[i].mmsi)ui.ais_saved++;
#endif
 ui.battery_valid=adc&&battery_hw&&rt_battery_available(&battery,us,transmitter.dirty);
 ui.battery_dv=ui.battery_valid?battery.dv:0;
 view.battery=ui.battery_valid?battery.level:0;
}
static int low(void){return bsp_mmio_low(&bsp_target_mmio,2,0x8030)||bsp_mmio_low(&bsp_target_mmio,1,0x800)||bsp_mmio_low(&bsp_target_mmio,5,0x100)||bsp_mmio_low(&bsp_target_mmio,0,0x10);}
static int rf_gates(void){return bsp_mmio_check_low(&bsp_target_mmio,2,0x8030)||bsp_mmio_check_low(&bsp_target_mmio,1,0x800);}
static uint32_t counter(void){return bsp_target_mmio.read(0,0xe000e018u)&0xffffffu;}
#ifdef RT_AIS_UNIFIED
/* UART RX has a byte deadline (~1 ms at 9600 baud); neither RF register
 * batches nor a VCO wait may starve it. This hook never touches RF/ADC,
 * display or the AIS decoder scratch. */
static void gps_service(void);
static void gps_capture(void);
#endif
static void delay(void *ctx,unsigned duration){
 (void)ctx;
 if(timed){
  uint32_t t=counter(),cycles=duration*(core_hz/1000000u);
#ifdef RT_AIS_UNIFIED
  if(ready&&gps_ok&&duration>=500u&&!air_active&&!transmitter.dirty){
   uint32_t serviced=0,interval=250u*(core_hz/1000000u);
   for(;;){
    uint32_t elapsed=(t-counter())&0xffffffu;
    if(elapsed>=cycles)break;
    if(elapsed-serviced>=interval){
     serviced=elapsed;
     if(cycles-elapsed>=2u*interval)gps_service();else gps_capture();
    }
   }
   return;
  }
#endif
  while(((t-counter())&0xffffffu)<cycles){}
 }
 else for(unsigned n=0;n<duration;n++)for(unsigned i=0;i<core_hz/1000000u;i++)__asm volatile("nop");
}
static uint32_t update_time(void){
 if(time_hw){
  uint32_t cur=bsp_time_read(&bsp_target_mmio),delta=cur-timesync.counter;
  uint32_t sys=counter(),cycles=(last_counter-sys)&0xffffffu;last_counter=sys;
  timer_stall_cycles=delta?0:timer_stall_cycles+cycles;
  if(delta<=20000000u&&timer_stall_cycles<core_hz/100u){
   cycle_total+=delta*(core_hz/1000000u);us=rt_time_update(&timesync,cur);return us;
  }
  /* A stopped or reset peripheral cannot jump process time. Fall back to
     SysTick and invalidate adaptive phase until the next boot. */
  time_hw=false;gps.timing_clock=NULL;rt_time_rebase(&timesync,timesync.counter,true);
#ifdef RT_AIS_LIVE
  rt_ais_smart_reset(&ais.smart);rt_ais_smart_bind(&ais.smart,NULL);
#endif
  last_counter=sys;us_rem=0;
 
 }
 uint32_t cur=counter(),delta=(last_counter-cur)&0xffffffu;last_counter=cur;cycle_total+=delta;
 unsigned scale=core_hz/1000000u;uint32_t n=us_rem+delta;
 uint32_t nominal=timesync.counter+n/scale;us_rem=n%scale;us=rt_time_update(&timesync,nominal);return us;
}

#ifdef RT_AIS_UNIFIED
static void gps_capture(void){
 if(gps_ok&&ready&&!air_active)bsp_gps_capture(&gps);
}
static void gps_service(void){
 if(!gps_ok||!ready||air_active)return;
 tr_loop_clock(&loop,update_time());
 if(bsp_gps_poll(&gps,loop.ms)){gps_ok=0;(gps_defer_fix?&gps_pending_fix:&ais.store.own)->valid=false;}
}
static void gps_rf_idle(void){
 /* Only transport bytes here; never parse NMEA within a timed
  * RF transaction, or insert work into PA start/shutdown. */
 if(!transmitter.dirty)gps_capture();
}
/* 500 us is an admission margin, not an extension of RF settle.
 * Capture is continuous; parse preferably while the existing guard runs.
 * Do not starve GPS when the voice receiver stays on one channel. */
static void gps_voice_window(void){
 if(!gps_ok||!ready||air_active)return;
 gps_capture();
 if(transmitter.dirty||bsp_panel_ptt()){gps_service();return;}
 if(runtime.rx.phase==TR_SETTLE){
  uint32_t now=update_time();
  unsigned settle=runtime.rx.shared_auto?gTriple.settle_ms:
   gTriple.syl?gTriple.syl_settle_ms:gTriple.settle_ms;
  uint32_t elapsed=now-runtime.rx.since;
  if(1000u*settle>500u&&elapsed<1000u*settle-500u)gps_service();
 }else if(runtime.rx.phase!=TR_PROBE||gps.stage_count>=BSP_GPS_STAGE_HIGH)gps_service();
}
static void gps_map_work(void){
 gps_capture();
 if(gps.stage_count>=BSP_GPS_STAGE_HIGH)gps_service();
}
/* Map calculation can take several UART byte periods. Service GPS
 * without publishing a new own position into the immutable UI snapshot. */
static int gps_map_render(void){
 gps_pending_fix=ais.store.own;gps_defer_fix=true;ui.work_service=gps_map_work;
 int e=rt_tmr_ui_ais(&ui,&ais,ais_first);
 ui.work_service=0;gps_defer_fix=false;ais.store.own=gps_pending_fix;
 return e;
}
#endif
/* Startup markers only: preserve recovery evidence without a resident log ring.
 * Normal runtime UART is exclusively the V3 W83 stream, default OFF. */
static uint32_t raw_stamp(void){(void)update_time();return (uint32_t)timesync.raw;}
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
 e=adc?bsp_panel_battery_init():-1;battery_hw=e==0;stage("battery_adc",e);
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
#ifdef RT_AIS_UNIFIED
 gTriple.baud_index=4; /* legacy journal field; AIR REC is fixed at 115200 */
#endif
 /* Restore one complete committed snapshot after installing plans and
    native microphone limits. Factory calibration NOR remains read-only. */
 tr_mic_configure(&gTriple,8,4);
 RtNvIO nv_io;
 nv_ok=bsp_nv_open(&identity,core_hz,&nv_io)&&rt_nv_open(&nv,nv_io,&gTriple);
 nv_seen=nv.saved_hash;
 tr_runtime_init(&runtime);rt_tmr_radio_init(&radio,&rf_bus);(void)rt_tmr_radio_gain(&radio,gTriple.rx_dac_gain);rx=rt_tmr_radio_io(&radio);
#ifdef RT_AIS_UNIFIED
 status_original_tune=rx.tune;rx.tune=status_tune;
#endif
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
 #ifdef RT_AIS_LIVE
 gps.sentence=gps_sentence;gps.stamp=raw_stamp;
#ifdef RT_AIS_UNIFIED
 rf_bus.idle_service=gps_rf_idle;
#endif
 #endif
 bsp_target_mmio.write(0,0xe000e014u,0xffffffu);bsp_target_mmio.write(0,0xe000e018u,0);bsp_target_mmio.write(0,0xe000e010u,5);
 last_counter=counter();timed=true;
 unsigned thz=bus_hz();if(thz<core_hz)thz*=2u;
 time_hw=bsp_time_start(&bsp_target_mmio,thz);
 rt_time_init(&timesync,time_hw?bsp_time_read(&bsp_target_mmio):0);
 if(time_hw)gps.timing_clock=timing_clock;
 #ifdef RT_AIS_LIVE
 rt_ais_smart_bind(&ais.smart,time_hw?&timesync:NULL);
 #endif
 volatile uint32_t *guard=_stack_limit;guard[0]=0x7ab9c341u;guard[1]=0x95463cbeu;
 tr_loop_init(&loop,0);
 #ifdef RT_AIS_UNIFIED
 rt_rx_unified_init(&unified,0);
 rt_tmr_ais_enter(&ais);rt_tmr_ais_settings(&ais,&gTriple.ais);ais.config.settle_ms=gTriple.settle_ms;ais_default_range=gTriple.ais.range;
 ais_led_hw=bsp_panel_ais_led_init()==0;
 #endif
 uint32_t reset=bsp_target_mmio.read(0,0x40023874u);
 if(reset&(1u<<29)){stage("WDT_RESET",(rt_crash_mark==~rt_crash_inverse)?(int)rt_crash_mark:-1);stage("CFSR",(int)rt_crash_fault);}
 rt_crash_fault=0;
 bsp_target_mmio.write(0,0x40023874u,reset|(1u<<24));
 stage("TIME_TMR2",time_hw?0:-1);
 tr_runtime_view(&runtime,&gTriple,0,0,&view);ui_observation();
 if(rt_tmr_ui_update(&ui,&view,radio.fault,!radio.fault&&cal.valid&&(ptt_ok||adc)))return -1;
 stage("TMR_READY_RX_TX",!radio.fault&&cal.valid?0:-1);
 progress(1);bool wd_on=bsp_time_watchdog(&bsp_target_mmio);
 stage("WDT_ARM",wd_on?0:-1);last_counter=counter();ready=1;return 0;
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
  if(e<0){adc=0;adc_value=65535;adc_sample_valid=false;adc_pending=false;rt_battery_invalidate(&battery);}
 }
 now=update_time();
 bool side_ok=adc&&adc_sample_valid&&now-adc_sample_us<=5000u;
 uint8_t physical=side_ok?rt_tmr_ptt(0,adc_value):0xffu;
 uint8_t side=rt_tmr_ptt_hold(&ptt_inputs,physical,adc_value,side_ok);
 return rt_tmr_ptt_inputs(&ptt_inputs,ptt_ok&&bsp_panel_ptt(),ptt_ok,side,side_ok,now);
}
/* Battery is maintenance, not a PTT sample. Only switch the mux with
 * both groups physically released. Always obtain the next PTT reading
 * from the ordinary PC2 conversion path, never from a battery transaction. */
static void poll_battery(uint8_t raw){
 uint32_t now=update_time();
 if(raw||transmitter.dirty||!adc||!battery_hw||!adc_sample_valid||
    now-adc_sample_us>5000u||rt_tmr_ptt(0,adc_value)!=0||
    (ptt_ok&&bsp_panel_ptt())||(battery_polled&&now-battery_poll_us<1000000u))return;
 unsigned braw=0,discard=0;
 battery_polled=true;battery_poll_us=now;
 int e=bsp_panel_battery_adc(update_time,&braw,&discard);
 adc_sample_valid=adc_pending=false;
 if(e>0){
 if(rt_battery_observe(&battery,update_time(),braw)){
#ifdef RT_AIS_UNIFIED
  status.batt_ok=true;status.batt_dv=battery.dv;status.batt_at=loop.ms;
#endif
 }
 }
 else{
  rt_battery_invalidate(&battery);battery_hw=false;
  if(e==-2){memset(&ptt_inputs.side,0,sizeof ptt_inputs.side);ptt_inputs.side_held=0;
   if(bsp_panel_adc_init()){adc=0;adc_value=65535;}
  }
 }
}
/* Persist accepted changes, never an unfinished station/menu draft.
 * Auto-save 700 ms after the snapshot stabilises; explicit EV_SAVE is
 * immediate once inputs and PA are at rest. Each visit performs at most
 * one program word or sector erase. PTT/RF are always serviced first. */
static void nv_notice(bool ok){
 runtime.notice=ok?1:2;runtime.notice_since=loop.ms;
}
static void service_nv(uint8_t raw,TrEvent event){
 if(event==EV_SAVE)nv_force=true;
 if(!nv_ok){if(nv_force){nv_notice(false);nv_force=false;}return;}
 if(raw||transmitter.dirty||runtime.tx.phase!=TX_RX||gTriple.tx_owner>=0||
    (ptt_ok&&bsp_panel_ptt())||
    (adc&&(!adc_sample_valid||us-adc_sample_us>5000u||rt_tmr_ptt(0,adc_value)!=0)))return;
 if(nv.writing){
  int result=rt_nv_step(&nv);
  if(result){if(result<0){nv_ok=false;nv_notice(false);}else if(nv_notify)nv_notice(true);nv_notify=false;}
  return;
 }
 if(runtime.keys.station_control||runtime.keys.edit||runtime.keys.menu_edit||
    runtime.keys.channel_open||loop.key!=KNONE)return;
 if(!nv_force&&loop.ms-nv_check_ms<100u)return;
 nv_check_ms=loop.ms;
 if(!rt_nv_snapshot(&nv,&gTriple)){nv_ok=false;nv_notice(false);return;}
 if(nv.hash!=nv_seen){nv_seen=nv.hash;nv_changed_ms=loop.ms;}
 if(!nv_force&&(nv.hash==nv.saved_hash||loop.ms-nv_changed_ms<700u))return;
 nv_notify=nv_force;nv_force=false;
 int result=rt_nv_begin(&nv,nv_notify);
 if(result){if(result<0){nv_ok=false;nv_notice(false);}else if(nv_notify)nv_notice(true);nv_notify=false;}
}
static void ptt_trace(uint32_t now,uint8_t raw){
#if TR_FEATURE_TELEMETRY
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
#else
 (void)now;(void)raw;
#endif
}
#ifdef RT_AIS_UNIFIED
static void timing_ais_ready(uint32_t t){
 if(ais_settle_pending){uint32_t d=t-ais_settle_at;if(d>ui.settle_max_us)ui.settle_max_us=d;ais_settle_pending=false;}
}
#endif
static bool ais_tune(void *ctx,uint32_t hz){
 (void)ctx;
 /* Existing primary receiver only. No TX path or chip B. */
 if(hz!=161975000u&&hz!=162025000u)return false;
#ifdef RT_AIS_LIVE
 rt_ais_smart_tune(&ais.smart,update_time());
#endif
 /* In production retain warm RX power across receive-only handovers.
    No PA/link is active during programming. Keep the old cold path in
    archival builds; even the warm route gets post-VCO settle time. */
 #ifdef RT_AIS_UNIFIED
 uint32_t switching=update_time();ais_settle_pending=false;
 if(radio.tuned)rt_tmr_radio_quiet(&radio);
 #else
 rt_tmr_radio_off(&radio);
 #endif
 #ifdef RT_AIS_LIVE
 if(radio.fault||!rx.tune(rx.ctx,hz,TR_FMW)||bsp_rf_ais_config_gain(&rf_bus,&ais_rf,RT_AIS_DISC,true,6u*ais.settings.gain))return false;
 radio.muted=true;
 #ifdef RT_AIS_UNIFIED
 ais_settle_at=update_time();ais_rf_ready_at=ais_settle_at+1000u*gTriple.settle_ms;
 uint32_t d=ais_settle_at-switching;if(d>ui.switch_max_us)ui.switch_max_us=d;
 ais_settle_pending=true;settle_free_pending[1]=true;
 if(ais_adc&&bsp_panel_ais_prepare_until(update_time,ais_rf_ready_at))return false;
 #endif
 return true;
 #else
 if(radio.fault||!rx.tune(rx.ctx,hz,TR_FMW)||bsp_rf_ais_config(&rf_bus,&ais_rf,(unsigned)ais.profile,ais.wide_rf))return false;
 radio.muted=false;return true;
 #endif
}
static bool ais_capture(void *ctx){(void)ctx;bool ok=ais_adc&&!bsp_panel_ais_start();
#ifdef RT_AIS_LIVE
 if(ok){uint32_t t=update_time();rt_ais_smart_capture(&ais.smart,ais.schedule.channel,t);
 #ifdef RT_AIS_UNIFIED
 rt_status_mark(&status,t,ais.schedule.channel?RT_STATUS_B:RT_STATUS_A);
 if(unified.ais||unified.mode==RT_RX_MODE_AIS){
  unified_capture_at=t;unified_scan_phase_valid=rt_time_qualified(&timesync);
  unified_scan_epoch=timesync.epoch;unified_scan_error=rt_time_error(&timesync);
  unified_scan_gaps=ais.gaps;unified_scan_lost=ais.lost_samples;unified_scan_overflow=ais.overflow;unified_scan_drops=ais.fast_queue_drop;
  if(unified_scan_phase_valid)rt_ais_smart_watch(&ais.smart,ais.schedule.channel,(uint32_t)rt_time_slot(&timesync,timesync.mono,0));
  scan_capture_start=rt_time_at(&timesync,rt_time_sample_raw(ais.smart.capture_us,0,0));
  mode2_scan_valid=true;mode2_scan_first=true;
  mode2_scan_start=scan_capture_start;mode2_watch_start=rt_time_sample_raw(ais.smart.capture_us,0,0);mode2_scan_head=scan_proof_head=0;
  unified.age_run[ais.schedule.channel]=0;
 }
 gTriple.ais_last_b=ais.schedule.channel!=0;
#if TR_FEATURE_TELEMETRY
 if(gTriple.ais_log)rt_log_start(&ais_window,&ais,t);
#endif
 #endif
 }
#endif
 return ok;
}
static void ais_pause(void *ctx){(void)ctx;if(ais_adc)bsp_panel_ais_pause();
#ifdef RT_AIS_UNIFIED
 rt_ais_smart_watch_reset(&ais.smart);
 status_mark(update_time(),RT_STATUS_SWITCH);
#if TR_FEATURE_TELEMETRY
 if(ais_window.active)rt_log_finish(&ais_window,&ais,&runtime.rx.wd,update_time(),
    (unified.ais?1u:0u)|(ais.incomplete?2u:0u)|(ais.cancel?4u:0u)|(ais.fault?8u:0u));
#endif
#endif
}
static const RtTmrAisIO ais_io={.tune=ais_tune,.capture=ais_capture,.pause=ais_pause};
#ifdef RT_AIS_LIVE
static void ais_pump(void *ctx);
static void gps_sentence(void *ctx,const char *s,size_t n,uint32_t now,int ok){
 (void)ctx;if(ok>=0){
#ifdef RT_AIS_UNIFIED
  rt_status_nmea(&status,s,n,now);
#endif
  RtFix *own=&ais.store.own;
#ifdef RT_AIS_UNIFIED
  if(gps_defer_fix)own=&gps_pending_fix;
#endif
  bool fix=rt_tmr_ais_gps(own,s,n,now);
  if(fix&&own->valid&&gps_stream.utc_valid&&n>=14&&!memcmp(s+3,"RMC",3))
   rt_time_gps(&timesync,gps.sentence_raw,gps_stream.utc_ms);
 }
}
#endif
static void __attribute__((unused)) enter_ais(void){
#ifdef RT_AIS_UNIFIED
 status_mark(update_time(),RT_STATUS_SWITCH);
#endif
 tx.stop(tx.ctx);transmitter.inhibited=true;rt_tmr_radio_off(&radio);
 tmr_detail_before_ais=runtime.keys.diagnostic;
 tr_runtime_pause_reset(&runtime,loop.ms);gTriple.tx_owner=-1;
 memset(&ptt_inputs,0,sizeof ptt_inputs);adc_pending=adc_sample_valid=false;
 rt_battery_invalidate(&battery);battery_polled=false;
 #ifdef RT_AIS_UNIFIED
 set_rx_mode(RT_RX_MODE_AIS);
 alarm_key=(RtAlarmKey){0};
 rt_tmr_ais_leave(&ais,&ais_io);
 ui_ais_settings();
 runtime.keys.ais_view=true;runtime.keys.ais_only=true;ais.fast_stop_on_valid=false;
 ais.fault=false;ais.fault_code=0;ais.cancel=false;ais.page=0;ais.stats_page=false;
 #else
 rt_tmr_ais_enter(&ais);rt_tmr_ais_settings(&ais,&gTriple.ais);
 #endif
 ais_mode=true;ais_noise_at=0;
#ifndef RT_AIS_UNIFIED
 ais_first=0;
#endif
 #ifdef RT_AIS_UNIFIED
 runtime.keys.held=loop.key;runtime.keys.fired=true;
 #endif
 #ifdef RT_AIS_LIVE
 ais_settings_open=ais_save_pause=ais_quick_dirty=false;
#ifdef RT_AIS_UNIFIED
 status_deferred_save=false;
#endif
 ais_recovery_count=0;AIS_PLAN_RESET();ais.pump=ais_pump;ais_pump_at=0;ais_dma_retries=0;ais_front_ready=false;ais_ui_priority=false;ui.ais_drawn=false;ais_deferred_key=KNONE;ais_led_hw=bsp_panel_ais_led_init()==0;
 #else
 ais_rssi_at=0;cal_csv.active=false;
 #endif
 if(radio.fault||transmitter.fault||bsp_rf_ais_begin(&rf_bus,&ais_rf)){ais.fault=true;ais.fault_code=1;return;}
 if(!adc||bsp_panel_ais_acquire(core_hz,bus_hz()*2u)){ais.fault=true;ais.fault_code=2;return;}
 ais_adc=true;adc=0;
}
static bool leave_ais(void){
 rt_tmr_ais_leave(&ais,&ais_io);rt_tmr_radio_off(&radio);
 #ifdef RT_AIS_LIVE
 if(ais_led_hw)(void)bsp_panel_ais_led(0);
 ais_led_hw=false;
 #endif
 int restore_rf=bsp_rf_ais_end(&rf_bus,&ais_rf);
 if(ais_adc){int e=bsp_panel_ais_release();ais_adc=false;adc=e==0;if(e)return false;
  battery_hw=bsp_panel_battery_init()==0;}
 #ifdef RT_AIS_UNIFIED
 else {if(bsp_panel_ais_release()||(adc&&bsp_panel_adc_init())){adc=0;return false;}}
 ais.smart.capture_valid=false;
 #endif
 if(restore_rf||radio.fault)return false;
 adc_pending=adc_sample_valid=false;adc_value=65535;
 memset(&ptt_inputs,0,sizeof ptt_inputs);tr_runtime_pause_reset(&runtime,loop.ms);gTriple.tx_owner=-1;
 runtime.keys.diagnostic=tmr_detail_before_ais;
 ais_mode=false;transmitter.inhibited=false;
 #ifdef RT_AIS_UNIFIED
 set_rx_mode(RT_RX_MODE_SHARED);
 ais.settings.rx_mode=(uint8_t)tr_ais_rx_normalize(gTriple.ais.rx_mode);
 draw_at=loop.ms-100u;
 #endif
 return true;
}
#ifdef RT_AIS_UNIFIED
/* Standalone menu-only acquisition. No AIS decoder, TMR scanner, flash,
 * display analysis or telemetry may touch the scratch overlay until exit. */
static void ais_settings_pause(void);
static void air_menu(void){
 runtime.keys.menu=TR_MENU_AIR;runtime.keys.submenu=TR_AIR_START;
 runtime.keys.engineering=true;runtime.keys.menu_edit=false;
 runtime.keys.held=loop.key;runtime.keys.fired=true;
}
static bool air_restore(void){
 bsp_panel_ais_pause();rt_tmr_radio_off(&radio);
 int re=bsp_rf_air_end(&rf_bus,&air_rf),ae=bsp_panel_ais_release();
 if(!ae&&!ais_adc)ae=bsp_panel_adc_init();
 ais_adc=false;adc=ae==0;
 battery_hw=adc&&bsp_panel_battery_init()==0;
 adc_pending=adc_sample_valid=false;adc_value=65535;
 rt_battery_invalidate(&battery);battery_polled=false;
 memset(&ptt_inputs,0,sizeof ptt_inputs);tr_runtime_pause_reset(&runtime,loop.ms);gTriple.tx_owner=-1;
 rt_tmr_ais_gap(&ais);ais.smart.capture_valid=false;
 air_active=false;
 if(re||ae||radio.fault){transmitter.inhibited=true;air.state=AIR_ERROR;return false;}
 transmitter.inhibited=false;
 if(air_return_mode==RT_RX_MODE_AIS){
  enter_ais();ais_settings_pause();ais_settings_open=true;
 }else{
  set_rx_mode((RtRxMode)air_return_mode);
  runtime.keys.ais_view=air_return_view;runtime.keys.diagnostic=air_return_diag;
 }
 air_menu();runtime.key_release_required=true;
 draw_at=loop.ms-150u;return true;
}
static bool air_start(void){
 air_error=air_active?1:(!adc&&!ais_mode)?2:nv.writing?3:transmitter.dirty?4:
   runtime.tx.phase!=TX_RX?5:radio.fault?6:transmitter.fault?7:bsp_panel_ptt()?8:
   !tr_air_valid(&gTriple.air)?9:0;
 if(air_error){air.state=AIR_ERROR;return true;}
 air_return_mode=unified.mode;air_return_view=runtime.keys.ais_view;air_return_diag=runtime.keys.diagnostic;
 if(ais_mode&&!leave_ais())return false;
 /* The ordinary service released any background AIS lease on menu entry. */
 rt_tmr_ais_leave(&ais,&ais_io);ais.smart.capture_valid=false;
 tx.stop(tx.ctx);transmitter.inhibited=true;
 memset(&air,0,sizeof air);air.state=AIR_WAIT;air.batch=gTriple.air.count;
 air_active=true;status_mark(update_time(),RT_STATUS_IDLE);air_menu();
 rt_tmr_radio_off(&radio);
 int err;
 if(radio.fault)air_error=0x10;
 else if((err=bsp_rf_air_begin(&rf_bus,&air_rf)))air_error=err<=-256?(uint16_t)-err:0x11;
 else if(!rx.tune(rx.ctx,gTriple.air.hz,gTriple.air.mode==2u?TR_AM:TR_FMW))air_error=0x12;
 else if((err=bsp_rf_air_config(&rf_bus,&air_rf,&gTriple.air,air_regs)))air_error=err<=-256?(uint16_t)-err:0x13;
 else if(!adc)air_error=0x14;
 else if(bsp_panel_ais_acquire(core_hz,bus_hz()*2u))air_error=0x15;
 if(air_error){air.state=AIR_ERROR;return air_restore();}
 ais_adc=true;adc=0;
 if(bsp_panel_air_rate(gTriple.air.rate,&air_div)){
  air_error=0x16;
  air.state=AIR_ERROR;return air_restore();
 }
 air_ready_at=update_time()+1000u*gTriple.air.settle;
 air_drain_at=loop.ms;
 return true;
}
static size_t air_write(void *ctx,const uint8_t*p,size_t n){return bsp_uart6_write(ctx,p,n);}
static void air_seal(uint8_t flags){
 bsp_panel_ais_pause();rt_air_seal(&air,flags);air_drain_at=loop.ms;
}
static void air_poll(void){
 uint16_t block[BSP_AIS_BLOCK];
 /* Main PTT requests STOP, never transmit. All side PTTs remain inhibited
    until ADC ownership and the fresh-release latch are restored. */
 if(bsp_panel_ptt()){air.stop=true;air_seal(AIR_STOP);return;}
 int n=bsp_panel_ais_read(block);
 if(n<0){air_seal(n==-2?AIR_GAP:AIR_ADC_ERROR);return;}
 if(n>0){
  if(!rt_air_block(&air,ais.record_mem,block)){air_seal(AIR_ADC_ERROR);return;}
  if(air.count==air.capacity){air_seal(0);return;}
 }
 if(loop.ms-air.ms>(uint32_t)air.capacity*1000u/air.rate+100u){air_seal(AIR_TIMEOUT);return;}
 uint32_t pos;
 if(bsp_panel_ais_position(air.count,&pos)||pos>=air.capacity)return;
 unsigned row=pos/air.step;
 if(row==air.last_row)return;
 air.last_row=(uint16_t)row;
 static const uint8_t regs[4]={0x67,0x65,0x63,0x64};
 for(unsigned k=0;k<4;k++){
  uint32_t before,after;uint16_t value;
  if(bsp_panel_ais_position(air.count,&before)||bsp_rf_rx_read(&rf_bus,regs[k],&value))continue;
  if(!bsp_panel_ais_position(air.count,&after)&&after>=before&&after-before<=air.step/2u)
   rt_air_reg(&air,ais.record_mem,row,k,before+(after-before)/2u,value);
 }
}
static int air_service(TrKey click){
 if(click==KEXIT||bsp_panel_ptt())air.stop=true;
 if(air.state==AIR_EXPORT){
  if(loop.ms-air_drain_at>5000u){air.state=AIR_ERROR;}
  else if(rt_air_drain(&air,ais.record_mem,air_write,&uart)){air_ready_at=update_time()+40000u;air_drain_at=loop.ms;}
 }
 if(air.state==AIR_WAIT&&air.stop)air.state=AIR_DONE;
 if(air.state==AIR_WAIT&&loop.ms-air_drain_at>5000u)air.state=AIR_ERROR;
 if(air.state==AIR_DONE||air.state==AIR_ERROR){
  if(bsp_uart6_idle(&uart)||loop.ms-air_drain_at>5000u)return air_restore()?0:-1;
 }
 if(lcd&&loop.ms-draw_at>=100u){
  draw_at=loop.ms;tr_runtime_view(&runtime,&gTriple,loop.ms,0,&view);ui_observation();
  if(rt_tmr_ui_update(&ui,&view,radio.fault,false))lcd=0;
 }
 if(lcd&&bsp_panel_service(loop.ms))lcd=0;
 if(air.state==AIR_WAIT&&(int32_t)(update_time()-air_ready_at)>=0&&bsp_uart6_idle(&uart)){
  const uint32_t baud=115200u;
  if(!(uart.ready&&uart.baud==baud)&&bsp_uart6_init(&uart,&bsp_target_mmio,core_hz,baud)){
   air_error=0x17;air.state=AIR_ERROR;return air_restore()?0:-1;
  }
  rt_air_begin(&air,ais.record_mem,sizeof ais.record_mem,&gTriple.air,air_div,air_regs,loop.ms);
  if(air.state!=AIR_CAPTURE||bsp_panel_ais_start()){
   air_error=air.state!=AIR_CAPTURE?0x18:0x19;
   air.state=AIR_ERROR;return air_restore()?0:-1;
  }
 }
 return 0;
}
#endif
#ifndef RT_AIS_LIVE
static size_t ais_trace_write(void *ctx,const uint8_t *p,size_t n){return bsp_uart6_write(ctx,p,n);}
/* Compact aggregate only; no raw capture or blocking UART. Start after
 * the generator stops, so results do not change while rows are drained. */
static void cal_csv_start(void){
 if(!bsp_uart6_idle(&uart))return;
 if(!(uart.ready&&uart.baud==115200u)&&bsp_uart6_init(&uart,&bsp_target_mmio,core_hz,115200u))return;
 memset(&cal_csv,0,sizeof cal_csv);cal_csv.active=true;cal_csv.crc=0xffffu;
 rt_ais_cal_reset(&ais.cal,false);ais.cal.exporting=true;
}
static void cal_csv_stop(void){cal_csv.active=false;ais.cal.exporting=false;}
static uint16_t cal_crc(uint16_t crc,uint8_t v){
 crc^=(uint16_t)v<<8;
 for(unsigned i=0;i<8;i++)crc=(uint16_t)((crc<<1)^((crc&0x8000u)?0x1021u:0u));
 return crc;
}
static void cal_csv_service(void){
 if(!cal_csv.active)return;
 if(cal_csv.off==cal_csv.size){
  int n;
  unsigned end=ais.cal.crc_mode?RT_AIS_CRC_TRIALS+3u:RT_AIS_CAL_LEVELS+2u;
  if(ais.cal.crc_mode){
   const RtAisCrcScan*r=&ais.cal.crc;const int16_t *t=ais.cal.crc_filter.tap;
   if(cal_csv.row==0)n=snprintf(cal_csv.line,sizeof cal_csv.line,"AISCRC3,%u,%s,%c,-%u,%d,%d,%d,%d,%d\n",ais.schedule.channel+1u,ais.profile==RT_AIS_DISC?"DISC":"RAW",ais.wide_rf?'W':'N',60u+ais.cal.level,t[0],t[1],t[2],t[3],t[4]);
   else if(cal_csv.row==1)n=snprintf(cal_csv.line,sizeof cal_csv.line,"AISCRCSTAT,%lu,%lu,%lu,%lu,%lu,%lu,%u,%lu,%u,%lu,%lu,%ld,%ld,%lu,%lu,%ld,%ld\n",(unsigned long)r->samples,(unsigned long)r->completed,(unsigned long)r->raw_ok,(unsigned long)r->fir_ok,(unsigned long)r->either_ok,(unsigned long)r->other_crc,r->anchor_max,(unsigned long)r->max_block_us,ais.cal.crc_budget,(unsigned long)r->rejected,(unsigned long)r->score_sum,(long)r->phase_sum,(long)r->period_sum,(unsigned long)r->blind_ok,(unsigned long)r->blind_score_sum,(long)r->blind_phase_sum,(long)r->blind_period_sum);
   else if(cal_csv.row==2)n=snprintf(cal_csv.line,sizeof cal_csv.line,"timing,slicer,threshold,crc_ok,bit_errors,bits,dc_q4_sum,shift_q4_sum,amp_q4_sum\n");
   else if(cal_csv.row<end){unsigned i=cal_csv.row-3u,timing,kind,threshold;rt_ais_crc_param(i,&timing,&kind,&threshold);n=snprintf(cal_csv.line,sizeof cal_csv.line,"%u,%u,%u,%u,%u,%lu,%ld,%lu,%lu\n",timing,kind,threshold,r->wins[i],r->errors[i],(unsigned long)(r->completed*RT_AIS_CRC_BITS),(long)r->dc_sum[i],(unsigned long)r->shift_sum[rt_ais_crc_group(i)],(unsigned long)r->amp_sum[rt_ais_crc_group(i)]);}
   else if(cal_csv.row==end)n=snprintf(cal_csv.line,sizeof cal_csv.line,"AISCRCEND,%lu,%04X\n",(unsigned long)ais.gaps,(unsigned)cal_csv.crc);
   else {cal_csv_stop();return;}
  }else if(cal_csv.row==0)n=snprintf(cal_csv.line,sizeof cal_csv.line,"AISCAL1,%u,%s,%c\n",ais.schedule.channel+1u,ais.profile==RT_AIS_RAW?"RAW":"DISC",ais.wide_rf?'W':'N');
  else if(cal_csv.row==1)n=snprintf(cal_csv.line,sizeof cal_csv.line,"tx_gain_db,samples,matched,rejected,r2_permille,bit_errors,bits,hold_errors,hold_symbols,phase_q8,ppm,dc,amp,tap_m2,tap_m1,tap_0,tap_p1,tap_p2,noise_bg,noise_match,noise_n,anchor_max\n");
  else if(cal_csv.row<RT_AIS_CAL_LEVELS+2u){
   unsigned i=cal_csv.row-2u;const RtAisCalRow*r=&ais.cal.row[i];
   long d=r->count?(long)r->count:1;
   n=snprintf(cal_csv.line,sizeof cal_csv.line,"-%u,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%ld,%ld,%lu,%lu,%ld,%ld,%ld,%ld,%ld,%d,%d,%lu,%u\n",60u+i,
    (unsigned long)r->samples,(unsigned long)r->count,(unsigned long)r->rejected,(unsigned long)(r->score_sum/(unsigned long)d),
    (unsigned long)r->bit_errors,(unsigned long)r->bits,(unsigned long)r->hold_errors,(unsigned long)r->hold_symbols,
    (long)r->phase_sum/d,(long)r->ppm_sum/d,(unsigned long)(r->dc_sum/(unsigned long)d),(unsigned long)(r->amp_sum/(unsigned long)d),
    (long)r->tap_sum[0]/d,(long)r->tap_sum[1]/d,(long)r->tap_sum[2]/d,(long)r->tap_sum[3]/d,(long)r->tap_sum[4]/d,
    r->bg_n?(int)(r->bg_sum/r->bg_n):-1,r->noise_n?(int)(r->noise_sum/r->noise_n):-1,(unsigned long)r->noise_n,(unsigned)r->anchor_max);
  }else if(cal_csv.row==RT_AIS_CAL_LEVELS+2u)n=snprintf(cal_csv.line,sizeof cal_csv.line,"AISCALEND,%lu,%04X\n",(unsigned long)ais.gaps,(unsigned)cal_csv.crc);
  else {cal_csv_stop();return;}
  if(n<=0||(size_t)n>=sizeof cal_csv.line){cal_csv_stop();return;}
  if(cal_csv.row<end)for(int i=0;i<n;i++)cal_csv.crc=cal_crc(cal_csv.crc,(uint8_t)cal_csv.line[i]);
  cal_csv.row++;cal_csv.size=(uint16_t)n;cal_csv.off=0;
 }
 unsigned left=cal_csv.size-cal_csv.off;if(left>16u)left=16u;
 cal_csv.off+=(uint16_t)bsp_uart6_write(&uart,(const uint8_t*)cal_csv.line+cal_csv.off,left);
}
/* Dedicated, exclusive recorder. During the ~100 ms capture no TFT,
 * GPS, calibration, signal processing or UART service competes with DMA.
 * All four existing read-only BK registers are timestamped separately. */
static void record_enter(void){
 cal_csv_stop();ais_pause(0);ais.capture=false;
 ais.profile=RT_AIS_DISC;ais.wide_rf=true;ais.schedule.channel=0;
 bool ok=ais_tune(0,161975000u);
 ais.record=(RtPa5Record){.enabled=true,.state=ok?RT_REC_IDLE:RT_REC_ERROR,
  .capacity=(uint16_t)rt_rec_capacity(sizeof ais.record_mem),.channel=0,.profile=RT_AIS_DISC,.wide=1};
 ais.fault=!ok;
}
static void record_leave(void){
 ais_pause(0);rt_tmr_ais_enter(&ais);rt_tmr_ais_settings(&ais,&gTriple.ais);ais_first=0;
 ais_rssi_at=ais_noise_at=0;
}
static void record_finish(uint8_t flags){
 ais_pause(0);ais.capture=false;
 if(ais.record.count)rt_rec_slot(&ais.record,ais.record_mem,(ais.record.start+ais.record.count-1u)/RT_REC_STEP);
 rt_rec_seal(&ais.record,flags);
}
static void record_poll(void){
 RtPa5Record*r=&ais.record;
 uint16_t block[BSP_AIS_BLOCK];
 int n=bsp_panel_ais_read(block);
 if(n<0){
  if(r->triggered)record_finish(n==-2?RT_REC_GAP:RT_REC_ADC_ERROR);
  else{ais_pause(0);ais.capture=false;r->state=n==-2?RT_REC_WAIT:RT_REC_ERROR;r->wait_until=loop.ms+RT_REC_KEY_MS;}
  return;
 }
 if(n>0){
  if(!rt_rec_block(r,ais.record_mem,block)){
   if(r->triggered)record_finish(RT_REC_ADC_ERROR);
   else{ais_pause(0);ais.capture=false;r->state=RT_REC_ERROR;}
   return;
  }
  if(r->triggered&&r->count==r->capacity){record_finish(r->active?RT_REC_TAIL_ACTIVE:0);return;}
 }
 if(r->triggered&&loop.ms-r->ms>250u){record_finish(RT_REC_TIMEOUT);return;}
 if(!r->triggered&&loop.ms-r->ms>=RT_REC_SEARCH_MS){
  /* Give the keyboard/display a bounded service opportunity while idle.
     No frame is emitted; UART export remains the only long receive gap. */
  ais_pause(0);ais.capture=false;r->state=RT_REC_WAIT;r->wait_until=loop.ms+RT_REC_KEY_MS;return;
 }
 uint32_t pos;
 if(bsp_panel_ais_position(r->consumed,&pos))return;
 if(r->triggered&&pos>=r->start+r->capacity)return;
 uint32_t slot=pos/RT_REC_STEP;
 if(r->slot_epoch==slot)return;
 rt_rec_slot(r,ais.record_mem,slot);
 static const uint8_t regs[4]={0x67,0x65,0x63,0x64};
 uint16_t v[4]={65535u,65535u,65535u,65535u};
 for(unsigned k=0;k<4;k++){
  uint32_t before,after;uint16_t value;
  if(bsp_panel_ais_position(r->consumed,&before))continue;
  if(bsp_rf_rx_read(&rf_bus,regs[k],&value)||value==0xffffu)continue;
  if(!bsp_panel_ais_position(r->consumed,&after)&&after>=before&&after-before<=24u){
   rt_rec_bk(r,ais.record_mem,slot,k,before+(after-before)/2u,value);v[k]=value;
  }
 }
 (void)rt_rec_event(r,pos,v[0],v[1],v[2]);
}
static int record_service(TrKey click){
 RtPa5Record*r=&ais.record;
 if(click==KSTAR||click==K1){record_leave();if(click==K1&&!leave_ais())return -1;return 0;}
 if(click==K7){r->stop=true;if(r->state==RT_REC_WAIT)r->state=RT_REC_DONE;}
 if(click==K0&&!ais.fault&&(r->state==RT_REC_IDLE||r->state==RT_REC_DONE||r->state==RT_REC_ERROR)){
  if(bsp_uart6_idle(&uart)&&((uart.ready&&uart.baud==115200u)||!bsp_uart6_init(&uart,&bsp_target_mmio,core_hz,115200u))){
   r->sent=0;r->seq=0;r->stop=false;r->state=RT_REC_WAIT;r->wait_until=loop.ms;
  }
 }
 if(r->state==RT_REC_EXPORT)(void)rt_rec_drain(r,ais.record_mem,ais_trace_write,&uart);
 if(lcd&&loop.ms-draw_at>=150u){draw_at=loop.ms;if(rt_tmr_ui_ais(&ui,&ais,0))lcd=0;}
 if(lcd&&bsp_panel_service(loop.ms))lcd=0;
 if(r->state==RT_REC_WAIT&&(int32_t)(loop.ms-r->wait_until)>=0&&bsp_uart6_idle(&uart)){
  rt_rec_arm(r,ais.record_mem,sizeof ais.record_mem,loop.ms);
  if(r->state==RT_REC_SEARCH){if(!ais_capture(0))r->state=RT_REC_ERROR;else ais.capture=true;}
 }
 return 0;
}
static int __attribute__((unused)) ais_service(uint32_t start,TrKey click){
 if(ais.record.enabled)return record_service(click);
 if(!ais.cal.enabled&&!ais.fault){
  if(click==KM){ais.sql_menu=!ais.sql_menu;click=KNONE;}
  else if(ais.sql_menu){
   if(click==KEXIT)ais.sql_menu=false;
   else {
    unsigned level=ais.settings.sql;
    if(click<=K9)level=(unsigned)(click-K0);
    else if(click==KUP&&level<9u)level++;
    else if(click==KDOWN&&level>0u)level--;
    rt_tmr_ais_sql(&ais,level);gTriple.ais.sql=ais.settings.sql;
   }
   click=KNONE; /* digits and arrows are settings, not radio shortcuts */
  }
 }
 if(click==KF&&!ais.fault){record_enter();return record_service(KNONE);}
 if(cal_csv.active&&click!=KNONE&&click!=K0)cal_csv_stop();
 if(click==K1){cal_csv_stop();if(!leave_ais())return -1;return 0;}
 if(click==KSTAR&&!ais.fault){cal_csv_stop();rt_tmr_ais_calibration(&ais,&ais_io,!ais.cal.enabled);click=KNONE;}
 if(click==K0&&!ais.fault&&ais.cal.enabled){if(!cal_csv.active)cal_csv_start();}
 if(click==K0&&!ais.fault&&!ais.cal.enabled){
  if(ais.trace.armed)rt_ais_trace_arm(&ais.trace,false);
  else if(bsp_uart6_idle(&uart)){
   bool ok=(uart.ready&&uart.baud==115200u)||!bsp_uart6_init(&uart,&bsp_target_mmio,core_hz,115200u);
   rt_ais_trace_arm(&ais.trace,ok);ais.trace.error=!ok;
  }else ais.trace.error=true;
 }
 if(click==K2)rt_tmr_ais_mode(&ais,RT_AIS_CH1);
 if(click==K3)rt_tmr_ais_mode(&ais,RT_AIS_CH2);
 if(click==K4)rt_tmr_ais_mode(&ais,RT_AIS_ALTERNATE);
 if(click==K5&&!(ais.cal.enabled&&ais.cal.crc_mode))rt_tmr_ais_cycle_profile(&ais,&ais_io);
 if(click==K6&&!(ais.cal.enabled&&ais.cal.crc_mode)){rt_tmr_ais_bandwidth(&ais,&ais_io,!ais.wide_rf);gTriple.ais.wide=ais.wide_rf;}
 if(click==K7){if(ais.cal.enabled)rt_tmr_ais_cal_clear(&ais);else rt_tmr_ais_compare_clear(&ais);}
 if(click==K8){if(ais.cal.enabled){if(!ais.cal.crc_mode)ais.cal.table=!ais.cal.table;}else ais.compare=!ais.compare;}
 if(click==K9&&!ais.fault&&ais.cal.enabled){
  bool enable=!ais.cal.crc_mode;
  if(enable){rt_tmr_ais_profile(&ais,&ais_io,RT_AIS_DISC);rt_tmr_ais_bandwidth(&ais,&ais_io,true);}
  rt_ais_cal_crc_mode(&ais.cal,enable,&ais.settings.band[1]);
 }
 if(click==K9&&!ais.fault&&!ais.cal.enabled)rt_tmr_ais_baseline(&ais,&ais_io,!ais.baseline_enabled);
 if(ais.cal.enabled){
  if(click==KUP&&ais.cal.level>0)rt_tmr_ais_cal_level(&ais,ais.cal.level-1u);
  if(click==KDOWN&&ais.cal.level+1u<RT_AIS_CAL_LEVELS)rt_tmr_ais_cal_level(&ais,ais.cal.level+1u);
 }
 if(!ais.cal.enabled&&click==KUP&&ais_first)ais_first--;
 if(!ais.cal.enabled&&click==KDOWN){unsigned count=0;for(unsigned i=0;i<RT_NAV_CAP;i++)if(ais.store.records[i].mmsi)count++;if(ais_first+RT_AIS_VISIBLE_TARGETS<count)ais_first++;}
 if(ais.capture){
  uint16_t block[BSP_AIS_BLOCK];int n=bsp_panel_ais_read(block);
  if(n>0){
   uint32_t gaps=ais.gaps;
   uint32_t t=counter();
   rt_tmr_ais_block(&ais,block,BSP_AIS_BLOCK,loop.ms);
   if(ais.cal.enabled&&ais.cal.crc_mode&&!ais.cal.exporting){
    uint32_t elapsed=((t-counter())&0xffffffu)/(core_hz/1000000u);
    if(elapsed>ais.cal.crc.max_block_us)ais.cal.crc.max_block_us=elapsed;
    /* Leave room for LCD/UART/RF reads; budget adapts only down per run. */
    if(elapsed>3500u&&ais.cal.crc_budget>1u)ais.cal.crc_budget--;
   }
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
 /* One optional read of 0x65 every ~2ms, only with DMA headroom.
    The read takes ~0.16 ms by the existing bit-banged bus; bracket the
    observation with actual producer cursors. No ADC pause or IRQ wait. */
 if(ais.capture&&!ais.fault&&loop.ms-ais_noise_at>=2u){
  uint32_t before,after,consumed=ais.demod.samples;
  if(!bsp_panel_ais_position(consumed,&before)&&before-consumed<=BSP_AIS_BLOCK-32u){
   uint16_t raw;
   ais_noise_at=loop.ms;
   if(!bsp_rf_rx_read(&rf_bus,0x65,&raw)&&raw!=0xffffu&&
      !bsp_panel_ais_position(consumed,&after)&&after-before<=24u)
    rt_tmr_ais_noise_read(&ais,before+(after-before)/2u,(uint8_t)(raw&127u));
  }
 }
 if(ais.capture&&(!ais.rssi_valid||loop.ms-ais_rssi_at>=100u)){
  uint16_t raw;
  ais_rssi_at=loop.ms;
  if(!bsp_rf_rx_read(&rf_bus,0x67,&raw)&&raw!=0xffffu){ais.rssi=raw&511u;ais.rssi_valid=true;}
  else {ais.rssi_valid=false;ais.fault=true;ais.fault_code=7;ais_pause(0);ais.capture=false;}
 }
 if(ais.fault){if(radio.tuned)rt_tmr_radio_off(&radio);}
 if(gps_ok&&bsp_gps_poll(&gps,loop.ms))gps_ok=0;
 loop.raw=0;
 bool light=tr_loop_light(&loop,&gTriple,&runtime,EV_NONE,false)!=0;
 if(light!=lit){bsp_panel_light(light);lit=light;}
 if(lcd&&loop.ms-draw_at>=150u){draw_at=loop.ms;if(rt_tmr_ui_ais(&ui,&ais,ais_first))lcd=0;}
 if(lcd&&bsp_panel_service(loop.ms))lcd=0;
 if(ais.cal.enabled&&!ais.fault)cal_csv_service();else if(cal_csv.active)cal_csv_stop();
 if(ais.trace.armed&&!ais.fault)rt_ais_trace_drain(&ais.trace,ais_trace_write,&uart);
 (void)start;return 0;
}
#else
/* Called from the sample provider too. Only append ADC data and service
 * GPS/watchdog; never re-enter decoding, change UI scene or retune. */
static void ais_pump(void *ctx){
 (void)ctx;
 uint32_t u=update_time();
 /* Metric callbacks are much more frequent than peripheral deadlines.
    Bound hardware polling during decode without starving 3.33 ms ADC DMA. */
 if(ais.protected&&u-ais_pump_at<100u)return;
 ais_pump_at=u;tr_loop_clock(&loop,u);ais.now=loop.ms;
 #ifdef RT_AIS_UNIFIED
 if(!rt_time_qualified(&timesync)){
  unified_scan_phase_valid=false;if(ais.smart.watch_valid)rt_ais_smart_watch_reset(&ais.smart);
 }else if(ais.capture&&ais.smart.capture_valid&&(unified.ais||unified.mode==RT_RX_MODE_AIS)&&
          !ais.protected&&!ais.cancel&&!ais.incomplete)
  rt_ais_smart_watch(&ais.smart,ais.schedule.channel,(uint32_t)rt_time_slot(&timesync,timesync.mono,0));
 bool top_ptt=ptt_ok&&bsp_panel_ptt();
 if(rt_rx_unified_stop_due(&unified,u,top_ptt)){
  unified_deadline_cancel=!top_ptt;
  ais.cancel=true;return;
 }
 #endif
 if(ais.protected&&((uint32_t)timesync.raw-decode_start>=350000u)){
#if RT_ML_SPS==4
  if(!decode_timed_out&&ais.rescuing&&ais.rescue_timeout!=UINT32_MAX)ais.rescue_timeout++;
#endif
  ais.cancel=true;decode_timed_out=true;
 }
 if(ais.capture&&!ais.incomplete){
  uint16_t block[BSP_AIS_BLOCK];int n=bsp_panel_ais_read(block);
  if(n>0){
   ais_dma_retries=0;rt_tmr_ais_block(&ais,block,BSP_AIS_BLOCK,loop.ms);
#ifdef RT_AIS_UNIFIED
   /* Save the last proven prefix even if a later pump in protected
      decoding loses a block. Only foreground code credits the map. */
   if(mode2_scan_valid&&!ais.pressure&&ais.head==ais.samples&&
      ais.gaps==unified_scan_gaps&&ais.lost_samples==unified_scan_lost&&
      ais.overflow==unified_scan_overflow)scan_proof_head=ais.head;
#if TR_FEATURE_TELEMETRY
   if(ais_window.active)ais_window.samples+=BSP_AIS_BLOCK;
#endif
#endif
  }
  else if(n<0){ais.incomplete=true;ais_pause(0);ais.pressure=true;
   if(n==-1||++ais_dma_retries>=3){ais.fault=true;ais.fault_code=6;ais.capture=false;}}
  if(!ais.incomplete&&ais.settings.sql&&loop.ms-ais_noise_at>=2u){
   uint32_t before,after,consumed=ais.samples;uint16_t raw;
   if(!bsp_panel_ais_position(consumed,&before)&&before-consumed<=BSP_AIS_BLOCK-32u){
    ais_noise_at=loop.ms;
    if(!bsp_rf_rx_read(&rf_bus,0x65,&raw)&&raw!=0xffffu&&!bsp_panel_ais_position(consumed,&after)&&after-before<=24u)
     rt_tmr_ais_noise_read(&ais,before+(after-before)/2u,(uint8_t)(raw&127u));
   }
  }
 }
 /* During a protected calculation service only immutable TFT stripes
    and sample keyboard edges. Never enter a new UI scene or retune here. */
 if(ais.protected){
  if(lcd&&bsp_panel_service(loop.ms))lcd=0;
  uint16_t m=0;int e=bsp_panel_key_step(cycle_total,&m);
  if(e>0){
   TrKey k=rt_tmr_key(m);loop.key=loop.candidate=k;loop.key_since=loop.ms;
   key_good_us=u;key_valid=true;
   if(k!=mode_key&&k!=KNONE&&(ais_deferred_key==KNONE||k==K1||k==K2||k==K3||k==KEXIT
#ifdef RT_AIS_UNIFIED
     ||(unified.ais&&!passive_browse(k))
#endif
     )){ais_deferred_key=k;
#ifdef RT_AIS_UNIFIED
    if(!passive_browse(k))ais.cancel=true;
#else
    ais.cancel=true;
#endif
   }
   mode_key=k;
  }
 }
 #ifdef RT_AIS_UNIFIED
 if(unified.ais){
  uint32_t at=update_time();
  if(gps.stage_count>=BSP_GPS_STAGE_HIGH&&(int32_t)(unified.until-at)>500&&!bsp_panel_ptt())gps_service();
  gps_capture();
  at=update_time();
  bool settle=ais.schedule.phase==RT_AIS_SETTLE&&(int32_t)(ais_rf_ready_at-at)>500;
  if((settle||gps.stage_count>=BSP_GPS_STAGE_HIGH)&&
     (int32_t)(unified.until-at)>500&&!bsp_panel_ptt())gps_service();
 }else
 #endif
 if(gps_ok&&bsp_gps_poll(&gps,loop.ms)){gps_ok=0;ais.store.own.valid=false;}
 if(ais_led_hw&&bsp_panel_ais_led(rt_tmr_ais_led(&ais,loop.ms)))ais_led_hw=false;
}
/* Settings are the common controls and TFT menu. While this menu is
 * open, or while committing a shortcut, PA is inhibited and AIS DMA
 * paused; flash erase/program must never compete with sample capture. */
static void ais_settings_pause(void){
 rt_tmr_ais_leave(&ais,&ais_io);
 if(ais_led_hw)(void)bsp_panel_ais_led(0);
 ais_front_ready=false;ais_ui_priority=true;
}
static void ais_settings_resume(void){
 unsigned old_sql=ais.settings.sql,old_rx=ais.settings.rx_mode;
 #ifdef RT_AIS_UNIFIED
 if(old_rx!=gTriple.ais.rx_mode)rt_ais_smart_watch_reset(&ais.smart);
 #else
 if(old_rx!=gTriple.ais.rx_mode)rt_ais_smart_reset(&ais.smart);
 #endif
 ais.smart.active=false;AIS_PLAN_RESET();
 #ifdef RT_AIS_UNIFIED
 ui_ais_settings();
 #else
 rt_tmr_ais_settings(&ais,&gTriple.ais);
 #endif
 if(old_sql!=ais.settings.sql){ais.sql_ok=ais.sql_bad=ais.sql_skip=ais.sql_unknown=ais.crc_bad=0;}
 ais.range.down_to=RT_AIS_RANGE_AUTO;
 ais_front_ready=false;ais_ui_priority=true;ui.ais_drawn=false;
}
#ifdef RT_AIS_UNIFIED
/* Modes 1 and 2: incremental proof of delivered, contiguous samples. Never infer
   coverage from dwell time or from a planned switch. Reanchor after loss. */
static void scan_grid_update(uint32_t now){
 rt_rx_unified_scan_clock(&unified,now,timesync.mono,rt_time_scan_error(&timesync));
}
/* 0.5 ms edge allowance for sampling/timestamp granularity; not a phase
   uncertainty bound. The grid is a local timer minute, not AIS slot IDs. */
static void scan_capture_update(uint32_t now){
 if(unified.mode!=RT_RX_MODE_AIS&&!unified.ais){mode2_scan_valid=false;return;}
 bool phase=rt_time_qualified(&timesync);
 scan_grid_update(now);
 unsigned q=ais.schedule.channel;
 uint64_t raw=0,b=0;bool same_head=false;
 /* Credit the proven prefix before examining a later discontinuity.
    The half PAD belongs to planning; local physical evidence uses 0.5 ms. */
 if(mode2_scan_valid&&scan_proof_head){
  raw=rt_time_sample_raw(ais.smart.capture_us,scan_proof_head-1u,0);
  if(raw>timesync.raw)raw=timesync.raw;
  b=rt_time_at(&timesync,raw);same_head=scan_proof_head==ais.head;
  uint64_t first=mode2_scan_first?rt_rx_scan_capture_first(&unified,mode2_scan_start):mode2_scan_next;
  uint64_t end=rt_rx_scan_capture_end(&unified,b);
  if(end>first&&end-first<=64u){
   rt_rx_unified_scan_slots(&unified,now,q,first,(unsigned)(end-first));
   mode2_scan_next=end;mode2_scan_first=false;
  }
  scan_proof_head=0;
 }
 if(!ais.capture||!ais.smart.capture_valid||ais.head!=ais.samples||
    ais.incomplete||ais.fault||ais.pressure||
    ais.head<mode2_scan_head||ais.gaps!=unified_scan_gaps||
    ais.lost_samples!=unified_scan_lost||ais.overflow!=unified_scan_overflow){
  mode2_scan_valid=false;scan_proof_head=0;mode2_scan_head=ais.head;unified.age_run[q]=0;
  unified_scan_phase_valid=false;rt_ais_smart_watch_reset(&ais.smart);
  unified_scan_gaps=ais.gaps;unified_scan_lost=ais.lost_samples;unified_scan_overflow=ais.overflow;
  return;
 }
 if(!ais.head)return;
 /* Shared mode only needs a timestamp on initial acquisition or proven
    prefix; phase accounting in exclusive mode still uses fresh conversion. */
 if(mode2_scan_valid&&unified.mode!=RT_RX_MODE_AIS){mode2_scan_head=ais.head;return;}
 if(!same_head){
  raw=rt_time_sample_raw(ais.smart.capture_us,ais.head-1u,0);
  if(raw>timesync.raw)raw=timesync.raw;
  b=rt_time_at(&timesync,raw);
 }
 if(!mode2_scan_valid){
  mode2_scan_valid=true;mode2_scan_first=true;mode2_scan_start=b;scan_proof_head=ais.head;
  unified_scan_phase_valid=false;
 }
 mode2_scan_head=ais.head;
 if(unified.mode!=RT_RX_MODE_AIS)return;
 /* Prediction accounting uses its own phase anchor, not coverage cells. */
 if(!phase){unified_scan_phase_valid=false;if(ais.smart.watch_valid)rt_ais_smart_watch_reset(&ais.smart);}
 else if(!unified_scan_phase_valid||unified_scan_epoch!=timesync.epoch){
  rt_ais_smart_watch_reset(&ais.smart);unified_scan_phase_valid=true;
  unified_scan_epoch=timesync.epoch;unified_scan_error=rt_time_error(&timesync);
  mode2_watch_start=raw;unified_scan_drops=ais.fast_queue_drop;
 }else if(ais.cancel){rt_ais_smart_watch_reset(&ais.smart);}
 else if(!ais.pending&&!ais.protected&&ais.scan&&ais.fast_queue_drop==unified_scan_drops){
  uint32_t e=rt_time_error(&timesync);if(e<unified_scan_error)e=unified_scan_error;
  uint64_t d=rt_time_at(&timesync,rt_time_sample_raw(ais.smart.capture_us,ais.scan-1u,0));
  uint64_t start=rt_time_slot(&timesync,rt_time_at(&timesync,mode2_watch_start)+e,0)+1u;
  if(d>e&&b>e){uint64_t checked=rt_time_slot(&timesync,d-e,0),end=rt_time_slot(&timesync,b-e,0);
   if(checked>end)checked=end;
   if(checked>start)rt_ais_smart_watch_finish(&ais.smart,ais.schedule.channel,(uint32_t)start,(uint32_t)checked,loop.ms);}
 }else if(ais.fast_queue_drop!=unified_scan_drops){rt_ais_smart_watch_reset(&ais.smart);unified_scan_drops=ais.fast_queue_drop;}

}
#endif
static int __attribute__((unused)) ais_service(uint32_t start,TrKey click){
 (void)start;
 if(ais_deferred_key!=KNONE){click=ais_deferred_key;ais_deferred_key=KNONE;}
 ais.cancel=false;
 bool ui_key=click!=KNONE;
 if(ui_key){ais_ui_priority=true;ui.ais_drawn=false;}
 #ifdef RT_AIS_UNIFIED
 if(!runtime.keys.menu&&!ais_settings_open&&!ais_save_pause&&!runtime.keys.locked&&(click==K1||click==K3)){
  rescue_leave();if(!leave_ais())return -1;
  if(click==K3)set_rx_mode(RT_RX_MODE_TMR);
  runtime.key_release_required=true;return 0;
 }
 /* Same press/release, long press, repeat and lock rules as TMR.
  * A key observed in a decoder pump can already have been released. */
 TrKey control=loop.key==KNONE&&click!=KNONE?click:loop.key;
 unsigned old_status=status_open()?runtime.keys.submenu:0;int32_t old_status_value=runtime.keys.menu_value;
 TrEvent event=ais_save_pause?EV_NONE:tr_controls_tick(&runtime.keys,&gTriple,control,loop.ms);
 if(event==EV_AIR_START)return air_start()?0:-1;
 ais_page_event(event);
 if(event!=EV_NONE){ais_ui_priority=true;ui.ais_drawn=false;}
 if(status_open()&&ais_settings_open&&!ais_save_pause){
  status_deferred_save=true;ais_settings_open=false;ais_settings_resume();
 }
 if(old_status&&!status_open()&&status_deferred_save){status_deferred_save=false;ais_settings_pause();ais_settings_open=true;}
 if(runtime.keys.menu&&!status_open()&&!ais_settings_open&&!ais_save_pause){ais_settings_pause();ais_settings_open=true;}
 if(status_open()&&(ui_key||old_status!=runtime.keys.submenu||old_status_value!=runtime.keys.menu_value)){
  ais_ui_priority=false;draw_at=loop.ms-1000u;
 }else if(old_status&&!status_open()){ais_ui_priority=true;draw_at=loop.ms-150u;}
 if(ais_settings_open||ais_save_pause){
  if(ais_settings_open&&!runtime.keys.menu&&!ais_save_pause){nv_force=true;ais_save_pause=true;}
  service_nv(0,event);
  if(gps_ok&&bsp_gps_poll(&gps,loop.ms)){gps_ok=0;ais.store.own.valid=false;}
  loop.raw=0;bool light=tr_loop_light(&loop,&gTriple,&runtime,event,false)!=0;
  if(light!=lit){bsp_panel_light(light);lit=light;}
  if(ais_settings_open&&runtime.keys.menu&&lcd){
   tr_runtime_view(&runtime,&gTriple,loop.ms,0,&view);view.tx=-1;ui_observation();
   if(rt_tmr_ui_update(&ui,&view,radio.fault,false))lcd=0;
  }
  if(lcd&&bsp_panel_service(loop.ms))lcd=0;
  if(ais_save_pause&&!nv.writing&&!nv_force&&loop.key==KNONE){
   ais_settings_open=ais_save_pause=false;ais_settings_resume();
  }
  return 0;
 }
 #else
 if(!ais_settings_open&&!ais_save_pause&&click==KM){
  ais_settings_pause();ais_settings_open=true;ais.stats_page=false;
  tr_controls_init(&runtime.keys);runtime.keys.menu=TR_MENU_AIS;
  runtime.keys.held=loop.key;runtime.keys.fired=true;
  click=KNONE;
 }
 if(ais_settings_open||ais_save_pause){
  TrEvent event=EV_NONE;
  if(ais_settings_open&&runtime.keys.menu){
   event=tr_controls_tick(&runtime.keys,&gTriple,loop.key,loop.ms);
   if(event==EV_SAVE)ais_quick_dirty=false;
  }
  if(ais_settings_open&&!runtime.keys.menu&&!ais_save_pause){nv_force=true;ais_save_pause=true;}
  service_nv(0,event);
  if(gps_ok&&bsp_gps_poll(&gps,loop.ms)){gps_ok=0;ais.store.own.valid=false;}
  loop.raw=0;bool light=tr_loop_light(&loop,&gTriple,&runtime,event,false)!=0;
  if(light!=lit){bsp_panel_light(light);lit=light;}
  if(ais_settings_open&&runtime.keys.menu&&lcd){
   tr_runtime_view(&runtime,&gTriple,loop.ms,0,&view);view.tx=-1;ui_observation();
   if(rt_tmr_ui_update(&ui,&view,radio.fault,false))lcd=0;
  }
  if(lcd&&bsp_panel_service(loop.ms))lcd=0;
  if(ais_save_pause&&!nv.writing&&!nv_force&&loop.key==KNONE){
   ais_settings_open=ais_save_pause=ais_quick_dirty=false;
   tr_controls_init(&runtime.keys);ais_settings_resume();
  }
  return 0;
 }
 #ifdef RT_AIS_UNIFIED
 if(click==K1||click==K3){
  if(!leave_ais())return -1;
  if(click==K3)set_rx_mode(RT_RX_MODE_TMR);
  runtime.key_release_required=true;return 0;
 }
 #endif
 if(ais.stats_page){
  if(click==K6||click==KEXIT)ais.stats_page=false;
  else if(click==K1){if(!leave_ais())return -1;return 0;}
 }else{
  if(ais.page==2&&(click==KEXIT||click==K5||click==KF)){ais.page=1;click=KNONE;}
  if(click==K1||click==KEXIT){if(!leave_ais())return -1;return 0;}
  if(click==K6)ais.stats_page=true;
  if(click==KF){ais.page^=1;ais_first=0;ais.list_top=0;}
  if(ais.page==1&&click==K5&&ais.list_count){ais.page=2;ais.detail_mmsi=0;}
  if(!ais.page){
   unsigned prev=ais.scale;
   #ifdef RT_AIS_UNIFIED
   if(click==KUP&&ais.scale<RT_AIS_RANGE_AUTO)ais.scale++;
   if(click==KDOWN&&ais.scale)ais.scale--;
   #else
   if(click==K2&&ais.scale<RT_AIS_RANGE_AUTO)ais.scale++;
   if(click==K3&&ais.scale)ais.scale--;
   #endif
   if(prev!=ais.scale){gTriple.ais.range=ais.settings.range=ais.scale;ais_quick_dirty=true;ais_quick_at=loop.ms;}
  }else if(ais.page==1){ais_first=rt_tmr_ais_list_selection(ais.list_count,ais_first);if(click==KUP&&ais_first)ais_first--;if(click==KDOWN&&ais_first+1<ais.list_count)ais_first++;}
  #ifndef RT_AIS_UNIFIED
  if(click==K4){
   gTriple.ais.rx_mode=ais.settings.rx_mode=(uint8_t)((ais.settings.rx_mode+1u)%3u);
   rt_ais_smart_reset(&ais.smart);AIS_PLAN_RESET();
   rt_tmr_ais_mode(&ais,ais.settings.rx_mode==TR_AIS_RX_A?RT_AIS_CH1:ais.settings.rx_mode==TR_AIS_RX_B?RT_AIS_CH2:RT_AIS_ALTERNATE);
   ais_quick_dirty=true;ais_quick_at=loop.ms;
  }
  #endif
 }
 if(ais_quick_dirty&&loop.key==KNONE&&!ais.pending&&!ais.protected&&loop.ms-ais_quick_at>=700u){
  ais_settings_pause();ais_save_pause=true;nv_force=true;return 0;
 }
 #endif
 #ifdef RT_AIS_UNIFIED
 scan_capture_update(update_time());
 #endif
 ais_pump(0);
 if(!ais_ui_priority&&!ais.fault&&!ais.incomplete){
  uint32_t t=update_time();decode_start=(uint32_t)timesync.raw;decode_timed_out=false;progress(3);
  rt_tmr_ais_work(&ais,loop.ms);uint32_t elapsed=update_time()-t;progress(2);
  if(elapsed>ais.decode_max_us)ais.decode_max_us=elapsed;
  if(decode_timed_out){if(ais.decode_abort!=UINT32_MAX)ais.decode_abort++;ais_pause(0);ais.incomplete=true;ais.pressure=true;}
  if(!stack_ok()){progress(5);ais.fault=true;ais.fault_code=8;return -1;}
 }
 #ifdef RT_AIS_UNIFIED
 scan_capture_update(update_time());
 #endif
 if(ais.incomplete){ais.incomplete=false;rt_tmr_ais_gap(&ais);
  if(!ais.fault){ais.capture=ais_capture(0);ais.last_block_ms=loop.ms;
   if(!ais.capture){ais.fault=true;ais.fault_code=6;}}
 }
 tr_loop_clock(&loop,update_time());
 #ifdef RT_AIS_UNIFIED
 scan_capture_update(update_time());
 if(!ais.pending&&!ais.protected&&!ais.cancel)rt_ais_monitor_tick(&ais.store,loop.ms);
 #endif
 /* Finish initial blank + chart before starting the continuous receiver.
    If the LCD itself has failed, keep RF functionality independent. */
 if(!ais_front_ready){unsigned pending=0;if(lcd)bsp_panel_metrics(0,0,&pending);
  ais_front_ready=!lcd||(ui.ais_drawn&&!pending);}
 if(ais_front_ready){
  uint32_t t=update_time();
  #ifdef RT_AIS_UNIFIED
  if(ais.schedule.phase==RT_AIS_SETTLE&&(int32_t)(t-ais_rf_ready_at)>=0)timing_ais_ready(t);
  if(ais.schedule.phase!=RT_AIS_SETTLE||(int32_t)(t-ais_rf_ready_at)>=0)
  rt_tmr_ais_smart_step_coverage(&ais,&ais_io,AIS_PLAN_PTR,loop.ms,t,&unified);
  #else
  rt_tmr_ais_smart_step(&ais,&ais_io,AIS_PLAN_PTR,loop.ms,t);
  #endif
 }
 if(!ais.fault&&loop.ms-ais_recovery_at>=60000u)ais_recovery_count=0;
 if(ais.fault&&ais_adc&&!radio.fault&&ais.fault_code>=4&&ais.fault_code<=6&&ais_recovery_count<3){
  ais_recovery_count++;ais_recovery_at=loop.ms;progress(4);rt_tmr_ais_leave(&ais,&ais_io);
  rt_tmr_radio_off(&radio);ais.fault=false;ais.fault_code=0;ais.tune_ok=ais.tune_error=false;
  ais_dma_retries=0;rt_tmr_ais_gap(&ais);rt_ais_smart_reset(&ais.smart);AIS_PLAN_RESET();
  #ifdef RT_AIS_UNIFIED
  ui_ais_settings();
  #else
  rt_tmr_ais_settings(&ais,&gTriple.ais);
  #endif
  progress(2);
 }
 if(ais.fault){if(radio.tuned)rt_tmr_radio_off(&radio);if(ais_led_hw)(void)bsp_panel_ais_led(0);}
 else if(ais_led_hw&&bsp_panel_ais_led(rt_tmr_ais_led(&ais,loop.ms)))ais_led_hw=false;
 loop.raw=0;bool light=tr_loop_light(&loop,&gTriple,&runtime,
 #ifdef RT_AIS_UNIFIED
 event,
 #else
 EV_NONE,
 #endif
 false)!=0;
 #ifdef RT_AIS_UNIFIED
 if(ais.page==3)light=true;
 #endif
 if(light!=lit){bsp_panel_light(light);lit=light;}
 ui_observation();
 ais_pump(0);
 if(lcd&&(ais_ui_priority||!ais_front_ready||loop.ms-draw_at>=( 
#ifdef RT_AIS_UNIFIED
  status_open()?1000u:
#endif
  150u))){draw_at=loop.ms;
 #ifdef RT_AIS_UNIFIED
 tr_runtime_view(&runtime,&gTriple,loop.ms,0,&view);view.tx=view.rx=-1;ui_observation();
 #endif
 #ifdef RT_AIS_UNIFIED
 if(status_open()){
  rt_status_mark(&status,update_time(),status_rf_state());
  if(rt_tmr_ui_update(&ui,&view,radio.fault,false))lcd=0;
 }else
 #endif
 #ifdef RT_AIS_UNIFIED
 if(gps_map_render())lcd=0;
 #else
 if(rt_tmr_ui_ais(&ui,&ais,ais_first))lcd=0;
 #endif
  if(ais.page<=2&&!ais.stats_page){
  #ifdef RT_AIS_UNIFIED
   if(runtime.keys.ais_view&&!status_open()){ais_first=ui.ais_selection_index;ais_selected_mmsi=ui.ais_selection_mmsi;}
  #else
   ais_first=rt_tmr_ais_list_selection(ais.list_count,ais_first);
  #endif
  }}
 ais_pump(0);
 if(lcd&&bsp_panel_service(loop.ms))lcd=0;
 if(ais_ui_priority){
  unsigned pending=0;if(lcd)bsp_panel_metrics(0,0,&pending);
  if(!lcd||(ui.ais_drawn&&!pending))ais_ui_priority=false;
 }
 ais_pump(0);
#ifdef RT_AIS_UNIFIED
 if(settle_free_pending[1]){
  if(!ais.fault)rt_settle_free(&ui.settle_free[1],update_time(),ais_rf_ready_at);
  settle_free_pending[1]=false;
 }
#endif
 return 0;
}
#endif
#ifdef RT_AIS_UNIFIED
/* Release is a hardware transaction, not a change of page. Never permit
   PA until both ADC1 and the saved voice registers have been restored. */
static bool unified_release(bool urgent){
 settle_free_pending[1]=false;
 bool accepted=ais.fast_ok+ais.fast_rescued!=unified_frames_at;
 uint32_t at=update_time();
 bool whole=at-unified_capture_at>=RT_RX_AIS_SLOT_US;
 if(unified_lease.slot_in_us)whole=whole&&at-unified.started>=unified_lease.slot_in_us+RT_RX_AIS_SLOT_US;
 if(ais.capture&&(accepted||whole))rt_rx_unified_visit(&unified,at);
 /* Coverage uses the independent monotonic grid and contiguous delivered
    ADC samples. CRC and phase are not required to prove RF observation. */
 bool phase=rt_time_qualified(&timesync);
 scan_capture_update(at);
 if(ais.capture&&ais.smart.capture_valid&&ais.head&&ais.head==ais.samples&&
    !ais.incomplete&&!ais.fault&&!ais.pressure&&ais.gaps==unified_scan_gaps&&
    ais.lost_samples==unified_scan_lost&&ais.overflow==unified_scan_overflow){
  uint64_t end_raw=rt_time_sample_raw(ais.smart.capture_us,ais.head-1u,0);
  if(end_raw>timesync.raw)end_raw=timesync.raw;
  uint64_t b=rt_time_at(&timesync,end_raw);
  /* A missed MMSI remains phase-dependent and requires fully decoded
     samples in the same qualified epoch, not just timer coverage. */
  if(phase&&unified_scan_phase_valid&&unified_scan_epoch==timesync.epoch&&
     !urgent&&!ais.cancel&&!ais.pending&&!ais.protected&&!ais.fast_early_done&&ais.scan&&ais.fast_queue_drop==unified_scan_drops){
   uint32_t e=rt_time_error(&timesync);if(e<unified_scan_error)e=unified_scan_error;
   uint64_t a=rt_time_at(&timesync,rt_time_sample_raw(ais.smart.capture_us,0,0))+e;
   uint64_t d=rt_time_at(&timesync,rt_time_sample_raw(ais.smart.capture_us,ais.scan-1u,0));
   if(b>e&&d>e){uint64_t first=rt_time_slot(&timesync,a,0)+1u,end=rt_time_slot(&timesync,b-e,0);
    uint64_t checked=rt_time_slot(&timesync,d-e,0);if(checked>end)checked=end;
    if(checked>first)rt_ais_smart_watch_finish(&ais.smart,unified.channel,(uint32_t)first,(uint32_t)checked,loop.ms);}
  }
 }
 bool interrupted=rt_tmr_ais_busy(&ais)||ais.cancel||ais.incomplete;
 if(unified_lease.predicted)rt_rx_prediction(&unified,ais.fast_early_done,
  ais.capture&&whole&&!urgent&&!interrupted&&!ais.fault);
 if(interrupted&&ais.gaps!=UINT32_MAX)ais.gaps++;
 rt_tmr_ais_leave(&ais,&ais_io);
 ais.smart.capture_valid=false;
 uint32_t restore_deadline=update_time()+RT_RX_RESTORE_US;
 status_mark(update_time(),RT_STATUS_SWITCH);
 rt_tmr_radio_quiet(&radio);
 bool acquired=ais_adc;
 int adcerr=bsp_panel_ais_release_until(update_time,restore_deadline);
 if(!adcerr&&!acquired)adcerr=bsp_panel_adc_init_until(update_time,restore_deadline);
 ais_adc=false;adc=adcerr==0;
 adc_pending=adc_sample_valid=false;adc_value=65535;
 if(adc)battery_hw=bsp_panel_battery_init()==0;
 if(!adc||!battery_hw)rt_battery_invalidate(&battery);
 /* Start the side-key conversion before RF register restoration, so
    the ADC work overlaps it. Never admit TX from an old ADC value. */
 if(adc){
  adc_begin_us=update_time();unsigned side;
  int e=bsp_panel_adc_step(cycle_total,&side);
  if(e<0){adc=0;adcerr=-1;}else adc_pending=e==0;
 }
 int rferr=bsp_rf_ais_end(&rf_bus,&ais_rf);
 rt_rx_unified_end(&unified,urgent);
 if(ais_led_hw)(void)bsp_panel_ais_led(0);
 if(rferr||adcerr||radio.fault){
  unified_fault=true;transmitter.inhibited=true;return false;
 }
 rt_rx_unified_switch_sample(&unified,RT_RX_SW_AIS_BACK,update_time()-at);
 if(unified_fault)ais_recovery_at=loop.ms;
 transmitter.inhibited=false;
 return true;
}
static bool unified_acquire(uint32_t now,const RtAisLease*lease){
 unsigned channel=lease->channel;
 uint32_t back=rt_rx_unified_restore_cost(&unified);if(back<RT_RX_RESTORE_US)back=RT_RX_RESTORE_US;
 if(!(lease->chase?rt_rx_unified_start_chase(&unified,now,lease->hard_us,channel,back):
      rt_rx_unified_start_zone(&unified,now,lease->hard_us,channel,back,lease->priority>=RT_MONITOR_NEAR)))return true;
 status_mark(update_time(),RT_STATUS_SWITCH);
 if(lease->soft)rt_rx_count(&unified.soft_grants);
 unified_lease=*lease;rt_rx_unified_finish(&unified,now,lease->normal_us);
 ais.fast_stop_on_valid=!lease->soft&&!lease->continuous;ais.fast_stop_predicted=lease->predicted;ais.fast_stop_slot=lease->slot;ais.fast_stop_mmsi=lease->mmsi;
 unified_scan_phase_valid=false;unified_capture_at=now;unified_frames_at=ais.fast_ok+ais.fast_rescued;
 transmitter.inhibited=true;rt_tmr_radio_quiet(&radio);
 if(radio.fault||bsp_rf_ais_begin(&rf_bus,&ais_rf)){
  ais.fault=true;ais.fault_code=1;unified_fault=true;return unified_release(true);
 }
 if(!ais_led_hw)ais_led_hw=bsp_panel_ais_led_init()==0;
 ui_ais_settings();
 ais.settings.sql=0; /* Combined scheduler: AUTO, no noise accumulation gate. */
 rt_tmr_ais_mode(&ais,channel?RT_AIS_CH2:RT_AIS_CH1);
 ais.fault=false;ais.fault_code=0;ais.cancel=false;
 ais.tune_ok=ais.tune_error=false;ais.incomplete=false;
 ais.pump=ais_pump;ais_pump_at=0;ais_noise_at=loop.ms;
 ais_dma_retries=0;ais_front_ready=true;unified_ready_marked=false;
 /* Start RF first, then prepare the ADC during the full post-VCO settle.
    Record the actual RF completion before the ADC transaction. */
 /* The preceding quiet and ais_begin verified PA/link/gate off. Consume
    this one-shot only in the first synchronous tune; never cache RF state. */
 radio.prequiet_once=true;
 rt_tmr_ais_step(&ais,&ais_io,loop.ms);
 tr_loop_clock(&loop,update_time());
 rt_tmr_ais_step(&ais,&ais_io,loop.ms);
 radio.prequiet_once=false;
 if(ais.fault){unified_fault=true;return unified_release(true);}
 if(bsp_panel_ais_acquire_until(core_hz,bus_hz()*2u,update_time,ais_rf_ready_at)){
  ais.fault=true;ais.fault_code=4;unified_fault=true;return unified_release(true);
 }
 ais_adc=true;adc=0;adc_pending=adc_sample_valid=false;
 /* Release was qualified before the lease; keep that qualification,
    but never count an unobserved hold or unqualified idle interval. */
 if(!alarm_key.armed||alarm_key.held)alarm_key=(RtAlarmKey){0};
 if(bsp_panel_ais_prepare_until(update_time,ais_rf_ready_at)){
  ais.fault=true;ais.fault_code=4;unified_fault=true;return unified_release(true);
 }
 return true;
}
static bool unified_operator_busy(void){
 return (runtime.keys.menu&&!status_open())||runtime.keys.station_control||runtime.keys.edit||
  runtime.keys.channel_open||runtime.keys.channel_list||runtime.keys.channel_delete||
  runtime.keys.menu_edit||runtime.keys.engineering_warning||runtime.monitor>=0||
  runtime.rx.phase==TR_ACTIVE||runtime.rx.phase==TR_MONITOR||runtime.rx.phase==TR_ZERO||
  runtime.rx.tone_wait||loop.key!=KNONE||nv.writing||nv_force;
}
static bool unified_offer(uint32_t now,uint8_t raw){
 unsigned mask=0,valid=0;bool ordered=true;
 uint32_t per=rt_rx_unified_voice_cost(&unified,gTriple.settle_ms,gTriple.window_ms);
 for(unsigned i=0;i<TR_COUNT;i++){
  const TrSlot*s=&gTriple.slot[i];
  if(s->rx_enabled&&tr_rx_frequency_valid(s->profile[s->mode].rx_hz)){
   mask|=1u<<i;if(!s->sql)ordered=false;if(runtime.rx.window_valid[i])valid|=1u<<i;
  }
 }
 bool exclusive=raw||transmitter.dirty||runtime.tx.phase!=TX_RX||gTriple.tx_owner>=0||
   runtime.monitor>=0||runtime.rx.phase==TR_ACTIVE||runtime.rx.phase==TR_MONITOR||runtime.rx.phase==TR_ZERO||
   runtime.rx.tone_wait;
 scan_grid_update(now);
 rt_rx_unified_observe(&unified,now,(uint8_t)mask,(uint8_t)valid,runtime.rx.window_last,exclusive);
 /* Only a completed/abandoned voice visit can yield RF. Fresh physical
    release is mandatory (raw can be zero while a PTT gate is disarmed). */
 if(!unified_fault&&loop.ms-ais_recovery_at>=60000u)ais_recovery_count=0;
 if(unified_fault&&ais.fault_code>=4&&ais.fault_code<=6&&ais_recovery_count<3&&
    !radio.fault&&!transmitter.fault&&adc&&loop.ms-ais_recovery_at>=1000u){
  ais_recovery_count++;ais_recovery_at=loop.ms;unified_fault=false;
 }
 if(exclusive||unified_operator_busy()||runtime.rx.slot>=0||unified_fault||radio.fault||transmitter.fault||
    !adc||!ptt_ok||bsp_panel_ptt()||!adc_sample_valid||now-adc_sample_us>5000u||
    rt_tmr_ptt(0,adc_value)!=0||!ptt_inputs.main.armed||!ptt_inputs.side.armed||
    core_hz!=150000000u||(gTriple.diag_mode!=TR_DIAG_OFF&&gTriple.diag_mode!=TR_DIAG_WINDOWS))return true;
 /* Ordinary zones protect the 300 ms VRS target, with an approved
    bounded exception only for important appointments. The side-key ADC
    must return within the corresponding total RF budget. */
 uint32_t back=rt_rx_unified_restore_cost(&unified);if(back<RT_RX_RESTORE_US)back=RT_RX_RESTORE_US;
 uint32_t budget=rt_rx_unified_zone_budget(&unified,now,per,back,gTriple.cursor,ordered,false);
 uint32_t priority=rt_rx_unified_zone_budget(&unified,now,per,back,gTriple.cursor,ordered,true);
 bool partial=unified.served!=unified.enabled;
 if(partial&&ordered)budget=rt_rx_unified_chase_budget(&unified,now,per,back,gTriple.cursor,ordered);
 if(budget<RT_RX_MIN_AIS_US&&priority<RT_RX_MIN_AIS_US)return true;
 RtAisLease lease;
 uint32_t lead=rt_rx_unified_lead(&unified,gTriple.settle_ms);
 if(!rt_ais_zone_lease(&ais,loop.ms,now,budget,priority,lead,per,back,
                        rt_rx_unified_oldest(&unified,now),&unified,&lease))return true;
 if(lease.priority&&rt_time_qualified(&timesync))lead+=rt_time_error(&timesync)+RT_RX_ALIGN_MARGIN_US;
 if(ordered&&rt_ais_zone_wait_voice(&unified,&lease,lead,per))return true;
 if(partial){if(!rt_ais_zone_chase_due(&unified,&lease,lead,per))return true;lease.chase=true;}
 uint32_t after=update_time();tr_loop_clock(&loop,after);
 uint32_t work=after-now;
 /* Keep the absolute planned slot/finish, never move it later with CPU work. */
 if(work>=lease.normal_us||work>=lease.hard_us||
    (lease.slot_in_us&&(lease.slot_in_us<=work||lease.slot_in_us-work<lead)))return true;
 if(bsp_panel_ptt()||after-adc_sample_us>5000u)return true;
 /* Charge planner execution to the original appointment; don't slide
    its absolute slot or deadlines, even for an exactly 60 ms budget. */
 return unified_acquire(now,&lease);
}
static int unified_ais_tick(void){
 uint32_t t=update_time();tr_loop_clock(&loop,t);
 bool urgent_key=loop.key!=KNONE&&!passive_browse(loop.key);
 if(rt_rx_unified_stop_due(&unified,t,bsp_panel_ptt())||urgent_key)return unified_release(bsp_panel_ptt()||urgent_key)?0:-1;
 unified_deadline_cancel=false;ais.cancel=false;ais_pump(0);
 scan_capture_update(update_time());
 if(!ais.cancel&&!ais.fault&&!ais.incomplete){
  decode_start=(uint32_t)timesync.raw;decode_timed_out=false;progress(3);
  rt_tmr_ais_work_shared(&ais,loop.ms);progress(2);
  uint32_t elapsed=update_time()-t;if(elapsed>ais.decode_max_us)ais.decode_max_us=elapsed;
#ifndef RT_AIS_MONO
  if(elapsed>ais.fast_max_us)ais.fast_max_us=elapsed;
  ais.fast_work_us+=elapsed;
#endif
  if(ais.cancel&&ais.decode_abort!=UINT32_MAX)ais.decode_abort++;
 }
 t=update_time();tr_loop_clock(&loop,t);
 scan_capture_update(t);
 if(!stack_ok()){transmitter.inhibited=true;return -1;}
 if(ais.fault){unified_fault=true;return unified_release(true)?0:-1;}
 if(ais.cancel||ais.incomplete||rt_rx_unified_stop_due(&unified,t,bsp_panel_ptt()))
  return unified_release((ais.cancel&&!unified_deadline_cancel)||ais.incomplete||bsp_panel_ptt())?0:-1;
 if(ais.fast_early_done)return unified_release(false)?0:-1;
 bool busy=rt_tmr_ais_busy(&ais)||ais.scan!=ais.head;
 bool accepted=ais.fast_ok+ais.fast_rescued!=unified_frames_at;
 if(unified_lease.soft||unified_lease.continuous)accepted=false; /* do not close before the soft forecast */
 /* A CRC-valid packet in the last local discovery cell may release
    the RF before the planned trailing PAD/guard, but never before
    ADC evidence covers that cell. Important phase leases keep their
    original full protection and cannot use this shortcut. */
 if(!busy&&!unified_lease.priority&&unified_lease.scan_end_slot&&ais.fast_last_valid&&
    ais.fast_last_stamped&&ais.fast_ok+ais.fast_rescued!=unified_frames_at&&
    ais.capture&&ais.smart.capture_valid&&ais.head&&ais.head==ais.samples&&
    !ais.incomplete&&!ais.pressure&&ais.gaps==unified_scan_gaps&&
    ais.lost_samples==unified_scan_lost&&ais.overflow==unified_scan_overflow){
  uint64_t packet=rt_time_at(&timesync,rt_time_sample_raw(ais.smart.capture_us,ais.fast_last_start,ais.fast_last_frac));
  uint64_t raw_end=rt_time_sample_raw(ais.smart.capture_us,ais.head-1u,0);
  if(raw_end>timesync.raw)raw_end=timesync.raw;
  uint64_t end=rt_time_at(&timesync,raw_end);
  if(end>RT_SCAN_EDGE_US&&rt_rx_scan_tail_ready(unified_lease.scan_end_slot,
     rt_rx_clock_slot(packet,0),rt_rx_clock_slot(end-RT_SCAN_EDGE_US,0)))accepted=true;
 }
 if(accepted&&unified_lease.predicted){
  /* Never close on a frame from before the appointment. */
  accepted=ais.fast_early_done; /* exact slot AND expected MMSI, when known */
 }
 if(ais.capture&&rt_rx_unified_done(&unified,t,busy,accepted))return unified_release(false)?0:-1;
 /* ADC/DMA are already armed. With a qualified clock, wait until the
    earliest plausible boundary of the next whole slot. */
 if(ais.schedule.phase==RT_AIS_SETTLE){
  if(settle_free_pending[1]){
   rt_settle_free(&ui.settle_free[1],t,ais_rf_ready_at);
   settle_free_pending[1]=false;
  }
  if((int32_t)(t-ais_rf_ready_at)<0)return 0;
  if(!unified_ready_marked){timing_ais_ready(t);rt_rx_unified_captured(&unified,t);rt_ais_smart_ready(&ais.smart,ais.schedule.channel,t);unified_ready_marked=true;}
  if(unified_lease.slot_in_us&&!rt_time_qualified(&timesync)){
   if(unified_lease.predicted)rt_rx_prediction(&unified,false,false);
   unified_lease.slot_in_us=0;unified_lease.predicted=ais.fast_stop_predicted=false;
  }
  RtRxCaptureGate gate=rt_rx_unified_capture_gate(t,ais_rf_ready_at,unified.started,
   unified_lease.slot_in_us,unified_lease.slot_in_us?rt_time_error(&timesync):0);
  if(gate==RT_RX_MISSED_SLOT)return unified_release(false)?0:-1;
  if(gate!=RT_RX_CAPTURE)return 0;
 }
 rt_tmr_ais_step(&ais,&ais_io,loop.ms);
 if(ais.fault){unified_fault=true;return unified_release(true)?0:-1;}
 /* No display analysis while the MLSE scratch union is protected. */
 if(lcd&&bsp_panel_service(loop.ms))lcd=0;
 return 0;
}
#endif
int bsp_target_service(void){
 if(!ready||!stack_ok()||rf_gates()||bsp_watchdog_reload(&bsp_target_mmio)){if(ready){progress(5);tx.stop(tx.ctx);}return -1;}
 #ifdef RT_AIS_UNIFIED
 progress((unified.ais||ais_mode)?2u:1u);
 #else
 progress(ais_mode?2u:1u);
 #endif
 uint32_t start=update_time();tr_loop_clock(&loop,start);
 #ifdef RT_AIS_UNIFIED
 status_mark(start,status_rf_state());
 if(air_active&&air.state==AIR_CAPTURE){air_poll();return 0;}
 gps_capture();
 #endif
 #ifndef RT_AIS_LIVE
 if(ais_mode&&ais.record.enabled&&(ais.record.state==RT_REC_CAPTURE||ais.record.state==RT_REC_SEARCH)){record_poll();return 0;}
 #endif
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
#if TR_FEATURE_TELEMETRY
  if(runtime.rx.windows_diag&&start-key_error_log_us>=100000u){
   tr_wd_event(&runtime.rx.wd,start,255,46);key_error_log_us=start;
  }
#endif
 }
 bool key_changed=loop.key!=logged_key;
 if(key_changed){
#if TR_FEATURE_TELEMETRY
  if(runtime.rx.windows_diag){
   if(logged_key!=KNONE)tr_wd_event(&runtime.rx.wd,start,(uint8_t)logged_key,45);
   if(loop.key!=KNONE)tr_wd_event(&runtime.rx.wd,start,(uint8_t)loop.key,44);
  }
#endif
  logged_key=loop.key;
 }
 /* Mode keys are top-level shortcuts, never override menu/editor or TX.
    Mode 2 intentionally uses the legacy exclusive AIS service. */
 TrKey click=loop.key!=mode_key?loop.key:KNONE;mode_key=loop.key;
 #ifdef RT_AIS_UNIFIED
 if(air_active)return air_service(click);
 if(ais_mode){
  /* Continuous exclusive reception may not retune for many seconds. */
#if TR_FEATURE_TELEMETRY
  if(ais_window.active&&start-ais_window.us>=1000000u){
   rt_log_finish(&ais_window,&ais,&runtime.rx.wd,start,16u);
   rt_log_start(&ais_window,&ais,start);
  }
  rt_tmr_telemetry(&telemetry,&uart,&runtime.rx.wd,gTriple.ais_log,
                   tr_uart_baud(gTriple.baud_index),core_hz);
#endif
  return ais_service(start,click);
 }
 if(unified.ais){
  if(click!=KNONE&&passive_browse(click)){
   if(ais_deferred_key==KNONE)ais_deferred_key=click;
   click=KNONE;
  }
  bool urgent_key=(click!=KNONE&&!passive_browse(click))||
     (loop.key!=KNONE&&!passive_browse(loop.key))||
     (ais_deferred_key!=KNONE&&!passive_browse(ais_deferred_key));
  if(urgent_key||rt_rx_unified_stop_due(&unified,start,bsp_panel_ptt())){
   if(!unified_release(urgent_key||bsp_panel_ptt()))return -1;
  }else return unified_ais_tick();
 }
 if(ais_deferred_key!=KNONE){
  if(click==KNONE||!passive_browse(ais_deferred_key))click=ais_deferred_key;
  ais_deferred_key=KNONE;
 }
 uint8_t raw=sample_ptt(false);
 bool alarm_event=rt_alarm_tick(&alarm_key,adc_value,adc&&adc_sample_valid&&update_time()-adc_sample_us<=5000u,loop.ms);
 if(alarm_event&&!raw&&!bsp_panel_ptt()&&!transmitter.dirty&&runtime.tx.phase==TX_RX&&
    !runtime.keys.menu&&!runtime.keys.station_control&&!runtime.keys.edit&&
    !runtime.keys.channel_open&&!runtime.keys.channel_list&&!runtime.keys.channel_delete){
  rescue_toggle();draw_at=loop.ms-100u;
 }
 if(raw||bsp_panel_ptt())rt_survival_leave(&ais.survival);
 if(!raw&&!bsp_panel_ptt()&&!transmitter.dirty&&runtime.tx.phase==TX_RX&&
    !runtime.keys.menu&&!runtime.keys.station_control&&!runtime.keys.edit&&!runtime.keys.locked&&
    !runtime.keys.channel_open&&!runtime.keys.channel_list&&!runtime.keys.channel_delete){
  if(click==K2&&adc&&adc_sample_valid&&rt_tmr_ptt(0,adc_value)==0){
   rescue_leave();enter_ais();return ais_service(start,KNONE);
  }
  if(click==K1||click==K3){
   rescue_leave();set_rx_mode(click==K1?RT_RX_MODE_SHARED:RT_RX_MODE_TMR);
   if(click==K3)runtime.keys.ais_view=false;
   runtime.key_release_required=true;draw_at=loop.ms-100u;
  }
 }
 TrKey control_key=loop.key==KNONE&&click!=KNONE?click:loop.key;
 #else
 if(ais_mode)return ais_service(start,click);
 uint8_t raw=sample_ptt(false);
 if(click==K1&&!raw&&!bsp_panel_ptt()&&!transmitter.dirty&&runtime.tx.phase==TX_RX&&
    !runtime.keys.menu&&!runtime.keys.station_control&&!runtime.keys.edit&&!runtime.keys.locked&&!runtime.keys.channel_open&&!runtime.keys.channel_list&&!runtime.keys.channel_delete){
  enter_ais();return ais_service(start,KNONE);
 }
 TrKey control_key=loop.key;
 #endif
 start=update_time();tr_loop_clock(&loop,start);
 ptt_trace(start,raw);
 bool tx_available=cal.valid&&(ptt_ok||adc)&&!transmitter.fault&&!radio.fault;
 loop.raw=raw;
 TrRxPhase phase=runtime.rx.phase;
 #ifdef RT_AIS_UNIFIED
 uint32_t settle_since=runtime.rx.since;int settle_slot=runtime.rx.slot;
 #endif
 uint32_t tunes=radio.tunes;
 #ifdef RT_AIS_UNIFIED
 runtime.rx.shared_auto=unified.mode==RT_RX_MODE_SHARED;
 if(runtime.rx.shared_auto&&runtime.rx.slot<0){unified_voice_at=start;unified_voice_timing=true;}
 #endif
 TrEvent event=tr_runtime_tick_tx(&runtime,&gTriple,&rx,&tx,start,loop.ms,control_key,raw,false); /* TX admission belongs to the independent PTT gate */
 #ifdef RT_AIS_UNIFIED
 if(event==EV_AIR_START)return air_start()?0:-1;
 ais_page_event(event);
 /* Preview on the ordinary voice receiver only. EXIT cancels back to
    saved gain; AIS/AIR paths returned before reaching this block. */
 if(!raw&&!bsp_panel_ptt()&&!transmitter.dirty&&runtime.tx.phase==TX_RX){
  unsigned gain=gTriple.rx_dac_gain;
  if(runtime.keys.menu==TR_MENU_SQL&&runtime.keys.submenu==TR_SQL_MENU_DAC&&runtime.keys.menu_edit)
   gain=(unsigned)runtime.keys.menu_value;
  (void)rt_tmr_radio_gain(&radio,gain);
 }
 #endif
 uint32_t after=update_time();
 /* Shared scheduler's tune API is synchronous. Its settle origin must be
    after actual hardware writes, not before them. */
 if(runtime.rx.phase==TR_SETTLE&&(phase!=TR_SETTLE||radio.tunes!=tunes)){
  runtime.rx.since=after;
#ifdef RT_AIS_UNIFIED
  settle_free_pending[0]=true;
#endif
 }
#ifdef RT_AIS_UNIFIED
 if(phase==TR_SETTLE&&runtime.rx.slot==settle_slot&&radio.tunes==tunes&&
    (runtime.rx.phase==TR_PROBE||runtime.rx.phase==TR_MONITOR||runtime.rx.phase==TR_ZERO||runtime.rx.phase==TR_ACTIVE)){
  uint32_t d=start-settle_since;if(d>ui.settle_max_us)ui.settle_max_us=d;
 }
 status_mark(after,status_rf_state());
#endif
 #ifdef RT_AIS_UNIFIED
 if(unified_voice_timing&&runtime.rx.shared_auto){
  if(runtime.rx.phase==TR_ACTIVE||runtime.rx.phase==TR_ZERO||runtime.rx.phase==TR_MONITOR||raw)unified_voice_timing=false;
  else if(runtime.rx.slot<0){uint32_t dur=after-unified_voice_at;
   if(!runtime.rx.shared_confirm&&dur>=10000u&&dur<=100000u){
    /* Track typical completed visit, allowing gradual recovery from a cold tune. */
    uint32_t old=unified.voice_visit_us;unified.voice_visit_us=dur>old?dur:(7u*old+dur+7u)/8u;
   }
   unified_voice_timing=false;
  }
 }
 #endif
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
#ifdef RT_AIS_UNIFIED
 status_mark(update_time(),status_rf_state());
#endif
 ptt_trace(update_time(),raw);
 if(transmitter.fault)return -1;
 if(lcd&&rt_tmr_ui_tx_status(&ui,transmitter.active))lcd=0;
 service_nv(raw,event);
 poll_battery(raw);
#ifdef RT_AIS_UNIFIED
 gps_voice_window();
#else
 if(gps_ok){e=bsp_gps_poll(&gps,loop.ms);if(e){gps_ok=0;
#ifdef RT_AIS_LIVE
 ais.store.own.valid=false;
#endif
 }}
#endif
 bool light=tr_loop_light(&loop,&gTriple,&runtime,event,transmitter.active)!=0;
 #ifdef RT_AIS_UNIFIED
 if(ais.page==3||alarm_event)light=true;
 if(ais.survival.mode==RT_SURV_WATCH){
  bool alarm=false;
  for(unsigned i=0;i<RT_NAV_CAP;i++)if(ais.store.records[i].emergency&&loop.ms-ais.store.records[i].last_rx_ms<=RT_TARGET_AGE_MS){alarm=true;break;}
  RtSurvPolicy p=rt_survival_policy(&ais.survival,loop.ms,loop.key!=KNONE||event!=EV_NONE||runtime.rx.phase==TR_ACTIVE,alarm,rt_fix_valid(&ais.store.own)&&loop.ms-ais.store.own.ms<=RT_FIX_AGE_MS);
  light=ais.page==3||!p.display_sleep; /* GPS retains continuous RX; no new transmissions. */
 }
 #endif
 if(light!=lit){bsp_panel_light(light);lit=light;}
 if(lcd&&(key_changed||event!=EV_NONE||loop.ms-draw_at>=(
#ifdef RT_AIS_UNIFIED
 status_open()?1000u:
#endif
 100u)||(transmitter.active&&ui.scene>=11))){
  draw_at=loop.ms;tr_runtime_view(&runtime,&gTriple,loop.ms,0,&view);
  #ifdef RT_AIS_UNIFIED
  if(unified.mode==RT_RX_MODE_SHARED&&!view.menu)view.syl=false;
  #endif
  ui_observation();
#ifdef RT_AIS_UNIFIED
  if(status_open())rt_status_mark(&status,update_time(),status_rf_state());
#endif
  /* Render the actual PA state, not the requested TX transition. */
  view.tx=transmitter.active&&transmitter.owner<3u?(int8_t)transmitter.owner:-1;
  /* Native TFT marks the common conversion as provisional (~dBm). */
  #ifdef RT_AIS_UNIFIED
  if(runtime.keys.ais_view&&!view.menu&&!raw&&!transmitter.dirty&&runtime.tx.phase==TX_RX){
   if(gps_map_render())lcd=0;
   if(ais.page<=2&&!ais.stats_page){ais_first=ui.ais_selection_index;ais_selected_mmsi=ui.ais_selection_mmsi;}
  }else
  #endif
  if(rt_tmr_ui_update(&ui,&view,radio.fault,tx_available))lcd=0;
 }
 /* Bound TFT work in voice mode: advance several ready FSM steps without
    waiting for SPI/DMA, then return to PTT and RF service. AIS keeps its
    existing polling budget. */
 if(lcd){
  uint32_t lcd_start=update_time();
  for(unsigned i=0;i<16u;i++){
   if(bsp_panel_service(loop.ms)){lcd=0;break;}
   if(update_time()-lcd_start>=40u)break;
  }
 }
#if TR_FEATURE_TELEMETRY
 bool windows_enabled=gTriple.diag_mode==TR_DIAG_WINDOWS;
 #ifdef RT_AIS_UNIFIED
 windows_enabled|=gTriple.ais_log;
 #endif
 rt_tmr_telemetry(&telemetry,&uart,&runtime.rx.wd,windows_enabled,
                  tr_uart_baud(gTriple.baud_index),core_hz);
#endif
 #ifdef RT_AIS_UNIFIED
 /* Apply menu changes only with ADC in voice ownership and no decode. */
 if(ais.settings.rx_mode!=tr_ais_rx_normalize(gTriple.ais.rx_mode)){rt_ais_smart_watch_reset(&ais.smart);rt_rx_unified_scan_select(&unified,tr_ais_rx_normalize(gTriple.ais.rx_mode),update_time());}
 /* Combined mode uses automatic PHY admission; the saved AIS SQL is
    still used in exclusive mode. Do not clear the live counters per lease. */
 ais.settings.sql=0;
 ais.settings.gain=gTriple.ais.gain;
 ais.settings.rx_mode=(uint8_t)tr_ais_rx_normalize(gTriple.ais.rx_mode);ais.settings.range=gTriple.ais.range;
 if(ais_default_range!=gTriple.ais.range){ais_default_range=gTriple.ais.range;ais.scale=gTriple.ais.range;}
 if(unified.mode==RT_RX_MODE_SHARED&&!raw&&!transmitter.active&&!transmitter.dirty&&
    loop.ms-ais.store.monitor_at>=20u&&!bsp_panel_ptt()){
  uint32_t t=update_time();bool admissible=true;
  if(runtime.rx.phase==TR_SETTLE){
   unsigned guard=runtime.rx.shared_auto?gTriple.settle_ms:gTriple.syl?gTriple.syl_settle_ms:gTriple.settle_ms;
   uint32_t budget=monitor_work_max_us>1000u?monitor_work_max_us:1000u;
   /* Conservative initial estimate plus existing 500 us margin. Recheck
      the measured maximum, never extend the RF guard. Outside SETTLE
      keep the original bounded service so contact priorities cannot starve. */
   int32_t left=(int32_t)(runtime.rx.since+1000u*guard-t);
   admissible=left>0&&(uint32_t)left>budget+500u;
  }
  if(admissible){
   rt_ais_monitor_tick(&ais.store,loop.ms);
   uint32_t elapsed=update_time()-t;
   if(elapsed>monitor_work_max_us)monitor_work_max_us=elapsed;
  }
 }
 after=update_time();tr_loop_clock(&loop,after);
 if(settle_free_pending[0]){
  if(runtime.rx.phase==TR_SETTLE){
   unsigned guard=runtime.rx.shared_auto?gTriple.settle_ms:gTriple.syl?gTriple.syl_settle_ms:gTriple.settle_ms;
   rt_settle_free(&ui.settle_free[0],after,runtime.rx.since+1000u*guard);
  }
  settle_free_pending[0]=false;
 }
 if(!unified_offer(after,raw))return -1;
 #endif
 return 0;
}


