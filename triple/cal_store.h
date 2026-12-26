#ifndef TR_CAL_STORE_H
#define TR_CAL_STORE_H
#include "rx_store.h"
#define TR_CAL_STORE_SIZE 64u
#define TR_CAL_MAGIC 0x314c4143u
#define TR_CAL_MAGIC_V2 0x324c4143u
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
static inline void tr_cal_state_encode(uint8_t b[64],const TrState *s,uint32_t seq){
 tr_cal_encode(b,&s->sql_cal,seq);tr_store_put(b,4,TR_CAL_MAGIC_V2);
 for(unsigned i=0;i<3;i++){b[20+2*i]=s->rssi_cal[i].slope;b[21+2*i]=(uint8_t)(s->rssi_cal[i].anchor+128);}
 tr_store_put(b+60,4,tr_store_crc(b));
}
static inline bool tr_cal_state_decode(const uint8_t b[64],TrState *s){
 if(tr_store_get(b,4)==TR_CAL_MAGIC){if(!tr_cal_decode(b,&s->sql_cal))return false;for(unsigned i=0;i<3;i++)s->rssi_cal[i]=tr_rssi_default();return true;}
 if(tr_store_get(b,4)!=TR_CAL_MAGIC_V2||tr_store_get(b+60,4)!=tr_store_crc(b))return false;
 TrSqlCal c=tr_sql_cal_default();TrRssiCal r[3];
 for(unsigned i=0;i<TR_SQL_CAL_COUNT;i++)if(!tr_sql_cal_set(&c,i,b[8+i]))return false;
 for(unsigned i=0;i<3;i++){if(b[21+2*i]>53)return false;r[i]=(TrRssiCal){b[20+2*i],(int8_t)((int)b[21+2*i]-128)};if(!tr_rssi_valid(r[i]))return false;}
 s->sql_cal=c;memcpy(s->rssi_cal,r,sizeof r);return true;
}
/* Dirty comparison includes calibration; legacy 64-byte layout unchanged. */
#define TR_SETTINGS_SNAPSHOT_SIZE 82u
static inline void tr_settings_snapshot(uint8_t b[82],const TrState *s){
 tr_store_payload(b,s,0);
 for(unsigned i=0;i<TR_SQL_CAL_COUNT;i++)b[64+i]=(uint8_t)tr_sql_cal_get(&s->sql_cal,i);
 for(unsigned i=0;i<3;i++){b[76+2*i]=s->rssi_cal[i].slope;b[77+2*i]=(uint8_t)s->rssi_cal[i].anchor;}
}
#endif
