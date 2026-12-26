#include "flash_hw.h"
#include "flash_layout.h"
#include "driver/py25q16.h"
#if defined(TR_V3_STANDALONE) && defined(ENABLE_FEAT_F4HWN_MULTIBOOT)
#error "Triple standalone requires identity mapping"
#endif
#if defined(TR_V3_TRANSACTIONAL_STORAGE) || defined(TR_V3_STANDALONE)
static bool rd(void *ctx,uint32_t a,void *p,unsigned n){
 (void)ctx;if(!p||!tr_v3_flash_range(a,n))return false;
#if defined(TR_V3_TRANSACTIONAL_STORAGE)
 PY25Q16_ReadBufferPhysical(a,p,n);
#else
 PY25Q16_ReadBufferSafe(a,p,n);
#endif
 return true;
}
#if defined(TR_V3_TRANSACTIONAL_STORAGE)
static bool er(void *ctx,uint32_t a){
 (void)ctx;if(a%TR_V3_SECTOR||!tr_v3_flash_range(a,TR_V3_SECTOR))return false;
 PY25Q16_SectorErasePhysical(a);return true;
}
static bool pg(void *ctx,uint32_t a,const void *p,unsigned n){
 (void)ctx;if(!p||!tr_v3_flash_range(a,n)||n>256u-a%256u)return false;
 PY25Q16_WriteBufferPhysical(a,p,n);return true;
}
#endif
#endif
bool tr_v3_flash_bind(TrNorIO *io){
 if(!io)return false;
 *io=(TrNorIO){0};
#if defined(TR_V3_TRANSACTIONAL_STORAGE) || defined(TR_V3_STANDALONE)
 io->read=rd;
#if defined(TR_V3_TRANSACTIONAL_STORAGE)
 io->erase=er;io->program=pg;return true;
#endif
#endif
 return false;
}
