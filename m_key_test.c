#include "controls.h"
#include <assert.h>
static const TrChannel plan[]={{1,156050000,160650000},{2,156100000,160700000}};
static const unsigned durations[]={50,300,599,600,1000,2000};
static void tap(TrControls*c,TrState*s,TrKey k,unsigned t){
 tr_controls_tick(c,s,k,t);tr_controls_tick(c,s,KNONE,t+50);
}
static void setup(TrControls*c,TrState*s){
 tr_init(s);tr_controls_init(c);assert(tr_set_plan(s,TR_MARINE,plan,2));
}
int main(void){
 TrControls c;TrState s;
 for(unsigned i=0;i<sizeof durations/sizeof durations[0];i++){
  unsigned d=durations[i];
  setup(&c,&s);assert(tr_controls_tick(&c,&s,KM,0)==EV_NONE);
  assert(tr_controls_tick(&c,&s,KM,d)==(d>=600?EV_MENU:EV_NONE));
  tr_controls_tick(&c,&s,KNONE,d+1);assert((d>=600)?c.menu==1:c.station_control);
  setup(&c,&s);tap(&c,&s,KM,0);tap(&c,&s,KUP,100);assert(s.slot[0].channel[0]==1);
  assert(tr_controls_tick(&c,&s,KM,200)==EV_NONE);assert(!c.station_control&&c.fired&&c.refresh_requested);
  tr_controls_tick(&c,&s,KM,200+d);tr_controls_tick(&c,&s,KNONE,201+d);assert(!c.menu&&s.slot[0].channel[0]==1);
  tap(&c,&s,KM,300+d);assert(c.station_control);
  setup(&c,&s);tap(&c,&s,KM,0);tap(&c,&s,K2,100);
  assert(tr_controls_tick(&c,&s,KM,200)==EV_CHANNEL);assert(!c.edit&&!c.station_control&&s.slot[0].channel[0]==1);
  tr_controls_tick(&c,&s,KM,200+d);tr_controls_tick(&c,&s,KNONE,201+d);assert(!c.menu);
  setup(&c,&s);tr_controls_tick(&c,&s,K5,0);tr_controls_tick(&c,&s,K5,600);tr_controls_tick(&c,&s,KNONE,601);
  tap(&c,&s,K1,700);tap(&c,&s,K4,800);tap(&c,&s,K5,900);
  tr_controls_tick(&c,&s,KM,1000);assert(!c.edit&&s.slot[0].profile[TR_DIRECT].rx_hz==145000000);
  tr_controls_tick(&c,&s,KM,1000+d);tr_controls_tick(&c,&s,KNONE,1001+d);assert(!c.menu);
 }
 setup(&c,&s);tap(&c,&s,KM,0);tap(&c,&s,K9,100);
 assert(tr_controls_tick(&c,&s,KM,200)==EV_ERROR);assert(c.edit&&c.fired);
 tr_controls_tick(&c,&s,KM,2200);tr_controls_tick(&c,&s,KNONE,2201);assert(c.edit&&!c.menu);
 tap(&c,&s,KEXIT,2300);assert(!c.edit&&!c.station_control);
 setup(&c,&s);tap(&c,&s,KM,0);tap(&c,&s,KUP,100);tap(&c,&s,KEXIT,200);assert(s.slot[0].channel[0]==0&&!c.station_control);
 setup(&c,&s);tap(&c,&s,KM,0);tap(&c,&s,KUP,100);tr_controls_tick(&c,&s,KNONE,10200);assert(s.slot[0].channel[0]==0&&!c.station_control);
 setup(&c,&s);tap(&c,&s,KM,0);tap(&c,&s,KUP,100);assert(tr_controls_ptt_down(&c,&s,0)==0);assert(s.slot[0].channel[0]==0&&!c.station_control);
 setup(&c,&s);tap(&c,&s,KM,0);tr_controls_tick(&c,&s,K2,100);assert(tr_controls_tick(&c,&s,KM,150)==EV_CHANNEL);assert(!c.edit&&s.slot[0].channel[0]==1);
 return 0;
}
