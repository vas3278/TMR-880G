#ifndef TR_V3_NOR_STORE_H
#define TR_V3_NOR_STORE_H
#include <stdbool.h>
#include <stdint.h>
typedef struct {
 void *ctx;
 bool (*read)(void *,uint32_t,void *,unsigned);
 bool (*erase)(void *,uint32_t);
 bool (*program)(void *,uint32_t,const void *,unsigned);
} TrNorIO;
/* Caller supplies inactive sector only. No physical driver is bound here. */
bool tr_v3_nor_commit(const TrNorIO *,uint32_t,const uint8_t *,unsigned);
#endif
