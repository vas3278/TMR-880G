#include "../platforms/uvk6-v3/nor_store.h"
#include "../platforms/uvk6-v3/nor_store.c"
#include <assert.h>
#include <string.h>
static uint8_t mem[8192],data[300];
static unsigned ops,cut;
static bool rd(void *ctx,uint32_t a,void *p,unsigned n){(void)ctx;assert(a>=TR_V3_SETTINGS_A&&a-TR_V3_SETTINGS_A+n<=sizeof mem);memcpy(p,mem+a-TR_V3_SETTINGS_A,n);return true;}
static bool er(void *ctx,uint32_t a){(void)ctx;assert(a==TR_V3_SETTINGS_B);if(ops++>=cut)return false;memset(mem+4096,255,4096);return true;}
static bool pg(void *ctx,uint32_t a,const void *p,unsigned n){(void)ctx;assert(a>=TR_V3_SETTINGS_B&&a%256+n<=256);if(ops++>=cut)return false;for(unsigned i=0;i<n;i++){uint8_t *b=mem+a-TR_V3_SETTINGS_A+i;uint8_t v=((const uint8_t*)p)[i];assert((*b&v)==v);*b&=v;}return true;}
int main(void){
 TrNorIO io={0,rd,er,pg};memset(data,0x53,sizeof data);
 for(cut=0;cut<20;cut++){
  memset(mem,0x11,sizeof mem);ops=0;
  bool ok=tr_v3_nor_commit(&io,TR_V3_SETTINGS_B,data,sizeof data);
  for(unsigned i=0;i<4096;i++)assert(mem[i]==0x11);
  if(ok)assert(!memcmp(mem+4096,data,sizeof data));
  else assert(mem[4096]!=data[0]);
 }
 assert(!tr_v3_nor_commit(&io,0x10000,data,sizeof data));return 0;
}
