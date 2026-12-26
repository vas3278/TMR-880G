#include "loop.h"
#include <string.h>
void tr_loop_init(TrLoop *l,uint32_t us){memset(l,0,sizeof *l);l->last=us;l->key=l->candidate=KNONE;}
uint32_t tr_loop_clock(TrLoop *l,uint32_t us){uint32_t delta=us-l->last;l->last=us;l->ms+=delta/1000;l->rem+=delta%1000;l->ms+=l->rem/1000;l->rem%=1000;return delta;}
bool tr_loop_keys_due(TrLoop *l,uint32_t us){if(us-l->keys<5000u)return false;l->keys=us;return true;}
void tr_loop_key(TrLoop *l,TrKey k,uint8_t raw){l->raw=raw;if(k!=l->candidate){l->candidate=k;l->key_since=l->ms;}else if(l->ms-l->key_since>=20u)l->key=l->candidate;}
uint8_t tr_loop_light(TrLoop *l,const TrState *s,const TrRuntime *r,TrEvent ev,bool tx_on){
 uint32_t ms=l->ms;
 if(l->key!=KNONE||l->raw!=0u)l->light_since=ms;
 /* A real open squelch is sufficient even on ports without a carrier
    callback. Retain the independent carrier indication on other ports. */
 if(s->signal_light&&!tx_on)for(unsigned i=0;i<3;i++)if(s->slot[i].rx_enabled&&
    (r->q[i].open||(r->q[i].signal&&ms-r->q[i].last_signal_ms<1000u)))l->light_since=ms;
 if(ev==EV_LIGHT){l->light_manual=true;l->light_manual_since=ms;}
 if(l->light_manual&&ms-l->light_manual_since>=120000u)l->light_manual=false;
 return l->light_manual||ms-l->light_since<(uint32_t)s->light_time*1000u?8:0;
}
bool tr_loop_display_due(const TrRuntime *r,uint32_t us,uint32_t t){
 return r->rx.phase==TR_IDLE||r->rx.phase==TR_ZERO||r->rx.phase==TR_MONITOR||(r->rx.phase==TR_ACTIVE&&(uint32_t)(t-r->rx.window.start)<500u)||(r->rx.phase==TR_SETTLE&&us-r->rx.since<2000u);
}
