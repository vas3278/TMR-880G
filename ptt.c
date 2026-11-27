#include "ptt.h"
void tr_ptt_init(TrPtt *p){p->armed=false;p->owner=-1;}
int tr_ptt_tick(TrPtt *p,TrControls *c,TrState *s,uint8_t mask,bool inhibit){
 if(inhibit || (mask&~7u)){
  if(p->owner>=0)tr_ptt_up(s,(unsigned)p->owner);
  p->owner=-1;p->armed=false;return -1;
 }
 if(p->owner>=0){
  /* The first key retains ownership until its own release. Other keys
   * are ignored; none can seize the transmitter without full release. */
  if(s->tx_owner==p->owner && (mask&(1u<<p->owner)))return p->owner;
  tr_ptt_up(s,(unsigned)p->owner);p->owner=-1;p->armed=false;
 }
 if(!mask){p->armed=true;return -1;}
 if(!p->armed)return -1;
 p->armed=false;
 unsigned slot=(mask&1u)?0:(mask&2u)?1:2;
 p->owner=(int8_t)tr_controls_ptt_down(c,s,slot);
 return p->owner;
}
