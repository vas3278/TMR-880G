#ifndef TR_STORAGE_H
#define TR_STORAGE_H
#include "triple.h"
typedef struct {
 void *ctx;
 void (*read)(void *,uint32_t,uint8_t *,unsigned);
 void (*write8)(void *,uint32_t,const uint8_t *);
 uint32_t rx_addr[2],user_addr[2];
 uint32_t store_seq,user_seq;
 unsigned store_bank,user_bank;
 bool settings_v4;
} TrStorage;
bool tr_storage_user_check(TrStorage *,unsigned,uint8_t [32]);
void tr_storage_user_load(TrStorage *,TrState *);
bool tr_storage_user_save(TrStorage *,TrState *);
void tr_storage_store_load(TrStorage *,TrState *);
bool tr_storage_store_save(TrStorage *,TrState *);
#endif
