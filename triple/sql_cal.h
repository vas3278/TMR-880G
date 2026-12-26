#ifndef TR_SQL_CAL_H
#define TR_SQL_CAL_H
#include <stdint.h>
typedef struct {
 uint8_t base,fast,gain_g,stab_n,stab_g,hold_pct,hold_add,mute_ms,unmute_ms,af_min,af_bonus,af_time_50ms;
} TrSqlCal;
/* Gains in twentieths; AF time in 50 ms units. */
#define TR_SQL_CAL_DEFAULT {36,24,8,10,4,125,4,4,2,25,12,8}
static inline TrSqlCal tr_sql_cal_default(void){return (TrSqlCal)TR_SQL_CAL_DEFAULT;}
static inline int tr_sql_cal_valid(const TrSqlCal *c){
 return c->base>=10&&c->base<=80&&c->fast>=5&&c->fast<=60&&c->gain_g<=20&&c->stab_n<=20&&c->stab_g<=20&&c->hold_pct>=100&&c->hold_pct<=200&&c->hold_pct%5==0&&c->hold_add<=20&&c->mute_ms>=1&&c->mute_ms<=30&&c->unmute_ms>=1&&c->unmute_ms<=30&&c->af_min>=5&&c->af_min<=60&&c->af_bonus<=30&&c->af_time_50ms>=2&&c->af_time_50ms<=16;
}
/* Stable byte order for menu and persistent encoding. */
#define TR_SQL_CAL_COUNT 12u
static inline unsigned tr_sql_cal_get(const TrSqlCal *c,unsigned i){
 switch(i){case 0:return c->base;case 1:return c->fast;case 2:return c->gain_g;case 3:return c->stab_n;case 4:return c->stab_g;case 5:return c->hold_pct;case 6:return c->hold_add;case 7:return c->mute_ms;case 8:return c->unmute_ms;case 9:return c->af_min;case 10:return c->af_bonus;case 11:return c->af_time_50ms;default:return 0;}
}
static inline int tr_sql_cal_set(TrSqlCal *c,unsigned i,unsigned v){
 if(v>255)return 0;
 TrSqlCal t=*c;
 switch(i){case 0:t.base=v;break;case 1:t.fast=v;break;case 2:t.gain_g=v;break;case 3:t.stab_n=v;break;case 4:t.stab_g=v;break;case 5:t.hold_pct=v;break;case 6:t.hold_add=v;break;case 7:t.mute_ms=v;break;case 8:t.unmute_ms=v;break;case 9:t.af_min=v;break;case 10:t.af_bonus=v;break;case 11:t.af_time_50ms=v;break;default:return 0;}
 if(!tr_sql_cal_valid(&t))return 0;
 *c=t;return 1;
}
#endif
