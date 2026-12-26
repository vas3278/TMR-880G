#include "ptt.h"
#include <assert.h>
int main(void){
 TrState s;TrControls c;TrPtt p;tr_init(&s);tr_controls_init(&c);tr_ptt_init(&p);
 for(unsigned i=0;i<3;i++){s.slot[i].profile[0].tx_allowed=true;s.slot[i].profile[0].tx_hz=156000000+i*25000;}
 #define T(m,b) tr_ptt_tick(&p,&c,&s,m,b)
 assert(T(1,0)==-1);assert(T(0,0)==-1);
 for(unsigned i=0;i<3;i++){
  tr_select(&s,(i+1)%3);
  assert(T(1u<<i,0)==(int)i);
  assert(T(7,0)==(int)i); /* extra keys do not steal TX */
  assert(T(7^(1u<<i),0)==-1); /* owner release stops immediately */
  assert(s.tx_owner==-1);
  assert(T(2,0)==-1);assert(T(0,0)==-1);
 }
 assert(T(3,0)==0);assert(T(1,0)==0);T(0,0);
 assert(T(4,0)==2);assert(T(4,1)==-1);assert(T(4,0)==-1);T(0,0);
 s.slot[0].profile[0].tx_allowed=false;assert(T(1,0)==-1);
 s.slot[0].profile[0].tx_allowed=true;assert(T(1,0)==-1);
 T(0,0);assert(T(1,0)==0);tr_ptt_up(&s,0);
 assert(T(1,0)==-1);T(0,0);assert(T(2,0)==1);assert(T(0,0)==-1);
 return 0;
}
