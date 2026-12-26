#ifndef TR_USER_STORE_H
#define TR_USER_STORE_H
#include "rx_store.h"
/* Two 1568-byte banks: legacy channel records and channel names.
 * Incompatible with stock channel storage; back up EEPROM before use. */
#define TR_USER_BANK_A 0x0080u
#define TR_USER_BANK_B 0x0F50u
#define TR_USER_RECORD 24u
#define TR_USER_HEADER 32u
#define TR_USER_BANK_SIZE (TR_USER_HEADER+TR_USER_MAX*TR_USER_RECORD)
_Static_assert(TR_USER_BANK_A+TR_USER_BANK_SIZE<=TR_USER_BANK_B,"bank overlap");
_Static_assert(TR_USER_BANK_B+TR_USER_BANK_SIZE<=0x1BD0u,"legacy channel boundary");
static inline uint32_t tr_user_crc_add(uint32_t c,const uint8_t *b,unsigned n){
 for(unsigned i=0;i<n;i++){c^=b[i];for(unsigned j=0;j<8;j++)c=(c>>1)^((0u-(c&1u))&0xedb88320u);}return c;
}
static inline void tr_user_encode(uint8_t b[24],const TrUserChannel *v){
 memset(b,0,24);memcpy(b,v->name,TR_USER_NAME_MAX);tr_store_put(b+8,4,v->rx_hz);tr_store_put(b+12,4,v->tx_hz);
 b[16]=v->mod;b[17]=v->rx_type;b[18]=v->tx_type;b[19]=v->rx_code;b[20]=v->tx_code;b[21]=v->roger;
}
static inline bool tr_user_decode(const uint8_t b[24],TrUserChannel *v){
 if(b[16]>2||b[17]>3||b[18]>3||b[21]>2||b[19]>=(b[17]==1?50:104)||b[20]>=(b[18]==1?50:104))return false;
 memset(v,0,sizeof *v);memcpy(v->name,b,TR_USER_NAME_MAX);v->rx_hz=tr_store_get(b+8,4);v->tx_hz=tr_store_get(b+12,4);
 v->mod=b[16];v->rx_type=b[17];v->tx_type=b[18];v->rx_code=b[19];v->tx_code=b[20];v->roger=b[21];return true;
}
#endif

