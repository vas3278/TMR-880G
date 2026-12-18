/* Host regression of actual panel driver MMIO paths, not a second implementation. */
#include "bsp_panel.h"
#include "bsp_target.h"
#include "bsp_clock.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define CRM 0x40023800u
#define PA 0x40020000u
#define PB 0x40020400u
#define PC 0x40020800u
#define PD 0x40020c00u
#define ADC 0x40012000u
#define COM 0x40012304u
#define TIM 0x40000400u
#define DMA 0x40026000u
static struct {
 uint32_t crm[64],gpio[4][16],adc[64],common,tim[32],dma[80];
 unsigned reset_asserts,reset_releases,conversions;
 unsigned deny_d,deny_adc,deny_reset,hold_reset;
 uint16_t pressed;
 unsigned ptt,raw;
 unsigned residual,settle_count,sticky_rows;
} f;
static uint32_t *reg(uint32_t a){
 if(a>=CRM&&a<CRM+256)return &f.crm[(a-CRM)/4];
 if(a>=PA&&a<PD+64){unsigned p=(a-PA)/1024,o=(a-PA)%1024;assert(p<4&&o<64);return &f.gpio[p][o/4];}
 if(a>=ADC&&a<ADC+256)return &f.adc[(a-ADC)/4];
 if(a==COM)return &f.common;
 if(a>=TIM&&a<TIM+128)return &f.tim[(a-TIM)/4];
 if(a>=DMA&&a<DMA+320)return &f.dma[(a-DMA)/4];
 assert(!"unexpected register");return &f.common;
}
static uint32_t read(void *ctx,uint32_t a){
 (void)ctx;
 if(a==PC+0x10||a==PD+0x10){
  static const unsigned cols[]={10,2,1,0};
  uint32_t rows=15u&~(f.residual|f.sticky_rows);
  for(unsigned i=0;i<4;i++)if(!(f.gpio[1][5]&(1u<<cols[i])))rows&=~((f.pressed>>(4*i))&15u);
  return a==PC+0x10?(rows&7u)<<10:((rows>>3)&1u)<<2;
 }
 if(a==PB+0x10)return f.ptt?0:1u<<6;
 return *reg(a);
}
static void write(void *ctx,uint32_t a,uint32_t v){
 (void)ctx;
 if(a==DMA+4){f.dma[0]&=~v;return;}
 if(a==CRM+0x30&&f.deny_d)v&=~8u;
 if(a==CRM+0x44&&f.deny_adc)v&=~(1u<<8);
 if(a==CRM+0x24){
  unsigned old=(*reg(a)>>8)&1u;
  if(f.deny_reset)v&=~(1u<<8);
  if(old&&f.hold_reset)v|=1u<<8;
  unsigned now=(v>>8)&1u;
  if(!old&&now){f.reset_asserts++;memset(f.adc,0,sizeof f.adc);}
  if(old&&!now)f.reset_releases++;
 }
 if(a>=PA&&a<PD+64){
  unsigned port=(a-PA)/1024,offset=(a-PA)%1024;
  assert(f.crm[0x30/4]&(1u<<port));
  if(offset==0x18){
   if(port==1){
    static const unsigned cols[]={10,2,1,0};
    for(unsigned i=0;i<4;i++)if((v&(1u<<cols[i]))&&!(f.gpio[1][5]&(1u<<cols[i])))f.residual|=(f.pressed>>(4*i))&15u;
   }
   f.gpio[port][5]|=v;return;
  }
  if(offset==0x28){f.gpio[port][5]&=~v;return;}
 }
 if(a>=ADC&&a<ADC+256){
  assert(f.crm[0x44/4]&(1u<<8));
  assert(!(f.crm[0x24/4]&(1u<<8)));
  if(a==ADC+8){
   if(v==1){assert(f.adc[0xd0/4]==9);f.adc[0]|=0x40;}
   if(v==9||v==5)v=1;
   if(v==(1u|(1u<<30))){f.adc[0]|=2;f.adc[0x4c/4]=f.raw;f.conversions++;v=1;}
  }
  if(a==ADC){f.adc[0]&=(v|0x40u);return;}
 }
 *reg(a)=v;
}
/* Model the observed board: releasing a selected column leaves its row LOW
 * until a sufficient idle interval. Old immediate-next-column scan fails. */
void bsp_panel_test_settle(unsigned cycles){
 f.settle_count++;
 if(cycles>=1600u)f.residual=0;
}
const bsp_mmio bsp_target_mmio={0,read,write};
int bsp_watchdog_reload(const bsp_mmio *m){(void)m;return 0;}
static void reset(void){
 memset(&f,0,sizeof f);
 f.crm[0x30/4]=0x27; /* actual startup gate state, D disabled */
 f.crm[0x44/4]=0x20; /* USART6 enabled, ADC disabled */
 f.crm[0x24/4]=0x40; /* unrelated reset bit must survive */
 f.crm[0xa0/4]=1u<<15;
 f.common=0x800000;
}
static uint32_t fake_us;
static uint32_t fresh_clock(void){return ++fake_us;}
extern void bsp_panel_test_fill(uint8_t *,unsigned,uint16_t);
extern void bsp_panel_test_ais_sample(unsigned,uint16_t);
int main(void){
 _Alignas(4) uint8_t pix[32];
 for(unsigned off=0;off<=2;off+=2)for(unsigned n=0;n<=11;n++){
  memset(pix,0x55,sizeof pix);
  bsp_panel_test_fill(pix+off,n,0x2104);
  for(unsigned i=0;i<sizeof pix;i++)assert(pix[i]==(i>=off&&i<off+2*n?((i-off)&1?4:0x21):0x55));
 }
 memset(pix,0x55,sizeof pix);bsp_panel_test_fill(pix+2,9,0);
 for(unsigned i=0;i<sizeof pix;i++)assert(pix[i]==(i>=2&&i<20?0:0x55));
 assert(bsp_panel_set_clock(123)==-1);
 reset();
 assert(bsp_panel_keys_init()==0);
 assert(f.crm[0x30/4]==0x2f);
 assert((f.gpio[1][5]&0x407u)==0x407u);
 assert((f.gpio[1][1]&0x407u)==0x407u);
 assert(bsp_panel_ptt_init()==0);
 assert((f.gpio[0][0]&(3u<<18))==(1u<<18));
 f.gpio[0][5]|=0x8000u;
 bsp_panel_light(false);assert(!(f.gpio[0][5]&0x210u)&&(f.gpio[0][5]&0x8000u));
 bsp_panel_light(true);assert((f.gpio[0][5]&0x210u)==0x210u&&(f.gpio[0][5]&0x8000u));
 for(unsigned i=0;i<16;i++){
  uint16_t matrix=0;unsigned ptt=0;
  f.pressed=(uint16_t)(1u<<i);f.ptt=i&1u;
  assert(!bsp_panel_scan(&matrix,&ptt));
  assert(matrix==f.pressed&&ptt==f.ptt);
  assert(f.settle_count>=17u*(i+1));
  assert((f.gpio[1][5]&0x407u)==0x407u);
 }
 f.pressed=0;uint16_t matrix=123;unsigned ptt=0;
 assert(!bsp_panel_scan(&matrix,&ptt)&&matrix==0);
 f.sticky_rows=2;matrix=123;
 assert(bsp_panel_scan(&matrix,&ptt)==-258&&matrix==123);
 assert((f.gpio[1][5]&0x407u)==0x407u);
 f.sticky_rows=0;
 /* Async scanning while the foreground is free between deadlines. The
    physical fixture clears residual on elapsed phase time, not on select. */
 uint32_t now=0;
 for(unsigned i=0;i<16;i++){
  f.pressed=(uint16_t)(1u<<i);matrix=0;
  assert(bsp_panel_key_step(now,&matrix)==0);
  assert(bsp_panel_key_step(now+7999,&matrix)==0);
  int result=0;
  for(unsigned j=0;j<20&&!result;j++){now+=8000;f.residual=0;result=bsp_panel_key_step(now,&matrix);}
  assert(result==1&&matrix==f.pressed&&now%8000u==0);
  assert((f.gpio[1][5]&0x407u)==0x407u);
  now+=8000;
 }
 /* Key released during targeted confirm is rejected without synthetic
    release; chord likewise. */
 f.pressed=1;matrix=0x1000;
 assert(!bsp_panel_key_step(now,&matrix));
 for(unsigned j=0;j<9;j++){now+=8000;f.residual=0;assert(!bsp_panel_key_step(now,&matrix));}
 f.pressed=0;now+=8000;f.residual=0;assert(!bsp_panel_key_step(now,&matrix));
 now+=8000;f.residual=0;assert(bsp_panel_key_step(now,&matrix)==-512&&matrix==0x1000);
 now+=8000;f.pressed=0x11;assert(!bsp_panel_key_step(now,&matrix));
 int chord=0;
 for(unsigned j=0;j<12&&!chord;j++){now+=8000;f.residual=0;chord=bsp_panel_key_step(now,&matrix);}
 assert(chord==-512&&matrix==0x1000);
 now+=8000;
 f.pressed=0;f.sticky_rows=1;matrix=123;
 assert(!bsp_panel_key_step(now,&matrix));
 assert(bsp_panel_key_step(now+8000,&matrix)==-257&&matrix==123);
 f.sticky_rows=0;
 assert(!bsp_panel_set_clock(48000000u));
 f.pressed=1;matrix=0;
 now+=16000u;assert(!bsp_panel_key_step(now,&matrix));
 assert(!bsp_panel_key_step(now+47999u,&matrix));
 int result=0;
 for(unsigned j=0;j<20&&!result;j++){now+=48000;f.residual=0;result=bsp_panel_key_step(now,&matrix);}
 assert(result==1&&matrix==1);
 assert(!bsp_panel_set_clock(8000000u));
 assert(!bsp_panel_adc_init());
 assert(f.crm[0x44/4]==0x120&&f.crm[0x24/4]==0x40);
 assert(f.reset_asserts==1&&f.reset_releases==1);
 assert(!(f.crm[0xa0/4]&(1u<<15)));
 assert((f.common&0x8f0000u)==0xe0000u);
 assert(f.adc[0xd0/4]==9&&f.adc[0x34/4]==12);
 unsigned raw;f.raw=1732;assert(!bsp_panel_adc(&raw)&&raw==1732);
 f.raw=4095;assert(!bsp_panel_adc(&raw)&&raw==4095&&f.conversions==2);
 f.raw=1310;assert(bsp_panel_adc_step(0,&raw)==0);assert(bsp_panel_adc_step(100,&raw)==1&&raw==1310);
 /* A conversion started before a long RF operation contains an OLD value.
    Fresh read must discard it and acquire current pin value. */
 f.raw=1310;assert(bsp_panel_adc_step(200,&raw)==0);
 f.raw=4095;unsigned before=f.conversions;
 assert(bsp_panel_adc_fresh(fresh_clock,&raw)==1&&raw==4095&&f.conversions==before+1);
 f.raw=2465;assert(bsp_panel_adc_fresh(fresh_clock,&raw)==1&&raw==2465);
 /* ADC timeout: old unfinished conversion may not be reported as fresh. */
 assert(bsp_panel_adc_step(300,&raw)==0);f.adc[0]&=~2u;
 assert(bsp_panel_adc_fresh(fresh_clock,&raw)<0);
 assert(f.adc[8/4]==0);
 /* Actual shared ADC driver handover: CH1, 48k nominal, CH3 untouched. */
 reset();assert(!bsp_panel_adc_init());f.crm[0x30/4]|=1u<<22;
 f.dma[0x30/4]=0x91;f.dma[0x10c/4]=15;
 assert(bsp_panel_ais_acquire(8000000,4000000)<0);
 assert(!bsp_panel_ais_acquire(150000000,75000000));
 assert(f.tim[0x2c/4]==1562&&f.tim[4/4]==32&&f.adc[0x34/4]==5);
 assert((f.gpio[0][0]&(3u<<10))==(3u<<10));
 assert(!bsp_panel_ais_start());
 assert(f.adc[8/4]==0x13000301u&&f.dma[8/4]==0x25a1u&&f.dma[12/4]==512u&&f.tim[0]==1);
 assert(f.dma[0x30/4]==0x91&&f.dma[0x10c/4]==15);
 uint16_t block[BSP_AIS_BLOCK];
 assert(bsp_panel_ais_read(block)==0);
 uint32_t pos=0;f.dma[12/4]=480;assert(!bsp_panel_ais_position(0,&pos)&&pos==32);
 f.dma[12/4]=240;f.dma[0]=4;assert(!bsp_panel_ais_position(0,&pos)&&pos==272);
 assert(bsp_panel_ais_position(256,&pos)<0); /* unconsumed first half */
 for(unsigned i=0;i<512;i++)bsp_panel_test_ais_sample(i,(uint16_t)(1000+i));
 f.dma[0]=4;assert(bsp_panel_ais_read(block)==1&&block[0]==1000&&block[255]==1255);
 f.dma[12/4]=240;assert(!bsp_panel_ais_position(256,&pos)&&pos==272);
 f.dma[12/4]=512;f.dma[0]=2;assert(!bsp_panel_ais_position(256,&pos)&&pos==512);assert(bsp_panel_ais_read(block)==1&&block[0]==1256&&block[255]==1511);
 f.dma[0]=6;assert(bsp_panel_ais_position(512,&pos)<0);assert(bsp_panel_ais_read(block)==-2);
 f.dma[0]=8;assert(bsp_panel_ais_read(block)==-1&&f.tim[0]==0&&f.dma[8/4]==0);
 assert(!bsp_panel_ais_release()&&f.adc[0x34/4]==12&&f.adc[8/4]==1);
 assert((f.gpio[0][0]&(3u<<10))==0&&f.dma[0x30/4]==0x91);
 f.raw=4095;assert(!bsp_panel_adc(&raw)&&raw==4095);
 puts("PASS: AIS ADC1/PA5 ownership, TMR3 trigger, DMA1 CH1 half/full/gap/error, restore side ADC; TFT CH3 untouched");
 reset();f.deny_d=1;assert(bsp_panel_keys_init()==-100);
 reset();f.deny_adc=1;assert(bsp_panel_adc_init()==-30);
 reset();f.deny_reset=1;assert(bsp_panel_adc_init()==-35);
 reset();f.hold_reset=1;assert(bsp_panel_adc_init()==-36);
 puts("PASS: actual panel GPIO/ADC clock gates, 16 matrix keys with delayed release, sticky row rejection, PTT, ADC reset/convert, gate/reset failures");
}

