#include "../platforms/uvk6-v3/storage_bridge.c"
#include "../platforms/uvk6-v3/nor_store.c"
#include <assert.h>
#include "plans.h"
static uint8_t mem[16384],backup[16384];
static unsigned ops,cut;
static bool read_cb(void *x,uint32_t a,void *p,unsigned n){(void)x;assert(tr_v3_flash_range(a,n));memcpy(p,mem+a-TR_V3_SETTINGS_A,n);return true;}
static bool erase_cb(void *x,uint32_t a){(void)x;assert(tr_v3_flash_range(a,4096));if(ops++>=cut)return false;memset(mem+a-TR_V3_SETTINGS_A,255,4096);return true;}
static bool program_cb(void *x,uint32_t a,const void *p,unsigned n){(void)x;assert(tr_v3_flash_range(a,n));if(ops++>=cut)return false;for(unsigned i=0;i<n;i++){uint8_t *d=mem+a-TR_V3_SETTINGS_A+i;uint8_t v=((const uint8_t*)p)[i];assert((*d&v)==v);*d&=v;}return true;}
int main(void){
 static TrV3Storage b,r;static TrState s,out;
 TrNorIO io={0,read_cb,erase_cb,program_cb};memset(mem,255,sizeof mem);cut=UINT32_MAX;
 assert(tr_v3_storage_init(&b,&io));s.user_count=1;s.users[0].rx_hz=145620000;s.users[0].tx_hz=145620000;
 assert(tr_v3_storage_save(&b,&s,true));memcpy(backup,mem,sizeof mem);s.users[0].rx_hz=156800000;
 for(unsigned i=0;i<10;i++){
  memcpy(mem,backup,sizeof mem);ops=0;cut=i;assert(tr_v3_storage_init(&b,&io));memset(&out,0,sizeof out);tr_storage_user_load(&b.store,&out);
  bool ok=tr_v3_storage_save(&b,&s,true);
  assert(tr_v3_storage_init(&r,&io));memset(&out,0,sizeof out);tr_storage_user_load(&r.store,&out);
  assert(out.user_count==1&&out.users[0].rx_hz==(ok?156800000u:145620000u));
  assert(b.store.user_seq==(ok?2u:1u));
 }
 /* Foreign data in an unclaimed target sector must survive untouched. */
 memset(mem,255,sizeof mem);mem[TR_V3_USERS_B-TR_V3_SETTINGS_A+100]=0x42;
 memcpy(backup,mem,sizeof mem);cut=UINT32_MAX;ops=0;
 assert(tr_v3_storage_init(&b,&io));
 assert(tr_v3_storage_save(&b,&s,true));assert(b.store.user_bank==0);
 assert(!memcmp(mem+TR_V3_USERS_B-TR_V3_SETTINGS_A,backup+TR_V3_USERS_B-TR_V3_SETTINGS_A,TR_V3_SECTOR));
 assert(!tr_v3_storage_save(&b,&s,true)); /* never erase sole valid record */
 memset(mem,255,sizeof mem);mem[TR_V3_USERS_A-TR_V3_SETTINGS_A+100]=0x42;mem[TR_V3_USERS_B-TR_V3_SETTINGS_A+100]=0x43;
 memcpy(backup,mem,sizeof mem);ops=0;assert(tr_v3_storage_init(&b,&io));
 assert(!tr_v3_storage_save(&b,&s,true));assert(!memcmp(mem,backup,sizeof mem)&&ops==0);
 /* A second write to an owned bank must erase only the inactive bank. */
 memset(mem,255,sizeof mem);assert(tr_v3_storage_init(&b,&io));
 assert(tr_v3_storage_save(&b,&s,true));s.users[0].rx_hz=145620000;
 assert(tr_v3_storage_save(&b,&s,true));memcpy(backup,mem,sizeof mem);
 s.users[0].rx_hz=156800000;ops=0;cut=0;
 assert(!tr_v3_storage_save(&b,&s,true));assert(!memcmp(mem,backup,sizeof mem));
 cut=UINT32_MAX;assert(tr_v3_storage_save(&b,&s,true));
 assert(!memcmp(mem+TR_V3_USERS_A-TR_V3_SETTINGS_A,backup+TR_V3_USERS_A-TR_V3_SETTINGS_A,TR_V3_SECTOR));
 /* Boot creates two valid replicas for each store and repairs one corrupt bank. */
 memset(mem,255,sizeof mem);ops=0;cut=UINT32_MAX;
 tr_init(&s);assert(tr_install_builtin_plans(&s));
 assert(tr_v3_storage_init(&b,&io));assert(tr_v3_storage_recover(&b,&s));
 assert(b.store.store_seq==2&&b.store.user_seq==2);
 assert(tr_v3_storage_init(&r,&io));ops=0;assert(tr_v3_storage_recover(&r,&s));assert(ops==0);
 unsigned bad=r.store.store_bank;mem[bases[bad]-TR_V3_SETTINGS_A+60]^=1;
 assert(tr_v3_storage_init(&r,&io));assert(tr_v3_storage_recover(&r,&s));assert(r.store.store_seq==2);
 memset(mem,255,sizeof mem);mem[100]=0x42;memcpy(backup,mem,sizeof mem);
 assert(tr_v3_storage_init(&r,&io));assert(!tr_v3_storage_recover(&r,&s));assert(!memcmp(mem,backup,TR_V3_SECTOR));
 return 0;
}
