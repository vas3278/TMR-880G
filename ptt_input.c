#include "ptt_input.h"
void tr_ptt_input_init(TrPttInput *p){p->candidate=0xff;p->stable=0xff;p->since=0;}
uint8_t tr_ptt_input_tick(TrPttInput *p,uint8_t raw,uint32_t now){
 if(raw>7){tr_ptt_input_init(p);return 0xff;}
 if(raw!=p->candidate){p->candidate=raw;p->since=now;}
 /* Release or ambiguous change during a press inhibits immediately. */
 if(p->stable>0 && p->stable<=7 && (p->stable & raw)!=p->stable)p->stable=0xff;
 if((uint32_t)(now-p->since)>=20u)p->stable=raw;
 return p->stable;
}
