/* End-to-end shared runtime and V3 menu regression, not just key lookup. */
#include "tmr_input.h"
#include "../../triple/loop.h"
#include "../../triple/plans.h"
#include "../../triple/menu.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef struct {TrState state;TrRuntime rt;TrLoop loop;RtTmrPttGate gate;RtTmrPttInputs inputs;uint32_t us;unsigned starts,stops,tunes;bool on;} Fixture;
static void mute(void *c,bool b){(void)c;(void)b;}
static bool tune(void *c,uint32_t hz,TrMod m){Fixture *f=c;(void)hz;(void)m;f->tunes++;return true;}
static bool sample(void *c,TrProbeSample *p){(void)c;*p=(TrProbeSample){.rssi=100,.noise=100,.glitch=100};return true;}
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
 press(&f,KUP,raw,available);assert(f.rt.keys.menu==TR_MENU_UART);
 press(&f,KM,raw,available);assert(f.rt.keys.submenu==1);
 press(&f,KM,raw,available);assert(f.rt.keys.menu_edit);
 press(&f,KUP,raw,available);press(&f,KM,raw,available);
 assert(f.state.diag_mode==TR_DIAG_WINDOWS&&!f.rt.keys.menu_edit);
 assert(!f.starts);
}
static void tick_inputs(Fixture *f,bool main,bool main_ok,uint8_t side,bool side_ok,unsigned count){
 TrRxIO rx={.ctx=f,.mute=mute,.tune=tune,.sample=sample};
 TrTxIO tx={.ctx=f,.start=start,.active=active,.stop=stop};
 for(unsigned i=0;i<count;i++){
  f->us+=5000;tr_loop_clock(&f->loop,f->us);
  uint8_t raw=rt_tmr_ptt_inputs(&f->inputs,main,main_ok,side,side_ok,f->us);
  (void)tr_runtime_tick_tx(&f->rt,&f->state,&rx,&tx,f->us,f->loop.ms,KNONE,raw,false);
 }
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
int main(void){
 independent_ptt();fast_rekey();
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
