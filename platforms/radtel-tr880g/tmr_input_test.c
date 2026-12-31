/* End-to-end shared runtime and V3 menu regression, not just key lookup. */
#include "tmr_input.h"
#include "../../triple/loop.h"
#include "../../triple/plans.h"
#include "../../triple/menu.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef struct {TrState state;TrRuntime rt;TrLoop loop;RtTmrPttGate gate;RtTmrPttInputs inputs;uint32_t us;unsigned starts,stops,tunes;bool on;uint32_t tuned_hz;TrMod tuned_mod;bool air_signal,muted;uint8_t air_noise;} Fixture;
static void mute(void *c,bool b){((Fixture *)c)->muted=b;}
static bool tune(void *c,uint32_t hz,TrMod m){Fixture *f=c;f->tuned_hz=hz;f->tuned_mod=m;f->tunes++;return true;}
static bool sample(void *c,TrProbeSample *p){
 Fixture *f=c;
 /* AM signal in the S3..S5 discrimination band, or closed noise. */
 *p=f->air_signal&&f->tuned_hz==121500000u&&f->tuned_mod==TR_AM?
  (TrProbeSample){.rssi=120,.noise=f->air_noise?f->air_noise:59,.glitch=25}:(TrProbeSample){.rssi=100,.noise=100,.glitch=100};return true;
}
static bool start(void *c,unsigned owner,TrPower power){Fixture *f=c;(void)power;assert(owner<3);f->starts++;f->on=true;return true;}
static bool active(void *c){return ((Fixture *)c)->on;}
static void stop(void *c){Fixture *f=c;if(f->on)f->stops++;f->on=false;}
static void init(Fixture *f){
 memset(f,0,sizeof *f);tr_init(&f->state);assert(tr_install_builtin_plans(&f->state));
 assert(tr_channel_select(&f->state,16));tr_runtime_init(&f->rt);tr_loop_init(&f->loop,0);
}
static void tick(Fixture *f,TrKey key,uint8_t physical,bool available,bool old_inhibit,unsigned count){
 TrRxIO rx={.ctx=f,.mute=mute,.tune=tune,.sample=sample};
 TrTxIO tx={.ctx=f,.start=start,.active=active,.stop=stop};
 for(unsigned i=0;i<count;i++){
  f->us+=5000;tr_loop_clock(&f->loop,f->us);
  uint8_t raw=rt_tmr_ptt_gate(&f->gate,physical,available,f->us);
  if(tr_loop_keys_due(&f->loop,f->us))tr_loop_key(&f->loop,key,raw);
  (void)tr_runtime_tick_tx(&f->rt,&f->state,&rx,&tx,f->us,f->loop.ms,f->loop.key,raw,old_inhibit);
 }
}
static void press(Fixture *f,TrKey k,uint8_t raw,bool available){tick(f,k,raw,available,false,12);tick(f,KNONE,raw,available,false,12);}
static void menu_test(uint8_t raw,bool available){
 Fixture f;init(&f);
 tick(&f,KNONE,raw,available,false,20);
 assert(f.rt.tx.phase==TX_RX&&f.tunes>0);
 unsigned slot=f.state.selected;press(&f,KDOWN,raw,available);assert(f.state.selected==(slot+1)%3);
 TrPower power=f.state.power;press(&f,K6,raw,available);assert(f.state.power==(TrPower)((power+1)%3));
 tick(&f,KM,raw,available,false,150);tick(&f,KNONE,raw,available,false,12);
 assert(f.rt.keys.menu==TR_MENU_CHANNELS);
 #ifdef RT_AIS_UNIFIED
 press(&f,KUP,raw,available);assert(f.rt.keys.menu==TR_MENU_EXPERIMENTAL);
 press(&f,KM,raw,available);press(&f,KDOWN,raw,available);assert(f.rt.keys.menu==TR_MENU_UART);
 #else
 press(&f,KUP,raw,available);assert(f.rt.keys.menu==TR_MENU_UART);
 #endif
 press(&f,KM,raw,available);assert(f.rt.keys.submenu==1);
 #ifdef RT_AIS_UNIFIED
 press(&f,KDOWN,raw,available);assert(f.rt.keys.submenu==2);
 #endif
 press(&f,KM,raw,available);assert(f.rt.keys.menu_edit);
 press(&f,KUP,raw,available);
#if TR_FEATURE_LEGACY
 /* Legacy menu also has its original LEGACY diagnostic mode. */
 press(&f,KUP,raw,available);
#endif
 press(&f,KM,raw,available);
 assert(f.state.diag_mode==TR_DIAG_WINDOWS&&!f.rt.keys.menu_edit);
 assert(!f.starts);
}
static void sql_menu_test(void){
 Fixture f;init(&f);f.state.slot[2].sql=5;tick(&f,KNONE,0,true,false,20);
 tick(&f,KM,0,true,false,150);tick(&f,KNONE,0,true,false,12);
 press(&f,KDOWN,0,true);
 #ifndef RT_AIS_UNIFIED
 press(&f,KDOWN,0,true);
 #endif
 assert(f.rt.keys.menu==TR_MENU_SQL);
 press(&f,KM,0,true);assert(f.rt.keys.submenu==TR_SQL_MENU_LEVEL&&!f.rt.keys.menu_edit);
 press(&f,KM,0,true);press(&f,KUP,0,true);press(&f,KM,0,true);
 assert(f.state.sql_level==4&&!f.rt.keys.menu_edit&&f.state.slot[2].sql==5);
 press(&f,KDOWN,0,true);assert(f.rt.keys.submenu==TR_SQL_MENU_MODE);
 press(&f,KM,0,true);press(&f,KUP,0,true);assert(!f.state.syl&&f.rt.keys.menu_value==1);
 press(&f,KEXIT,0,true);assert(!f.state.syl&&!f.rt.keys.menu_edit);
 press(&f,KM,0,true);press(&f,KUP,0,true);press(&f,KM,0,true);
 assert(f.state.syl&&f.state.sql_level==4&&f.state.slot[2].sql==5&&!f.rt.keys.menu_edit);
 #ifdef RT_AIS_UNIFIED
 press(&f,KDOWN,0,true);assert(f.rt.keys.submenu==TR_SQL_MENU_DAC&&f.state.rx_dac_gain==8);
 press(&f,KM,0,true);assert(f.rt.keys.menu_value==8);
 for(unsigned i=0;i<20;i++)press(&f,KUP,0,true);
 assert(f.rt.keys.menu_value==15&&f.state.rx_dac_gain==8);
 press(&f,KEXIT,0,true);assert(!f.rt.keys.menu_edit&&f.state.rx_dac_gain==8);
 press(&f,KM,0,true);for(unsigned i=0;i<20;i++)press(&f,KDOWN,0,true);
 assert(f.rt.keys.menu_value==0);press(&f,KM,0,true);assert(f.state.rx_dac_gain==0);
 press(&f,KDOWN,0,true);assert(f.rt.keys.submenu==TR_SQL_MENU_LEVEL);
 press(&f,KUP,0,true);assert(f.rt.keys.submenu==TR_SQL_MENU_DAC);
 #else
 press(&f,KDOWN,0,true);assert(f.rt.keys.submenu==TR_SQL_MENU_LEVEL);
 press(&f,KUP,0,true);assert(f.rt.keys.submenu==TR_SQL_MENU_MODE);
 #endif
 press(&f,KEXIT,0,true);press(&f,KEXIT,0,true);assert(!f.rt.keys.menu);
 #ifdef RT_AIS_UNIFIED
 press(&f,K8,0,true);assert(f.state.syl);
 tr_controls_rx_mode(&f.rt.keys,3);
#endif
 press(&f,K8,0,true);assert(!f.state.syl);
 puts("PASS: real SQL LEVEL/MODE menu, staged edits, cancellation, wrap, per-VRS SQL and K8 shortcut");
}
static void channel_name_test(void){
 Fixture f;init(&f);tick(&f,KNONE,0,true,false,20);
 tick(&f,KM,0,true,false,150);tick(&f,KNONE,0,true,false,12);
 assert(f.rt.keys.menu==TR_MENU_CHANNELS);
 press(&f,KM,0,true);assert(f.rt.keys.submenu==1);
 press(&f,KM,0,true);assert(f.rt.keys.channel_open);
 TrChannelEditor *e=&f.rt.keys.channel_editor;
 assert(e->item==0);press(&f,KM,0,true);assert(e->stage==1);
 for(unsigned i=0;i<TR_USER_NAME_MAX;i++)press(&f,(TrKey)(K0+i+1),0,true);
 assert(e->pos==TR_USER_NAME_MAX-1&&e->field[TR_USER_NAME_MAX]==0);
 press(&f,K9,0,true);
 assert(e->pos==TR_USER_NAME_MAX-1&&e->field[TR_USER_NAME_MAX-1]=='9');
 press(&f,KUP,0,true);assert(e->pos==TR_USER_NAME_MAX-2);
 press(&f,KDOWN,0,true);assert(e->pos==TR_USER_NAME_MAX-1);
 press(&f,KDOWN,0,true);assert(!e->pos);
 tick(&f,KM,0,true,false,150);tick(&f,KNONE,0,true,false,12);
 assert(!e->stage&&strlen(e->draft.name)==TR_USER_NAME_MAX);
 press(&f,KUP,0,true);assert(e->item==7);
 press(&f,KM,0,true);assert(e->stage==1);
 press(&f,KM,0,true);assert(!f.rt.keys.channel_open&&f.state.user_count==1);
 assert(f.state.slot[f.state.selected].mode==TR_MEMORY&&strlen(f.state.users[0].name)==TR_USER_NAME_MAX);
 assert(!strcmp(f.state.users[0].name,e->draft.name));
 /* Frequency entry still has all eight digits, independent of name width. */
 tr_ce_begin(e,156800000,TR_FMN);e->item=1;tr_ce_open(e);
 const char *digits="14562500";for(unsigned i=0;i<8;i++)tr_ce_digit(e,digits[i]-'0');
 assert(e->pos==7&&strlen(e->field)==8);tr_ce_m(e);
 assert(e->draft.rx_hz==145625000&&e->draft.tx_hz==145625000);
 puts("PASS: real keypad name limit, cursor wrap, save and independent eight-digit frequency");
}
static void direct_long_test(void){
 for(unsigned mode=TR_MARINE;mode<=TR_MEMORY;mode++){
  Fixture f;init(&f);
  if(mode==TR_MEMORY){
   TrUserChannel u={.name="TEST01",.rx_hz=145600000,.tx_hz=145600000,.mod=TR_FMN};
   assert(tr_user_save(&f.state,0,&u));
  }else if(mode==TR_DIRECT)assert(tr_direct_commit(&f.state,145620000));
  else f.state.slot[0].mode=(TrMode)mode;
  tick(&f,KNONE,0,true,false,20);
  tick(&f,K5,0,true,false,150);tick(&f,KNONE,0,true,false,12);
  assert(f.rt.keys.edit==2&&!f.rt.keys.n&&f.state.slot[0].mode==mode);
  const char *digits="14562500";
  for(unsigned i=0;i<8;i++)press(&f,(TrKey)(digits[i]-'0'),0,true);
  press(&f,KM,0,true);
  assert(!f.rt.keys.edit&&f.state.slot[0].mode==TR_DIRECT);
  assert(f.state.slot[0].profile[TR_DIRECT].rx_hz==145625000u);
 }
 puts("PASS: long K5 direct frequency input and commit from every bank, including memory");
}
/* Actual 1 ms RF acquisition, including the AM evidence windows, through
 * the runtime and debounced keyboard. The existing PTT tests use 5 ms. */
static void air_step(Fixture *f,TrKey key){
 TrRxIO rx={.ctx=f,.mute=mute,.tune=tune,.sample=sample};
 TrTxIO tx={.ctx=f,.start=start,.active=active,.stop=stop};
 f->us+=1000;tr_loop_clock(&f->loop,f->us);
 if(tr_loop_keys_due(&f->loop,f->us))tr_loop_key(&f->loop,key,0);
 (void)tr_runtime_tick_tx(&f->rt,&f->state,&rx,&tx,f->us,f->loop.ms,f->loop.key,0,false);
}
static void air_ticks(Fixture *f,TrKey key,unsigned count,bool enabled,bool *b_open){
 for(unsigned i=0;i<count;i++){
  air_step(f,key);
  assert(f->state.selected==1&&f->state.slot[2].mode==TR_AVIA&&f->state.slot[2].sql==5);
  assert(f->state.slot[2].rx_enabled==enabled&&!f->rt.q[2].open);
  if(!enabled)assert(f->rt.rx.slot!=2);
  TrDisplayView v;tr_runtime_view(&f->rt,&f->state,f->loop.ms,0,&v);
  assert(v.rx!=2&&v.row[2].enabled==enabled&&v.row[2].sql_level==5);
  if(v.rx==1&&!f->muted)*b_open=true;
 }
}
static void duplicate_air_test(void){
 for(unsigned signal=0;signal<2;signal++)for(unsigned enabled=0;enabled<2;enabled++){
  Fixture f;init(&f);f.state.selected=1;f.state.slot[2].mode=TR_AVIA;f.state.slot[2].sql=5;
  f.state.slot[2].rx_enabled=enabled!=0;f.air_signal=signal!=0;
  bool b_open=false;air_ticks(&f,KNONE,500,enabled,&b_open);
  air_ticks(&f,K5,60,enabled,&b_open);air_ticks(&f,KNONE,60,enabled,&b_open);
  assert(f.state.slot[1].mode==TR_RIVER);
  air_ticks(&f,K5,60,enabled,&b_open);air_ticks(&f,KNONE,500,enabled,&b_open);
  assert(f.state.slot[1].mode==TR_AVIA&&f.state.slot[1].sql==3);
  assert(f.state.slot[1].profile[TR_AVIA].rx_hz==f.state.slot[2].profile[TR_AVIA].rx_hz);
  assert(b_open==(signal!=0));
 }
 puts("PASS: B bank changes to AIR01; C AIR01 S5 remains closed/disabled; B S3 opens only with qualifying signal");
}
/* A real qualifying burst followed by sustained RF which passes S3 but
 * not S5. Both VRS have AIR01, and only C's own samples can open C.
 * Feed short time-local bursts on C visits to exercise the exact scheduler
 * ownership and AM retention path, not synthetic q[].open assignments. */
static void air_hold_test(void){
 for(unsigned syl=0;syl<2;syl++){
  Fixture f;init(&f);f.state.syl=syl!=0;f.state.selected=1;
  f.state.slot[2].mode=TR_AVIA;f.state.slot[2].sql=5;
  bool b_open=false;air_ticks(&f,KNONE,500,true,&b_open);
  air_ticks(&f,K5,60,true,&b_open);air_ticks(&f,KNONE,60,true,&b_open);
  air_ticks(&f,K5,60,true,&b_open);air_ticks(&f,KNONE,60,true,&b_open);
  assert(f.state.slot[1].mode==TR_AVIA&&f.state.slot[1].sql==3&&!f.rt.q[2].open);
  f.air_noise=48; /* d > 0 even at S5 */
  for(unsigned i=0;i<1000&&!f.rt.q[2].open;i++){
   f.air_signal=f.rt.rx.slot==2;air_step(&f,KNONE);
  }
  assert(f.rt.rx.slot==2&&f.rt.q[2].open&&!f.muted);
  f.air_signal=true;
  /* Good AM must still hold indefinitely. A short below-threshold gap
   * shorter than the existing hang time must not release the receiver. */
  for(unsigned i=0;i<350;i++){air_step(&f,KNONE);assert(f.rt.q[2].open&&!f.muted);}
  f.air_noise=59;
  for(unsigned i=0;i<100;i++){air_step(&f,KNONE);assert(f.rt.q[2].open);}
  f.air_noise=48;
  for(unsigned i=0;i<350;i++){air_step(&f,KNONE);assert(f.rt.q[2].open);if(i>=2*f.state.window_ms)assert(!f.rt.q[2].hang);}
  f.air_noise=59; /* constant noise / marginal carrier: S3 passes, S5 fails */
  unsigned waited=0;
  while(f.rt.q[2].open&&waited<500){air_step(&f,KNONE);waited++;}
  assert(!f.rt.q[2].open&&waited<=f.state.auto_hang_ms+2*f.state.window_ms+5u);
  air_ticks(&f,KNONE,1000,true,&b_open);assert(b_open&&f.rt.rx.slot==1&&f.rt.q[1].open&&!f.muted);
  assert(f.state.slot[2].sql==5&&f.state.slot[1].sql==3);
 }
 puts("PASS: duplicate AIR01; brief S5 burst releases on persistent S5-invalid/S3-valid noise in AUTO and SYL fallback; good AM and short fades hold");
}
static void tick_side(Fixture *f,bool main,bool main_ok,uint8_t side,bool side_ok,unsigned adc,unsigned count){
 TrRxIO rx={.ctx=f,.mute=mute,.tune=tune,.sample=sample};
 TrTxIO tx={.ctx=f,.start=start,.active=active,.stop=stop};
 for(unsigned i=0;i<count;i++){
  f->us+=5000;tr_loop_clock(&f->loop,f->us);
  uint8_t raw=rt_tmr_ptt_inputs(&f->inputs,main,main_ok,rt_tmr_ptt_hold(&f->inputs,side,adc,side_ok),side_ok,f->us);
  (void)tr_runtime_tick_tx(&f->rt,&f->state,&rx,&tx,f->us,f->loop.ms,KNONE,raw,false);
 }
}
static void tick_inputs(Fixture *f,bool main,bool main_ok,uint8_t side,bool side_ok,unsigned count){
 tick_side(f,main,main_ok,side,side_ok,65535u,count);
}
static void third_ptt_hold(void){
 Fixture f;init(&f);
 f.state.slot[2].mode=TR_MARINE;f.state.slot[2].profile[TR_MARINE]=f.state.slot[0].profile[TR_MARINE];
 tick_side(&f,false,true,0,true,4095,12);
 /* A low, unknown voltage must not be a new press, even when armed. */
 tick_side(&f,false,true,0xff,true,1250,10);assert(!f.starts);
 tick_side(&f,false,true,0,true,4095,12);
 tick_side(&f,false,true,4,true,1310,12);assert(f.starts==1&&f.on&&f.rt.tx.phase==TX_ACTIVE);
 tick_side(&f,false,true,0xff,true,1200,12);assert(f.starts==1&&f.on);
 tick_side(&f,false,true,0,true,4095,1);assert(!f.on&&f.stops==1);
 tick_side(&f,false,true,0xff,true,1299,12);assert(f.starts==1);
 /* Invalid combinations, explicit ALARM and lost freshness always abort. */
 for(unsigned i=0;i<3;i++){
  unsigned starts=f.starts;tick_side(&f,false,true,0,true,4095,12);
  tick_side(&f,false,true,4,true,1310,12);assert(f.starts==starts+1&&f.on);
  tick_side(&f,false,true,0xff,i!=2,i==0?1080:i==1?2990:1250,1);
  assert(!f.on&&f.stops==f.starts);
  tick_side(&f,false,true,4,true,1310,12);assert(f.starts==starts+1);
 }
 puts("PASS: C hold hysteresis; no fresh activation from invalid raw; release/ALARM/stale abort");
}
static void independent_ptt(void){
 Fixture f;init(&f);
 tick_inputs(&f,false,true,0xff,false,12);
 tick_inputs(&f,true,true,0xff,false,12);assert(f.starts==1&&f.on);
 tick_inputs(&f,true,true,0xff,true,12);assert(f.starts==1&&f.on);
 tick_inputs(&f,false,true,0xff,false,12);assert(!f.on&&f.stops==1);
 /* Recovery of ADC with a held side button must not start TX. */
 tick_inputs(&f,false,true,2,true,30);assert(f.starts==1);
 tick_inputs(&f,false,true,0,true,12);
 /* Slot 1 is explicitly configured for this test. */
 f.state.slot[1].mode=TR_MARINE;f.state.slot[1].profile[TR_MARINE]=f.state.slot[0].profile[TR_MARINE];
 tick_inputs(&f,false,true,2,true,12);assert(f.starts==2&&f.on);
 tick_inputs(&f,false,true,0xff,false,1);assert(!f.on&&f.stops==2);
 tick_inputs(&f,false,true,2,true,30);assert(f.starts==2);
 tick_inputs(&f,false,true,0,true,12);
 tick_inputs(&f,true,true,0,true,12);assert(f.starts==3&&f.on);
 tick_inputs(&f,false,true,0,true,12);assert(!f.on);
 puts("PASS: PB6 TX independent of missing/stale/invalid side ADC; side fault stops only side TX");
}
static void fast_rekey(void){
 for(unsigned side=0;side<=1;side++){
  for(unsigned release_ticks=1;release_ticks<=40;release_ticks++){
   Fixture f;init(&f);
   f.state.slot[1].mode=TR_MARINE;f.state.slot[1].profile[TR_MARINE]=f.state.slot[0].profile[TR_MARINE];
   tick_inputs(&f,false,true,0,true,12);
   for(unsigned rep=0;rep<4;rep++){
    unsigned before=f.starts;
    tick_inputs(&f,!side,true,side?2:0,true,12);
    assert(f.starts==before+1&&f.on&&f.rt.tx.phase==TX_ACTIVE);
    tick_inputs(&f,false,true,0,true,release_ticks);
    assert(!f.on);
   }
  }
 }
 puts("PASS: 320 rapid TX cycles, main and side PTT, 5..200 ms release gaps");
}
static void light_duration_test(void){
 TrState s;TrRuntime r;TrLoop l;TrControls c;
 tr_init(&s);tr_runtime_init(&r);tr_loop_init(&l,0u);tr_controls_init(&c);
 assert(s.light_time==120u);
 s.signal_light=false;
 l.ms=119999u;assert(tr_loop_light(&l,&s,&r,EV_NONE,false)==8u);
 l.ms=120000u;assert(!tr_loop_light(&l,&s,&r,EV_NONE,false));
 c.menu=TR_MENU_DISPLAY;c.submenu=2u;
 uint32_t t=0;
 #define PRESS(k) do{tr_controls_tick(&c,&s,(k),t);tr_controls_tick(&c,&s,(k),t+50u);tr_controls_tick(&c,&s,KNONE,t+51u);t+=60u;}while(0)
 PRESS(KM);assert(c.menu_edit&&c.menu_value==120);
 for(unsigned i=0;i<36u;i++){PRESS(KUP);}
 assert(c.menu_value==300);PRESS(KUP);assert(c.menu_value==5);PRESS(KDOWN);assert(c.menu_value==300);
 PRESS(KM);assert(s.light_time==300u&&!c.menu_edit);
 #undef PRESS
 l.ms=299999u;assert(tr_loop_light(&l,&s,&r,EV_NONE,false)==8u);
 l.ms=300000u;assert(!tr_loop_light(&l,&s,&r,EV_NONE,false));
 puts("PASS: backlight default 120 s, menu 5..300 s, actual timer endpoints");
}
static void ais_menu_test(void){
#if TR_FEATURE_AIS
 Fixture f;init(&f);tick(&f,KNONE,0,true,false,20);
 tick(&f,KM,0,true,false,150);tick(&f,KNONE,0,true,false,12);
 press(&f,KUP,0,true);press(&f,KUP,0,true);assert(f.rt.keys.menu==TR_MENU_AIS);
 press(&f,KM,0,true);assert(f.rt.keys.submenu==TR_AIS_MENU_BAND);
 press(&f,KM,0,true);press(&f,KDOWN,0,true);press(&f,KM,0,true);assert(!f.state.ais.wide);
 press(&f,KDOWN,0,true);press(&f,KM,0,true);press(&f,KDOWN,0,true);press(&f,KM,0,true);
 assert(f.state.ais.band[0].noise_limit==54);
 press(&f,KDOWN,0,true);press(&f,KM,0,true);press(&f,KUP,0,true);press(&f,KM,0,true);assert(f.state.ais.band[0].filter);
 press(&f,KDOWN,0,true);press(&f,KM,0,true);press(&f,KDOWN,0,true);press(&f,KEXIT,0,true);assert(f.state.ais.band[0].tap[0]==-208);
 press(&f,KM,0,true);press(&f,KDOWN,0,true);press(&f,KM,0,true);assert(f.state.ais.band[0].tap[0]==-209);
 puts("PASS: AIS root, RF band, threshold, signed coefficients, cancel and commit");
#endif
}
#ifdef RT_AIS_UNIFIED
static TrEvent ui_click(TrControls*c,TrState*s,TrKey k,uint32_t*t){
 tr_controls_tick(c,s,k,*t+=100);return tr_controls_tick(c,s,KNONE,*t+=60);
}
static void unified_key_events(void){
 TrState s;tr_init(&s);assert(tr_install_builtin_plans(&s));TrControls c;tr_controls_init(&c);uint32_t t=0;
 assert(ui_click(&c,&s,K0,&t)==EV_AIS_VIEW&&c.ais_view);
 TrPower initial=s.power;
 for(unsigned step=1;step<=3;step++){
  assert(ui_click(&c,&s,K6,&t)==EV_POWER&&c.ais_view);
  assert(s.power==(TrPower)((initial+step)%3));
 }
 assert(ui_click(&c,&s,KUP,&t)==EV_AIS_UP);
 assert(ui_click(&c,&s,KDOWN,&t)==EV_AIS_DOWN);
 assert(ui_click(&c,&s,K7,&t)==EV_AIS_ZOOM_IN);
 assert(ui_click(&c,&s,K9,&t)==EV_AIS_ZOOM_OUT);
 assert(ui_click(&c,&s,K8,&t)==EV_AIS_ORIENTATION);
 tr_controls_tick(&c,&s,K8,t+=100);assert(tr_controls_tick(&c,&s,K8,t+=601)==EV_NONE);
 assert(tr_controls_tick(&c,&s,KNONE,t+=10)==EV_NONE);
 tr_controls_tick(&c,&s,K5,t+=100);assert(tr_controls_tick(&c,&s,K5,t+=601)==EV_AIS_MOB);assert(tr_controls_tick(&c,&s,KNONE,t+=10)==EV_NONE);
 tr_controls_tick(&c,&s,K4,t+=100);assert(tr_controls_tick(&c,&s,K4,t+=601)==EV_SURVIVAL);assert(tr_controls_tick(&c,&s,KNONE,t+=10)==EV_NONE);
 tr_controls_tick(&c,&s,KSTAR,t+=100);assert(tr_controls_tick(&c,&s,KSTAR,t+=601)==EV_AIS_MOB_CLEAR);assert(tr_controls_tick(&c,&s,KNONE,t+=10)==EV_NONE);
 assert(ui_click(&c,&s,KM,&t)==EV_AIS_INFO);
 assert(ui_click(&c,&s,KEXIT,&t)==EV_AIS_BACK&&c.ais_view);
 assert(ui_click(&c,&s,KF,&t)==EV_NONE);
 assert(tr_controls_tick(&c,&s,KNONE,t+=351)==EV_AIS_PAGE);
 assert(ui_click(&c,&s,KF,&t)==EV_NONE);
 assert(ui_click(&c,&s,KF,&t)==EV_LIGHT);
 assert(ui_click(&c,&s,K0,&t)==EV_AIS_VIEW&&!c.ais_view);
 tr_controls_tick(&c,&s,K0,t+=100);assert(tr_controls_tick(&c,&s,K0,t+=601)==EV_MON_ON);
 assert(tr_controls_tick(&c,&s,KNONE,t+=10)==EV_MON_OFF&&!c.ais_view);
 c.ais_only=true;unsigned selected=s.selected;TrPower power=s.power;
 assert(ui_click(&c,&s,KUP,&t)==EV_NONE&&s.selected==selected);
 assert(ui_click(&c,&s,K6,&t)==EV_NONE&&s.power==power);
 assert(ui_click(&c,&s,KM,&t)==EV_NONE&&!c.station_control);
 c.ais_view=true;
 assert(ui_click(&c,&s,K0,&t)==EV_NONE&&c.ais_view);
 tr_controls_tick(&c,&s,K0,t+=100);
 assert(tr_controls_tick(&c,&s,K0,t+=601)==EV_NONE);
 assert(tr_controls_tick(&c,&s,KNONE,t+=10)==EV_NONE&&c.ais_view);
 assert(ui_click(&c,&s,K6,&t)==EV_NONE&&s.power==power&&c.menu==TR_MENU_STATUS&&c.submenu==2);
 assert(ui_click(&c,&s,KUP,&t)==EV_NONE&&c.submenu==1);
 assert(ui_click(&c,&s,KUP,&t)==EV_NONE&&c.submenu==TR_STATUS_PAGES);
 assert(ui_click(&c,&s,KUP,&t)==EV_NONE&&c.submenu==TR_STATUS_PAGES-1u);
 assert(ui_click(&c,&s,KDOWN,&t)==EV_NONE&&c.submenu==TR_STATUS_PAGES);
 assert(ui_click(&c,&s,KDOWN,&t)==EV_NONE&&c.submenu==1);
 assert(ui_click(&c,&s,KEXIT,&t)==EV_NONE&&!c.menu);
 /* One common RF SET, independent AUTO/SYL windows. */
 tr_controls_init(&c);c.menu=TR_MENU_SETTLE;c.engineering=1;
 ui_click(&c,&s,KM,&t);assert(c.menu_edit&&c.menu_value==10);
 ui_click(&c,&s,KDOWN,&t);assert(c.menu_value==10);
 ui_click(&c,&s,KUP,&t);ui_click(&c,&s,KM,&t);assert(s.settle_ms==11&&s.syl_settle_ms==11);
 c.menu=TR_MENU_AUTO;c.submenu=1;ui_click(&c,&s,KM,&t);assert(c.menu_value==s.window_ms);
 ui_click(&c,&s,KUP,&t);ui_click(&c,&s,KM,&t);assert(s.settle_ms==11);
 /* A paused receiver does not resurrect a live squelch, but keeps its history. */
 TrRuntime r;tr_runtime_init(&r);r.q[0].open=true;r.q[0].signal=true;
 r.q[1].history=true;r.q[1].last_rx_end_ms=500;
 tr_runtime_pause_reset(&r,1000);
 assert(!r.q[0].open&&!r.q[0].signal&&r.q[0].history&&r.q[0].last_rx_end_ms==1000);
 assert(r.q[1].history&&r.q[1].last_rx_end_ms==500&&r.rx.slot<0);
 Fixture historical;init(&historical);tick(&historical,KNONE,0,true,false,20);
 historical.rt.q[0].history=true;historical.rt.q[0].last_rx_end_ms=historical.loop.ms;
 tr_runtime_pause_reset(&historical.rt,historical.loop.ms);
 tick(&historical,KNONE,0,true,false,1);assert(historical.rt.q[0].history);
 puts("PASS: common short/long/double key events, mode2 ignores short and held 0");
}
static void unified_menu_test(void){
 Fixture f;init(&f);TrSqlCal original=f.state.sql_cal;tr_mic_configure(&f.state,8,4);
 tick(&f,KNONE,0,true,false,20);
 #define P(k) press(&f,k,0,true)
 #define HOLD(k) do{tick(&f,k,0,true,false,150);tick(&f,KNONE,0,true,false,12);}while(0)
 HOLD(KM);assert(f.rt.keys.menu==TR_MENU_CHANNELS&&TR_MENU_ROOT_COUNT==8);
 P(KM);P(KUP);assert(f.rt.keys.submenu==4);P(KM);P(KUP);P(KM);
 assert(f.state.slot[0].step_hz==25000&&f.state.slot[1].step_hz==25000);
 P(KEXIT);P(KDOWN);P(KDOWN);assert(f.rt.keys.menu==TR_MENU_TX);P(KM);
 P(KM);P(KUP);P(KM);assert(f.state.default_power==TR_MID);
 P(KDOWN);P(KM);P(KUP);P(KM);assert(f.state.mic_level==5);
 P(KDOWN);P(KM);P(KUP);P(KM);assert(f.state.tot_s==75);
 P(KEXIT);P(KEXIT);assert(!f.rt.keys.menu);
 P(K0);assert(f.rt.keys.ais_view);assert(!f.rt.keys.menu);
 HOLD(KM);assert(f.rt.keys.menu==TR_MENU_AIS&&f.rt.keys.submenu==1);P(KEXIT);P(KEXIT);assert(f.rt.keys.ais_view&&!f.rt.keys.menu);
 HOLD(KF);assert(f.rt.keys.locked);P(K0);assert(f.rt.keys.ais_view);
 HOLD(KF);assert(!f.rt.keys.locked);P(K0);assert(!f.rt.keys.ais_view);
 HOLD(KM);P(KUP);assert(f.rt.keys.menu==TR_MENU_EXPERIMENTAL);P(KM);assert(f.rt.keys.menu==TR_MENU_CAL&&f.rt.keys.engineering==2);
 P(KM);assert(f.rt.keys.submenu==1&&tr_menu_children(TR_MENU_CAL)==20);
 P(KM);assert(f.rt.keys.menu_value==original.base);
 P(KEXIT);P(KEXIT);P(KEXIT);P(KUP);P(KUP);P(KM);P(KUP);P(KUP);assert(f.rt.keys.menu==TR_MENU_AIS&&f.rt.keys.engineering==1);
 P(KM);P(KUP);assert(f.rt.keys.submenu==2);
 P(KM);assert(f.rt.keys.menu_value==TR_AIS_GAIN_18);P(KUP);P(KM);
 assert(f.state.ais.gain==TR_AIS_GAIN_24);
 P(KEXIT);P(KEXIT);P(KEXIT);assert(!f.rt.keys.menu);
 assert(!memcmp(&f.state.sql_cal,&original,sizeof original));
 #undef P
 #undef HOLD
 puts("PASS: eight root groups, STEP/RX/TX, engineering CAL unchanged, AIS page and lock");
}
#endif
static void alarm_hold(void){
 RtAlarmKey k={0};
 assert(!rt_alarm_tick(&k,2990,true,0)); /* boot-held ignored */
 assert(!rt_alarm_tick(&k,2990,true,1000));
 assert(!rt_alarm_tick(&k,4095,true,1001));
 assert(!rt_alarm_tick(&k,4095,true,1021));
 assert(!rt_alarm_tick(&k,2990,true,1022));
 assert(!rt_alarm_tick(&k,2990,true,1621));
 assert(rt_alarm_tick(&k,2990,true,1622));
 assert(!rt_alarm_tick(&k,2990,true,3000)); /* no repeat */
 assert(!rt_alarm_tick(&k,4095,true,3001));
 assert(!rt_alarm_tick(&k,4095,true,3021));
 assert(!rt_alarm_tick(&k,2990,true,3022));
 assert(!rt_alarm_tick(&k,2990,false,3500)); /* stale sample aborts */
 assert(!rt_alarm_tick(&k,2990,true,4000));
 assert(!rt_alarm_tick(&k,4095,true,4001));
 assert(!rt_alarm_tick(&k,4095,true,4021));
 assert(!rt_alarm_tick(&k,2990,true,4022));
 assert(!rt_alarm_tick(&k,1080,true,4500)); /* chord aborts */
 assert(!rt_alarm_tick(&k,2990,true,5000));
 assert(!rt_alarm_tick(&k,4095,true,5001));
 assert(!rt_alarm_tick(&k,4095,true,5021));
 assert(!rt_alarm_tick(&k,2990,true,5022));
 assert(rt_alarm_tick(&k,2990,true,5622)); /* second gesture */
 puts("PASS: ALARM long hold, release, invalid ADC and one-shot toggle");
}
int main(void){
 alarm_hold();
 #ifdef RT_AIS_UNIFIED
 unified_menu_test();unified_key_events();
 #endif
 ais_menu_test();light_duration_test();independent_ptt();fast_rekey();third_ptt_hold();sql_menu_test();channel_name_test();direct_long_test();duplicate_air_test();air_hold_test();
 Fixture f;init(&f);TrPower old=f.state.power;
 tick(&f,KNONE,0,false,true,20);tick(&f,K6,0,false,true,12);tick(&f,KNONE,0,false,true,12);
 assert(f.rt.tx.phase==TX_FAULT&&f.state.power==old&&!f.tunes); /* old firmware defect reproduced */
 menu_test(0,false);menu_test(0xff,true);menu_test(0xff,false);menu_test(0,true);
 init(&f);tick(&f,KNONE,1,true,false,30);assert(!f.starts); /* held at boot */
 tick(&f,KNONE,0,true,false,12);tick(&f,KNONE,1,true,false,12);assert(f.starts==1&&f.on);
 tick(&f,KNONE,0xff,true,false,1);assert(!f.on&&f.stops==1); /* immediate abort */
 tick(&f,KNONE,1,true,false,30);assert(f.starts==1); /* recovery while held */
 tick(&f,KNONE,0,true,false,12);tick(&f,KNONE,1,true,false,12);assert(f.starts==2&&f.on);
 tick(&f,KNONE,1,false,false,1);assert(!f.on&&f.stops==2);
 tick(&f,KNONE,1,true,false,30);assert(f.starts==2);
 tick(&f,KNONE,0,true,false,12);tick(&f,KNONE,1,true,false,12);assert(f.starts==3&&f.on);
 tick(&f,KNONE,0,true,false,12);assert(!f.on&&f.rt.tx.phase==TX_RX);
 puts("PASS: reproduced old permanent TX_FAULT; real V3 menu/keys/RX with TX lock or ADC fault; PTT release/rearm and abort");
}
