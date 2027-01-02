/* Host model of actual 2 KiB erase pages, 32-bit NOR programming, reset
 * at each foreground operation; no target or factory data access. */
#include "tmr_store.h"
#include "../../triple/plans.h"
#include "../../triple/user_store.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef struct {uint32_t words[RT_NV_BYTES/4];unsigned erases[RT_NV_BYTES/RT_NV_PAGE],programs;int fail;} Flash;
static Flash flash,baseline;
static RtNv n,boot;
static TrState s,restored;
static int read32(void *c,uint32_t off,uint32_t *v){
 Flash *f=c;assert(!(off&3u)&&off<RT_NV_BYTES);*v=f->words[off/4];return 0;
}
static int program32(void *c,uint32_t off,uint32_t v){
 Flash *f=c;assert(!(off&3u)&&off<RT_NV_BYTES&&f->words[off/4]==UINT32_MAX);
 if(f->fail==1){f->words[off/4]=v|0x80000000u;return -1;} /* torn word */
 f->words[off/4]=v;f->programs++;return 0;
}
static int erase(void *c,uint32_t off){
 Flash *f=c;assert(!(off&(RT_NV_PAGE-1u))&&off<RT_NV_BYTES);
 if(f->fail==2){memset(f->words+off/4,0xff,RT_NV_PAGE/2);return -1;} /* torn erase */
 memset(f->words+off/4,0xff,RT_NV_PAGE);f->erases[off/RT_NV_PAGE]++;return 0;
}
static RtNvIO io(Flash *f){return (RtNvIO){f,read32,program32,erase};}
static void defaults(TrState *x){
 tr_init(x);assert(tr_install_builtin_plans(x));
 x->selected=0;assert(tr_channel_select(x,6));
 x->selected=1;x->slot[1].mode=TR_RIVER;assert(tr_channel_select(x,22));
 x->selected=2;assert(tr_direct_commit(x,145620000));x->selected=0;
 x->language=1;tr_mic_configure(x,8,4);
}
static void blank(void){memset(&flash,0,sizeof flash);memset(flash.words,0xff,sizeof flash.words);}
static void start(void){defaults(&s);assert(rt_nv_open(&n,io(&flash),&s));}
static void restart(void){defaults(&restored);assert(rt_nv_open(&boot,io(&flash),&restored));}
static void save(bool force){
 assert(rt_nv_snapshot(&n,&s));int e=rt_nv_begin(&n,force);assert(e>=0);
 if(!e){unsigned calls=0;do{assert(++calls<500u);e=rt_nv_step(&n);}while(!e);assert(e==1);}
}
static void select_new(TrState *x){
 x->selected=0;assert(tr_channel_select(x,16));
 x->selected=1;assert(tr_channel_select(x,5));
 x->selected=2;assert(tr_direct_commit(x,433500000));
 x->slot[2].rx_enabled=false;x->slot[2].sql=8;x->language=0;
 x->default_power=TR_HIGH;x->power=TR_HIGH;x->mic_level=7;x->syl=true;
 assert(tr_set_step(x,25000));x->selected=1;
}
static void assert_new(const TrState *x){
 assert(x->slot[0].profile[TR_MARINE].rx_hz==156800000);
 assert(x->slot[1].profile[TR_RIVER].rx_hz==300200000);
 assert(x->slot[2].mode==TR_DIRECT&&x->slot[2].profile[TR_DIRECT].rx_hz==433500000);
 assert(!x->slot[2].rx_enabled&&x->slot[2].sql==8&&x->language==0&&x->selected==1);
 assert(x->default_power==TR_HIGH&&x->mic_level==7&&x->syl&&x->slot[0].step_hz==25000);
}
static void basic(void){
 blank();start();assert(!n.have);save(false);assert(!flash.programs);
 select_new(&s);save(false);assert(n.have);unsigned writes=flash.programs;
 save(true);assert(flash.programs==writes);restart();assert_new(&restored);
 puts("PASS: fixed channels, VFO, mode, selection, SQL, RX enable, language, mic and settings survive reboot; unchanged writes zero");
}
static void light_duration(void){
 blank();start();assert(s.light_time==120u);
 /* Existing explicit 20 s setting survives, even when default changes. */
 s.light_time=20u;save(false);restart();assert(restored.light_time==20u);
 s.light_time=300u;save(false);restart();assert(restored.light_time==300u);
 uint8_t packed[64];tr_store_encode(packed,&s,1u);
 for(unsigned seconds=5u;seconds<=300u;seconds+=5u){
  s.light_time=(uint16_t)seconds;tr_store_encode(packed,&s,1u);
  assert(tr_store_decode(packed,&restored)&&restored.light_time==seconds);
 }
 packed[8]&=3u;tr_store_put(packed+60,4,tr_store_crc(packed));
 assert(tr_store_decode(packed,&restored)&&restored.light_time==120u);
 packed[8]|=61u<<2;tr_store_put(packed+60,4,tr_store_crc(packed));
 assert(!tr_store_decode(packed,&restored));
 puts("PASS: backlight 5..300 s packed roundtrip, legacy explicit value, default and invalid duration");
}
static void users(void){
 blank();start();select_new(&s);
 for(unsigned i=0;i<TR_USER_MAX;i++){
  TrUserChannel u={.rx_hz=145600000u+i*10000u,.tx_hz=145000000u+i*10000u,.mod=TR_FMN,.rx_type=1,.rx_code=12,.tx_type=3,.tx_code=7,.roger=2};
  snprintf(u.name,sizeof u.name,"CH%02uLONG",i);
  assert(tr_user_save(&s,i,&u));
  assert(strlen(s.users[i].name)==TR_USER_NAME_MAX&&s.users[i].name[TR_USER_NAME_MAX]==0);
 }
 assert(tr_user_select(&s,0,63));assert(tr_user_select(&s,1,16));assert(tr_user_select(&s,2,0));
 s.slot[0].sql=9;s.slot[1].rx_enabled=false;save(false);restart();
 assert(restored.user_count==64&&restored.slot[0].mode==TR_MEMORY&&restored.slot[0].user_index==63);
 assert(restored.slot[1].user_index==16&&!restored.slot[1].rx_enabled&&restored.slot[0].sql==9);
 for(unsigned i=0;i<64;i++){
  assert(!strcmp(restored.users[i].name,s.users[i].name)&&restored.users[i].rx_hz==s.users[i].rx_hz);
  assert(restored.users[i].tx_hz==s.users[i].tx_hz&&restored.users[i].tx_type==3&&restored.users[i].rx_type==1);
 }
 /* Delete active channel: mode and table must be committed together. */
 assert(tr_user_delete(&s,16));save(false);restart();
 assert(restored.user_count==63&&restored.slot[1].mode==TR_DIRECT&&restored.slot[0].user_index==62);
 assert(restored.slot[0].user.rx_hz==s.slot[0].user.rx_hz);
 puts("PASS: 64 full-length named channels, split frequencies, CSS, deletion and current memory selections atomic");
}
static void legacy_names(void){
 blank();start();
 TrUserChannel u={.name="ABCDEFGH",.rx_hz=145600000,.tx_hz=145000000,.mod=TR_FMN,.rx_type=1,.rx_code=12};
 assert(tr_user_save(&s,0,&u));save(false);
 /* Construct a CRC-valid old journal entry with all eight name bytes. */
 uint8_t raw[RT_NV_FIXED+TR_USER_RECORD];
 for(unsigned i=0;i<sizeof raw;i+=4)tr_store_put(raw+i,4,flash.words[(n.active+i)/4]);
 memcpy(raw+RT_NV_FIXED,"ABCDEFGH",8);
 uint32_t crc=tr_user_crc_add(~0u,raw+4,8);
 crc=tr_user_crc_add(crc,raw+16,60);crc=tr_user_crc_add(crc,raw+80,60);
 crc=~tr_user_crc_add(crc,raw+RT_NV_FIXED,TR_USER_RECORD);tr_store_put(raw+12,4,crc);
 for(unsigned i=0;i<sizeof raw;i+=4)flash.words[(n.active+i)/4]=tr_store_get(raw+i,4);
 restart();
 assert(boot.have&&restored.user_count==1&&strlen(restored.users[0].name)==TR_USER_NAME_MAX);
 assert(!strncmp(restored.users[0].name,"ABCDEFGH",TR_USER_NAME_MAX));
 assert(restored.users[0].rx_hz==u.rx_hz&&restored.users[0].tx_hz==u.tx_hz&&restored.users[0].rx_code==u.rx_code);
 assert(restored.slot[restored.selected].mode==TR_MEMORY&&!strcmp(restored.slot[restored.selected].user.name,restored.users[0].name));
 puts("PASS: legacy eight-byte names reload from CRC-valid journal with platform limit; RF fields unchanged");
}
static void cut_test(void){
 blank();start();save(true);baseline=flash;
 /* Power loss after every operation, including the final magic. */
 for(unsigned cut=0;cut<=RT_NV_FIXED/4;cut++){
  flash=baseline;start();select_new(&s);assert(rt_nv_snapshot(&n,&s)&&rt_nv_begin(&n,false)==0);
  unsigned i;int e=0;for(i=0;i<cut&&!e;i++)e=rt_nv_step(&n);
  assert(e>=0);restart();
  if(e==1)assert_new(&restored);else assert(restored.slot[0].profile[TR_MARINE].rx_hz==156300000);
  /* The interrupted tail cannot prevent a subsequent save. */
  n=boot;s=restored;select_new(&s);save(false);restart();assert_new(&restored);
 }
 /* Interrupted programming (not just a clean power cut at a boundary). */
 flash=baseline;start();select_new(&s);assert(rt_nv_snapshot(&n,&s)&&rt_nv_begin(&n,false)==0);
 flash.fail=1;assert(rt_nv_step(&n)<0);flash.fail=0;restart();
 assert(restored.slot[0].profile[TR_MARINE].rx_hz==156300000);
 /* Corrupt a committed newest record; older record remains readable. */
 flash=baseline;start();select_new(&s);save(false);flash.words[(n.active+32)/4]^=1;restart();
 assert(restored.slot[0].profile[TR_MARINE].rx_hz==156300000);
 /* Torn very first write: an empty second page can be used after reboot. */
 blank();start();select_new(&s);assert(rt_nv_snapshot(&n,&s)&&rt_nv_begin(&n,false)==0);
 assert(rt_nv_step(&n)==0);restart();assert(!boot.have);
 n=boot;s=restored;select_new(&s);save(false);restart();assert_new(&restored);
 puts("PASS: power loss after every program step, torn first save, corrupt newest CRC, recovery/append");
}
static void rotation(void){
 blank();start();save(true);
 for(unsigned i=0;i<400;i++){
  s.selected=0;assert(tr_channel_select(&s,i&1?6:16));save(false);
  if(i%11==0){restart();assert(restored.slot[0].profile[TR_MARINE].rx_hz==s.slot[0].profile[TR_MARINE].rx_hz);}
 }
 unsigned total=0;for(unsigned i=0;i<RT_NV_BYTES/RT_NV_PAGE;i++){assert(flash.erases[i]>0);total+=flash.erases[i];}
 assert(total<40); /* compact append records, not one erase per change */
 /* Force rollover, simulate an interrupted erase of a non-active page. */
 do{s.selected=0;assert(tr_tune(&s,1));assert(rt_nv_snapshot(&n,&s));assert(rt_nv_begin(&n,false)==0);
  if(n.erase_pending)break;
  while(n.writing)assert(rt_nv_step(&n)>=0);
 }while(1);
 restart();uint32_t last=restored.slot[0].profile[TR_MARINE].rx_hz;
 flash.fail=2;assert(rt_nv_step(&n)<0);flash.fail=0;restart();
 assert(restored.slot[0].profile[TR_MARINE].rx_hz==last);
 n=boot;s=restored;assert(tr_tune(&s,1));save(false);restart();
 assert(restored.slot[0].profile[TR_MARINE].rx_hz==s.slot[0].profile[TR_MARINE].rx_hz);
 /* No first-boot erasure of unidentified occupied pages. */
 blank();memset(flash.words,0,sizeof flash.words);start();select_new(&s);
 assert(rt_nv_snapshot(&n,&s)&&rt_nv_begin(&n,false)<0&&!flash.programs);
 puts("PASS: 8-page wear rotation, interrupted erase recovery, unidentified area never erased on first boot");
}
static void rx_gain(void){
 blank();start();assert(s.rx_dac_gain==8);
 for(unsigned g=0;g<=15;g++){s.rx_dac_gain=(uint8_t)g;save(false);restart();assert(restored.rx_dac_gain==g);}
 /* Legacy records with no marker must retain default 8, not 0. */
 uint8_t raw[RT_NV_FIXED];
 for(unsigned i=0;i<sizeof raw;i+=4)tr_store_put(raw+i,4,flash.words[(n.active+i)/4]);
 raw[80+59]=0;tr_store_put(raw+80+60,4,tr_store_crc(raw+80));
 uint32_t crc=tr_user_crc_add(~0u,raw+4,8);crc=tr_user_crc_add(crc,raw+16,60);crc=~tr_user_crc_add(crc,raw+80,60);tr_store_put(raw+12,4,crc);
 for(unsigned i=0;i<sizeof raw;i+=4)flash.words[(n.active+i)/4]=tr_store_get(raw+i,4);
 restart();assert(boot.have&&restored.rx_dac_gain==8);
 puts("PASS: voice DAC gain 0..15 persisted, old journal defaults to 8");
}
static void ais_settings(void){
 blank();start();assert(s.ais.wide&&!s.ais.band[1].filter&&s.ais.band[1].noise_limit==75&&s.ais.sql==3&&s.ais.rx_mode==TR_AIS_RX_DEFAULT&&s.ais.range==TR_AIS_RANGE_AUTO&&s.ais.gain==TR_AIS_GAIN_18);s.ais.gain=TR_AIS_GAIN_24;s.ais.sql=9;s.ais.rx_mode=TR_AIS_RX_B;s.ais.range=5;
 assert(tr_ais_set(&s.ais,TR_AIS_MENU_BAND,0)&&tr_ais_set(&s.ais,TR_AIS_MENU_NOISE,70));
 assert(tr_ais_set(&s.ais,TR_AIS_MENU_TAP0,-210)&&tr_ais_set(&s.ais,TR_AIS_MENU_FILTER,1));
 assert(!tr_ais_set(&s.ais,TR_AIS_MENU_TAP2,-1000));save(false);restart();
 assert(restored.ais.sql==9&&restored.ais.rx_mode==TR_AIS_RX_B&&restored.ais.range==5&&restored.ais.gain==TR_AIS_GAIN_24&&!restored.ais.wide&&restored.ais.band[0].filter&&restored.ais.band[0].noise_limit==70&&restored.ais.band[0].tap[0]==-210);
 assert(tr_ais_set(&s.ais,TR_AIS_MENU_RESET,1));s.ais.sql=0;s.ais.rx_mode=TR_AIS_RX_A;s.ais.range=0;save(false);restart();
 assert(restored.ais.sql==0&&restored.ais.rx_mode==TR_AIS_RX_A&&restored.ais.range==0&&!restored.ais.wide&&!restored.ais.band[0].filter&&restored.ais.band[0].noise_limit==55&&restored.ais.band[0].tap[0]==-208&&restored.ais.band[1].tap[0]==-209);
 /* Simulate a pre-gain, CRC-valid journal. Existing AIS settings survive
    with the new measured +18 dB default, rather than a zeroed gain. */
 uint8_t raw[RT_NV_FIXED];
 for(unsigned i=0;i<sizeof raw;i+=4)tr_store_put(raw+i,4,flash.words[(n.active+i)/4]);
 raw[80+57]=raw[80+58]=0;
#ifdef RT_AIS_MONO
 raw[80+54]=TR_AIS_RX_SMART; /* valid older firmware, not corrupt storage */
#endif
 tr_store_put(raw+80+60,4,tr_store_crc(raw+80));
 uint32_t crc=tr_user_crc_add(~0u,raw+4,8);
 crc=tr_user_crc_add(crc,raw+16,60);crc=~tr_user_crc_add(crc,raw+80,60);tr_store_put(raw+12,4,crc);
 for(unsigned i=0;i<sizeof raw;i+=4)flash.words[(n.active+i)/4]=tr_store_get(raw+i,4);
 restart();assert(boot.have&&restored.ais.gain==TR_AIS_GAIN_18&&restored.ais.sql==0&&restored.ais.range==0);
 #ifdef RT_AIS_MONO
 assert(restored.ais.rx_mode==TR_AIS_RX_A&&restored.ais.band[0].tap[0]==-208);
 puts("PASS: legacy SMART journal migrates only channel to A");
#endif
 puts("PASS: AIS bandwidth, filter, gain persisted and old journal defaults to +18 dB");
}
int main(void){
#ifdef RT_AIS_UNIFIED
 blank();start();s.settle_ms=7;s.syl_settle_ms=13;save(false);restart();
 assert(restored.settle_ms==13&&restored.syl_settle_ms==13);
 s.settle_ms=s.syl_settle_ms=5;save(false);restart();
 assert(restored.settle_ms==10&&restored.syl_settle_ms==10);
 puts("PASS: one common SETTLE migrated without reducing safe interval");
#endif
 basic();rx_gain();ais_settings();light_duration();users();legacy_names();cut_test();rotation();
}

