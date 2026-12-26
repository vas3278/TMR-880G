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
 /* Unknown data inside our fixed allocation is reclaimed. */
 memset(mem,0x42,sizeof mem);cut=UINT32_MAX;ops=0;
 assert(tr_v3_storage_init(&b,&io));
 assert(tr_v3_storage_save(&b,&s,true));assert(b.store.user_bank==1);
 assert(tr_v3_storage_save(&b,&s,true));assert(b.store.user_bank==0);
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
 assert(tr_v3_storage_init(&r,&io));assert(tr_v3_storage_recover(&r,&s));assert(memcmp(mem,backup,TR_V3_SECTOR));
 /* Lost owner tag does not destroy a valid record or cause an erase. */
 memset(mem+TR_V3_OWNER_OFFSET,255,TR_V3_OWNER_BYTES);ops=0;
 assert(tr_v3_storage_init(&r,&io));assert(tr_v3_storage_recover(&r,&s));assert(ops==0);
 /* Current V4 settings must win over the older user-table selection on reboot. */
 memset(mem,255,sizeof mem);ops=0;cut=UINT32_MAX;
 tr_init(&s);assert(tr_install_builtin_plans(&s));
 s.user_count=2;s.users[0]=(TrUserChannel){.rx_hz=145620000,.tx_hz=145620000};
 s.users[1]=(TrUserChannel){.rx_hz=145650000,.tx_hz=145650000};
 assert(tr_user_select(&s,0,0));assert(tr_user_select(&s,1,0));
 assert(tr_v3_storage_init(&b,&io));assert(tr_v3_storage_save(&b,&s,true));
 assert(tr_user_select(&s,0,1));s.slot[0].sql=7;s.slot[0].rx_enabled=false;
 assert(tr_select(&s,1));assert(tr_direct_commit(&s,145700000));
 assert(tr_select(&s,2));assert(tr_direct_commit(&s,145750000));
 assert(tr_v3_storage_save(&b,&s,false));
 tr_init(&out);assert(tr_install_builtin_plans(&out));
 assert(tr_v3_storage_init(&r,&io));assert(tr_v3_storage_recover(&r,&out));
 assert(out.slot[0].mode==TR_MEMORY&&out.slot[0].user_index==1&&out.slot[0].sql==7&&!out.slot[0].rx_enabled);
 assert(out.slot[1].mode==TR_DIRECT&&out.slot[1].profile[TR_DIRECT].rx_hz==145700000);
 assert(out.slot[2].mode==TR_DIRECT&&out.slot[2].profile[TR_DIRECT].rx_hz==145750000&&out.selected==2);
 assert(!tr_v3_flash_range(0x00AFFF,1));assert(!tr_v3_flash_range(0x00EFFF,2));assert(!tr_v3_flash_range(0x010000,1));
 return 0;
}
