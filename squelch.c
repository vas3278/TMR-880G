#include "squelch.h"
#include <string.h>
void tr_sq_reset(TrSquelch *q){memset(q,0,sizeof *q);}
void tr_sq_leave(TrSquelch *q,uint32_t now){if(q->open){q->history=true;q->last_rx_end_ms=now;}q->open=q->pending=q->hang=false;}
void tr_sq_disable(TrSquelch *q,uint32_t now){tr_sq_leave(q,now);q->signal=false;}
void tr_sq_expire(TrSquelch *q,uint32_t now){if(q->signal && now-q->last_signal_ms>=3000u)q->signal=false;if(q->history&&now-q->last_rx_end_ms>=3600000u)q->history=false;}
int tr_sq_age(const TrSquelch *q,uint32_t now){uint32_t age=now-q->last_rx_end_ms;return q->history&&age<3600000u?(int)(age/60000u):-1;}
void tr_sq_sample(TrSquelch *q,TrSqlType type,unsigned level,TrSample s,uint32_t now){
 tr_sq_expire(q,now); if(level>9)level=9;
 /* Experimental thresholds, not calibrated BK4819 values. */
 q->strength=s.strength; q->signal=s.strength>=20 && s.noise<=85;
 if(q->signal)q->last_signal_ms=now;
 if(!q->signal){q->floor=q->floor_valid?(uint8_t)((7u*q->floor+s.strength)/8u):s.strength;q->floor_valid=true;}
 unsigned threshold=20+5*level;
 if(type==TR_AUTO&&q->floor_valid&&threshold<q->floor+10u)threshold=q->floor+10u;
 if(q->open&&threshold>=5)threshold-=5;
 bool pass=q->signal&&s.strength>=threshold&&s.noise<=85-5*level;
 if(type==TR_SYL)pass=pass&&s.voice_valid&&s.voice>=20+4*level;
 if(type>TR_SYL)pass=false;
 if(pass){q->hang=false;if(!q->open){if(!q->pending){q->pending=true;q->since=now;}if(now-q->since>=(type==TR_SYL?120u:type==TR_AUTO?60u:20u)){q->open=true;q->pending=false;}}}
 else {q->pending=false;if(q->open){if(!q->hang){q->hang=true;q->hang_since=now;}if(now-q->hang_since>=(type==TR_SYL?650u:150u))tr_sq_leave(q,now);}}
}
