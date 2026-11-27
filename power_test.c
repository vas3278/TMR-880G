#include "controls.h"
#include <assert.h>
int main(void){
 TrState s;TrControls c;tr_init(&s);tr_controls_init(&c);
 assert(s.power==TR_LOW);
 for(unsigned i=0;i<3;i++){
  assert(tr_controls_tick(&c,&s,K6,i*100)==EV_NONE);
  assert(tr_controls_tick(&c,&s,KNONE,i*100+50)==EV_POWER);
  assert(s.power==(TrPower)((i+1)%3));assert(s.tx_owner==-1);
 }
 return 0;
}
