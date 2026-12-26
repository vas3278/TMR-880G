#include "../platforms/uvk6-v3/flash_layout.h"
#include "storage.h"
#include "user_store.h"
#include <assert.h>
#include <string.h>
static uint8_t mem[4*TR_V3_SECTOR],saved[sizeof mem];
static unsigned writes,limit;
static void rd(void *ctx,uint32_t a,uint8_t *p,unsigned n){(void)ctx;assert(tr_v3_flash_range(a,n));memcpy(p,mem+a-TR_V3_SETTINGS_A,n);}
static void wr(void *ctx,uint32_t a,const uint8_t *p){(void)ctx;assert(tr_v3_flash_range(a,8));if(writes++<limit)memcpy(mem+a-TR_V3_SETTINGS_A,p,8);}
static TrStorage storage(void){return (TrStorage){.read=rd,.write8=wr,.rx_addr={TR_V3_SETTINGS_A,TR_V3_SETTINGS_B},.user_addr={TR_V3_USERS_A,TR_V3_USERS_B}};}
int main(void){
 assert(TR_USER_BANK_SIZE<=TR_V3_SECTOR);
 assert(!tr_v3_flash_range(0x10000,8));assert(!tr_v3_flash_range(0xEFFF,8));assert(!tr_v3_flash_range(UINT32_MAX,8));assert(!tr_v3_flash_range(0xBFFF,8));
 static TrState s,out;memset(mem,255,sizeof mem);TrStorage st=storage();
 s.user_count=1;s.users[0].rx_hz=145620000;s.users[0].tx_hz=145620000;
 limit=UINT32_MAX;assert(tr_storage_user_save(&st,&s));memcpy(saved,mem,sizeof mem);
 s.users[0].rx_hz=156800000;
 for(unsigned cut=0;cut<=9;cut++){
  memcpy(mem,saved,sizeof mem);writes=0;limit=cut;TrStorage a=storage();memset(&out,0,sizeof out);tr_storage_user_load(&a,&out);
  bool ok=tr_storage_user_save(&a,&s);TrStorage b=storage();memset(&out,0,sizeof out);tr_storage_user_load(&b,&out);
  assert(out.user_count==1);assert(out.users[0].rx_hz==(ok?156800000u:145620000u));
 }
 return 0;
}
