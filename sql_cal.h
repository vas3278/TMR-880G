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
#endif
