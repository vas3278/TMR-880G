#include "controls.h"
#include <assert.h>
int main(void){
 TrState s;TrControls c;tr_init(&s);tr_controls_init(&c);
 TrPower initial=s.power;
 for(unsigned i=0;i<3;i++){
  assert(tr_controls_tick(&c,&s,K6,i*100)==EV_NONE);
  assert(tr_controls_tick(&c,&s,KNONE,i*100+50)==EV_NONE);
  assert(s.power==initial);assert(s.tx_owner==-1);
 }
 return 0;
}
