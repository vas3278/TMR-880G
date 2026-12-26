#include "nor_store.h"
#include "flash_layout.h"
#include <string.h>
bool tr_v3_nor_commit(const TrNorIO *io,uint32_t a,const uint8_t *data,unsigned n){
 uint8_t check[32];
 if(!io||!io->read||!io->erase||!io->program||!data||n<8||a%TR_V3_SECTOR||!tr_v3_flash_range(a,n))return false;
 if(!io->erase(io->ctx,a))return false;
 for(unsigned i=0;i<TR_V3_SECTOR;i+=sizeof check){
  if(!io->read(io->ctx,a+i,check,sizeof check))return false;
  for(unsigned j=0;j<sizeof check;j++)if(check[j]!=255)return false;
 }
 /* First eight bytes contain the existing magic and sequence. Commit last. */
 for(unsigned i=8;i<n;){
  unsigned k=n-i;if(k>sizeof check)k=sizeof check;
  unsigned page=256u-(i%256u);if(k>page)k=page;
  if(!io->program(io->ctx,a+i,data+i,k)||!io->read(io->ctx,a+i,check,k)||memcmp(check,data+i,k))return false;
  i+=k;
 }
 if(!io->program(io->ctx,a,data,8))return false;
 return io->read(io->ctx,a,check,8)&&!memcmp(check,data,8);
}
