#ifndef TR_CAL_STORE_H
#define TR_CAL_STORE_H
#include "rx_store.h"
#define TR_CAL_STORE_SIZE 64u
#define TR_CAL_MAGIC 0x314c4143u
static inline void tr_cal_encode(uint8_t b[64],const TrSqlCal *c,uint32_t seq){
 memset(b,0,64);tr_store_put(b,4,TR_CAL_MAGIC);tr_store_put(b+4,4,seq);
 for(unsigned i=0;i<TR_SQL_CAL_COUNT;i++)b[8+i]=(uint8_t)tr_sql_cal_get(c,i);
 tr_store_put(b+60,4,tr_store_crc(b));
}
static inline bool tr_cal_decode(const uint8_t b[64],TrSqlCal *c){
 if(tr_store_get(b,4)!=TR_CAL_MAGIC||tr_store_get(b+60,4)!=tr_store_crc(b))return false;
 TrSqlCal t=tr_sql_cal_default();
 for(unsigned i=0;i<TR_SQL_CAL_COUNT;i++)if(!tr_sql_cal_set(&t,i,b[8+i]))return false;
 *c=t;return true;
}
/* Dirty comparison includes calibration; legacy 64-byte layout unchanged. */
#define TR_SETTINGS_SNAPSHOT_SIZE 76u
static inline void tr_settings_snapshot(uint8_t b[76],const TrState *s){
 tr_store_payload(b,s,0);
 for(unsigned i=0;i<TR_SQL_CAL_COUNT;i++)b[64+i]=(uint8_t)tr_sql_cal_get(&s->sql_cal,i);
}
#endif
