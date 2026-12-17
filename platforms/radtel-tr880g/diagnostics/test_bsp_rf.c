#include "bsp_rf.h"
#include <assert.h>
#include <stdio.h>
typedef struct {uint32_t g[6][12],crm[64],word;unsigned bits,selected,reads,delays,falls,long_delays,resets;uint16_t reply,regs[128];bool map;} fixture;
static unsigned port(uint32_t a){return (a-0x40020000u)/0x400u;}
static uint32_t rd(void *c,uint32_t a){fixture *f=c;if(a>=0x40023800u)return f->crm[(a-0x40023800u)/4];unsigned p=port(a),o=(a-0x40020000u)%0x400u;assert(p<6&&o<48);if(p==2&&o==0x10&&f->selected){unsigned bit=f->selected==1?9:6;assert(f->reads<16&&f->falls==f->reads+1);uint16_t reply=f->map?f->regs[f->word&127u]:f->reply;return ((reply>>(15-f->reads++))&1u)<<bit;}return f->g[p][o/4];}
static void wr(void *c,uint32_t a,uint32_t v){fixture *f=c;if(a>=0x40023800u){f->crm[(a-0x40023800u)/4]=v;return;}unsigned p=port(a),o=(a-0x40020000u)%0x400u;assert(p<6&&o<48);if(o==0x18||o==0x28){if(o==0x18)f->g[p][5]|=v;else f->g[p][5]&=~v;
 unsigned sel=p==0&&(v&0x100)?1:p==2&&(v&0x80)?2:0;
 if(sel){if(o==0x28){f->selected=sel;f->bits=0;f->word=0;f->reads=0;f->falls=0;}else {if(f->map&&f->selected==1&&f->bits==24){unsigned reg=(f->word>>16)&127u;uint16_t value=(uint16_t)f->word;if(reg==0&&value==0x8000u){assert(f->regs[0x36]==0x007f&&!f->regs[0x30]&&!f->regs[0x33]);f->resets++;}f->regs[reg]=value;}f->selected=0;}}
 if(o==0x28&&((f->selected==1&&p==5&&(v&0x40))||(f->selected==2&&p==2&&(v&0x100)))){unsigned bit=f->selected==1?9:6;if((f->g[2][0]>>(2*bit)&3u)==0)f->falls++;}
 if(o==0x18&&((f->selected==1&&p==5&&(v&0x40))||(f->selected==2&&p==2&&(v&0x100)))){unsigned bit=f->selected==1?9:6;if((f->g[2][0]>>(2*bit)&3u)==1){f->word=(f->word<<1)|((f->g[2][5]>>bit)&1u);f->bits++;}}
 }else f->g[p][o/4]=v;}
static void delay(void *c,unsigned us){fixture *f=c;assert(us>=3);f->delays++;if(us==10000u)f->long_delays++;}
int main(void){fixture f={0};bsp_mmio m={&f,rd,wr};bsp_rf r;assert(bsp_rf_prepare(&r,&m,delay)<0);
 assert(!bsp_mmio_low(&m,0,0x10));assert(!bsp_mmio_low(&m,1,0x800));assert(!bsp_mmio_low(&m,2,0x8030));assert(!bsp_mmio_low(&m,5,0x100));assert(!bsp_rf_prepare(&r,&m,delay));
 assert(bsp_rf_off_write(&r,0,0x30,1)<0);assert(!bsp_rf_off_write(&r,0,0x36,0x7f));assert(f.bits==24&&f.word==0x36007f&&!f.selected);
 f.reply=0xa55a;uint16_t v=0;assert(!bsp_rf_read(&r,1,0x33,&v));assert(v==0xa55a&&f.word==0xb3&&f.bits==8&&f.reads==16&&!f.selected);assert(!bsp_rf_tx_prepare(&r)&&!bsp_rf_tx_guard(&r));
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
 f.regs[0x2b]=0x0040;f.regs[0x31]=8;
 bsp_rf_ais_state saved={0};assert(!bsp_rf_ais_begin(&r,&saved)&&saved.saved);
 for(unsigned profile=0;profile<3;profile++){
  f.regs[0x30]=0xbff1;f.regs[0x33]=0x10;
  assert(!bsp_rf_ais_config(&r,&saved,profile));
  assert(f.regs[0x2b]==(profile?0x0740:0x0040)&&f.regs[0x31]==(profile?0:8));
  assert(f.regs[0x30]==(profile==2?0xbef1:0xbff1)&&(f.g[5][5]&0x100));
  assert(f.regs[0x36]==0x007f&&!(f.g[2][5]&0x8030)&&!(f.g[1][5]&0x800));
 }
 assert(!bsp_rf_rx_audio(&r,false));f.regs[0x30]=0;
 assert(!bsp_rf_ais_end(&r,&saved)&&!saved.saved&&f.regs[0x2b]==0x0040&&f.regs[0x31]==8);
 puts("PASS: A/B bus framing, cold reset/reference 26MHz, PA off, TX guard, AIS profiles, audio route and RF restore");
}
