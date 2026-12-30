#include "bsp_rf.h"
#include <assert.h>
#include <stdio.h>
typedef struct {uint32_t g[6][12],crm[64],word;unsigned bits,selected,reads,delays,falls,long_delays,resets,ignore_reg;uint16_t reply,regs[128];bool map,air_only;} fixture;
static unsigned port(uint32_t a){return (a-0x40020000u)/0x400u;}
static uint32_t rd(void *c,uint32_t a){fixture *f=c;if(a>=0x40023800u)return f->crm[(a-0x40023800u)/4];unsigned p=port(a),o=(a-0x40020000u)%0x400u;assert(p<6&&o<48);if(p==2&&o==0x10&&f->selected){unsigned bit=f->selected==1?9:6;assert(f->reads<16&&f->falls==f->reads+1);unsigned addr=f->word&127u;if(f->air_only)assert(addr!=0x7e&&addr!=0x54&&addr!=0x55&&addr!=0x75);uint16_t reply=f->map?f->regs[f->word&127u]:f->reply;return ((reply>>(15-f->reads++))&1u)<<bit;}return f->g[p][o/4];}
static void wr(void *c,uint32_t a,uint32_t v){fixture *f=c;if(a>=0x40023800u){f->crm[(a-0x40023800u)/4]=v;return;}unsigned p=port(a),o=(a-0x40020000u)%0x400u;assert(p<6&&o<48);if(o==0x18||o==0x28){if(o==0x18)f->g[p][5]|=v;else f->g[p][5]&=~v;
 unsigned sel=p==0&&(v&0x100)?1:p==2&&(v&0x80)?2:0;
 if(sel){if(o==0x28){f->selected=sel;f->bits=0;f->word=0;f->reads=0;f->falls=0;}else {if(f->map&&f->selected==1&&f->bits==24){unsigned reg=(f->word>>16)&127u;if(f->air_only)assert(reg!=0x7e&&reg!=0x54&&reg!=0x55&&reg!=0x75);uint16_t value=(uint16_t)f->word;if(reg==0&&value==0x8000u){assert(f->regs[0x36]==0x007f&&!f->regs[0x30]&&!f->regs[0x33]);f->resets++;}if(!f->ignore_reg||reg!=f->ignore_reg)f->regs[reg]=value;}f->selected=0;}}
 if(o==0x28&&((f->selected==1&&p==5&&(v&0x40))||(f->selected==2&&p==2&&(v&0x100)))){unsigned bit=f->selected==1?9:6;if((f->g[2][0]>>(2*bit)&3u)==0)f->falls++;}
 if(o==0x18&&((f->selected==1&&p==5&&(v&0x40))||(f->selected==2&&p==2&&(v&0x100)))){unsigned bit=f->selected==1?9:6;if((f->g[2][0]>>(2*bit)&3u)==1){f->word=(f->word<<1)|((f->g[2][5]>>bit)&1u);f->bits++;}}
 }else f->g[p][o/4]=v;}
static void delay(void *c,unsigned us){fixture *f=c;assert(us>=3);f->delays++;if(us==10000u)f->long_delays++;}
static fixture *service_fixture;
static unsigned service_calls;
static void idle_service(void){
 assert(service_fixture&&!service_fixture->selected); /* never inside CS */
 service_calls++;
}
int main(void){fixture f={0};bsp_mmio m={&f,rd,wr};bsp_rf r;assert(bsp_rf_prepare(&r,&m,delay)<0);
 assert(!bsp_mmio_low(&m,0,0x10));assert(!bsp_mmio_low(&m,1,0x800));assert(!bsp_mmio_low(&m,2,0x8030));assert(!bsp_mmio_low(&m,5,0x100));assert(!bsp_rf_prepare(&r,&m,delay));
 assert(bsp_rf_off_write(&r,0,0x30,1)<0);service_fixture=&f;r.idle_service=idle_service;
 assert(!bsp_rf_off_write(&r,0,0x36,0x7f));assert(service_calls==1);assert(f.bits==24&&f.word==0x36007f&&!f.selected);
 f.reply=0xa55a;uint16_t v=0;assert(!bsp_rf_read(&r,1,0x33,&v));assert(service_calls==2);assert(v==0xa55a&&f.word==0xb3&&f.bits==8&&f.reads==16&&!f.selected);assert(!bsp_rf_tx_prepare(&r)&&!bsp_rf_tx_guard(&r));
 assert(bsp_rf_tx_write(&r,0x33,0x10)<0&&bsp_rf_tx_write(&r,0x36,0xff)<0&&bsp_rf_tx_write(&r,0x30,0xbff1)<0);
 assert(!bsp_rf_tx_write(&r,0x33,8)&&f.word==0x330008);
 assert(!bsp_rf_tx_write(&r,0x36,0x5cff)&&f.word==0x365cff);
 f.g[5][5]|=1;assert(bsp_rf_tx_guard(&r)<0&&bsp_rf_tx_write(&r,0x36,0x5cff)<0);f.g[5][5]&=~1u;
 f.g[2][5]|=8;assert(bsp_rf_tx_guard(&r)<0&&bsp_rf_tx_write(&r,0x33,8)<0);f.g[2][5]&=~8u;
 assert(!bsp_rf_tx_guard(&r));
 f.map=true;f.g[0][5]|=0x10; /* display already lit, not an RF gate */
 f.regs[0x3b]=0x1234;f.regs[0x3c]=0x4560;f.regs[0x31]=8;
 assert(!bsp_rf_cold_init(&r)&&f.resets==1&&f.long_delays==3);
 assert(f.regs[0x3b]==0x5880&&(f.regs[0x3c]&0xffc0)==0x4f80);
 assert(f.regs[0x3d]==0x2aab&&f.regs[0x3e]==0xa037&&f.regs[0x37]==0x1d0f);
 assert(f.regs[0x36]==0x007f&&!f.regs[0x30]&&!f.regs[0x33]);
 f.g[2][5]|=0x8000;assert(bsp_rf_cold_init(&r)<0&&f.resets==1);f.g[2][5]&=~0x8000u;
 f.regs[0x2b]=0x0040;f.regs[0x31]=8;f.regs[0x43]=0x4048;f.regs[0x48]=0xb0a8;f.regs[0x4b]=0x7100;
 for(unsigned g=0;g<16;g++){assert(!bsp_rf_rx_write(&r,0x48,(uint16_t)(0xb0a0u|g)));assert(!bsp_rf_rx_read(&r,0x48,&v)&&v==(0xb0a0u|g));}
 assert(bsp_rf_rx_write(&r,0x48,0xb0b0)<0&&bsp_rf_rx_write(&r,0x48,0xb2e8)<0);
 bsp_rf_ais_state saved={0};assert(!bsp_rf_ais_begin(&r,&saved)&&saved.saved);
 for(unsigned profile=1;profile<3;profile++)for(unsigned wide=0;wide<2;wide++){
  f.regs[0x30]=0xbff1;f.regs[0x33]=0x10;
  f.regs[0x43]=BSP_RF_AIS_BW_STOCK;
  assert(!bsp_rf_ais_config(&r,&saved,profile,wide!=0));
  assert(f.regs[0x43]==(wide?BSP_RF_AIS_BW_WIDE:BSP_RF_AIS_BW_STOCK));
  assert(f.regs[0x2b]==0x0740&&f.regs[0x31]==0);
  assert(f.regs[0x30]==(profile==2?0xbef1:0xbff1)&&(f.g[5][5]&0x100));
  assert(f.regs[0x36]==0x007f&&!(f.g[2][5]&0x8030)&&!(f.g[1][5]&0x800));
 }
 assert(bsp_rf_ais_gain(&r,&saved,7)<0);
 f.regs[0x30]=0xbff1;assert(bsp_rf_ais_config_gain(&r,&saved,2,true,7)<0&&f.regs[0x30]==0xbff1);
 unsigned before=f.delays;assert(!bsp_rf_ais_config_gain(&r,&saved,2,true,18));unsigned combined=f.delays-before;
 f.regs[0x30]=0xbff1;before=f.delays;assert(!bsp_rf_ais_config(&r,&saved,2,true)&&!bsp_rf_ais_gain(&r,&saved,18));assert(f.delays-before>combined);
 f.regs[0x30]=0xbff1;f.ignore_reg=0x48;assert(bsp_rf_ais_config_gain(&r,&saved,2,true,12)<0);f.ignore_reg=0;
 for(unsigned db=0;db<=24;db+=6){
  assert(!bsp_rf_ais_gain(&r,&saved,db));
  assert(f.regs[0x48]==0xb0a8u+32u*db&&f.regs[0x4b]==0x7120);
 }
 assert(!bsp_rf_ais_gain(&r,&saved,18)&&f.regs[0x48]==0xb2e8);
 f.ignore_reg=0x48;assert(bsp_rf_ais_gain(&r,&saved,12)<0);f.ignore_reg=0;
 f.regs[0x4b]=0x7100;f.ignore_reg=0x4b;assert(bsp_rf_ais_gain(&r,&saved,18)<0);f.ignore_reg=0;
 assert(!bsp_rf_ais_gain(&r,&saved,18));
 assert(bsp_rf_rx_write(&r,0x43,BSP_RF_AIS_BW_WIDE)<0);
 assert(!bsp_rf_rx_audio(&r,false));f.regs[0x30]=0;
 assert(!bsp_rf_ais_end(&r,&saved)&&!saved.saved&&f.regs[0x2b]==0x0040&&f.regs[0x31]==8&&f.regs[0x43]==0x4048&&f.regs[0x48]==0xb0af&&f.regs[0x4b]==0x7100);
 f.air_only=true; bsp_rf_air_state ar={0};TrAirSettings cfg=tr_air_defaults();uint16_t actual[BSP_RF_AIR_REGS];
 f.regs[0x33]=0;f.regs[0x7e]=0x1236;f.regs[0x54]=0x9009;f.regs[0x55]=0x31a9;f.regs[0x75]=0xf50b;
 f.regs[0x47]=0x6040;assert(tr_air_get(&cfg,TR_AIR_GAIN)==18&&tr_air_valid(&cfg));
 assert(!bsp_rf_air_begin(&r,&ar));f.regs[0x30]=0xbff1;f.regs[0x33]=0x10;
 assert(!bsp_rf_air_config(&r,&ar,&cfg,actual));
 assert(f.regs[0x48]==0xb2e8&&f.regs[0x43]==0x7e28&&f.regs[0x2b]==0x0740&&f.regs[0x4b]==0x7120);
 assert(actual[3]==0xb2e8&&actual[10]==0xbef1&&actual[11]==0x10);
 cfg.hz=433500000;cfg.mode=1;cfg.alc=1;cfg.hpf=1;cfg.lpf=1;cfg.deemph=1;
 f.regs[0x30]=0xbff1;f.regs[0x33]=0x20;
 assert(!bsp_rf_air_config(&r,&ar,&cfg,actual));
 assert(f.regs[0x4b]==0x7100&&f.regs[0x2b]==0x40);
 for(unsigned i=5;i<=8;i++)assert(actual[i]==0xffffu);
 assert(actual[9]==0x6140&&actual[11]==0x20);
 f.ignore_reg=0x48;cfg.gain=10;assert(bsp_rf_air_config(&r,&ar,&cfg,actual)==-0x248);f.ignore_reg=0;
 assert(bsp_rf_air_end(&r,&ar)<0&&ar.saved);f.regs[0x30]=f.regs[0x33]=0;
 assert(!bsp_rf_air_end(&r,&ar)&&!ar.saved);
 assert(f.regs[0x7e]==0x1236&&f.regs[0x54]==0x9009&&f.regs[0x55]==0x31a9&&f.regs[0x75]==0xf50b&&f.regs[0x47]==0x6040);
 assert(f.regs[0x36]==0x007f&&!(f.g[2][5]&0x8030)&&!(f.g[1][5]&0x800));
 puts("PASS: universal air RF gain, filters, UHF route, readback failure and complete restoration");
 assert(service_calls>100);puts("PASS: bounded idle service after complete RF register words");
 puts("PASS: A/B bus framing, cold reset/reference 26MHz, PA off, TX guard, AIS profiles, audio route and RF restore");
}

