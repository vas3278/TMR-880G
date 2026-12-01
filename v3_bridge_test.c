#include "../platforms/uvk6-v3/storage_bridge.c"
#include "../platforms/uvk6-v3/nor_store.c"
#include <assert.h>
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
 return 0;
}
