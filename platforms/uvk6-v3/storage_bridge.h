#ifndef TR_V3_STORAGE_BRIDGE_H
#define TR_V3_STORAGE_BRIDGE_H
#include "nor_store.h"
#include "../../triple/storage.h"
#include "../../triple/user_store.h"
typedef struct {
 TrStorage store;
 TrNorIO io;
 uint8_t owned, available;
 bool failed;
} TrV3Storage;
bool tr_v3_storage_init(TrV3Storage *,const TrNorIO *);
bool tr_v3_storage_recover(TrV3Storage *,TrState *);
bool tr_v3_storage_save(TrV3Storage *,TrState *,bool users);
#endif
