#include "bsp_time.h"
#include <assert.h>
#include <stdio.h>
#define CRM 0x40023800u
#define TMR 0x40000000u
#define PMEN (1u<<10)
#define WDT 0x40003000u
typedef struct {uint32_t en,rst,t[12],w[5];unsigned start,reload,unlock;bool stuck,short_pr,wwdt,no_plus,lose_plus_on_start;} Fake;
static uint32_t rd(void*c,uint32_t a){
 Fake*f=c;if(a==CRM+0x40)return f->en;if(a==CRM+0x20)return f->rst;
 if(a>=TMR&&a<TMR+48){
  unsigned i=(a-TMR)/4;
  if(i==9&&!f->stuck&&(f->t[0]&1))f->t[i]=f->t[i]>=f->t[11]?0:f->t[i]+1u;
  if((i==9||i==11)&&!(f->t[0]&PMEN))return f->t[i]&65535u;
  return f->t[i];
 }
 if(a>=WDT&&a<WDT+20)return f->w[(a-WDT)/4];
 if(a==0x40002c00u)return f->wwdt?0x80:0;
 return 0;
}
static void wr(void*c,uint32_t a,uint32_t v){
 Fake*f=c;if(a==CRM+0x40){f->en=v;return;}if(a==CRM+0x20){if(v&1u)for(unsigned i=0;i<12;i++)f->t[i]=0;f->rst=v;return;}
 if(a>=TMR&&a<TMR+48){
  unsigned i=(a-TMR)/4;
  if(i==0&&(f->no_plus||(f->lose_plus_on_start&&(v&1u))))v&=~PMEN;
  if((i==9||i==11)&&(!(f->t[0]&PMEN)||(i==11&&f->short_pr)))v&=65535u;
  f->t[i]=v;return;
 }
 if(a==WDT){if(v==0x5555)f->unlock++;else if(v==0xcccc)f->start++;else if(v==0xaaaa)f->reload++;return;}
 if(a>=WDT&&a<WDT+20&&f->unlock)f->w[(a-WDT)/4]=v;
}
int bsp_watchdog_reload(const bsp_mmio*m){if((m->read(m->ctx,CRM+0x40)&(1u<<11))&&(m->read(m->ctx,0x40002c00u)&0x80))return -1;if(m->read(m->ctx,WDT+0xc)&7u)return -1;if(m->read(m->ctx,WDT+0x10)!=4095)return -1;m->write(m->ctx,WDT,0xaaaa);return 0;}
int main(void){
 Fake f={.en=2,.rst=2,.w={0,0,4095,0,4095}};bsp_mmio m={&f,rd,wr};
 assert(bsp_time_start(&m,75000000u));assert(f.en==3&&f.rst==2&&f.t[0]==(PMEN|1u)&&f.t[10]==74&&f.t[11]==UINT32_MAX);
 assert(!bsp_time_start(&m,75000000u));assert(f.t[0]==(PMEN|1u));
 uint32_t a=bsp_time_read(&m);assert(bsp_time_read(&m)>a);
 f.t[9]=65534u;assert(bsp_time_read(&m)==65535u);assert(bsp_time_read(&m)==65536u);
 f.t[9]=UINT32_MAX-1u;assert(bsp_time_read(&m)==UINT32_MAX);assert(bsp_time_read(&m)==0);
 Fake inherited={.en=1,.t={1}};m.ctx=&inherited;
 assert(!bsp_time_start(&m,75000000u)&&inherited.t[0]==1);
 Fake no_plus={.no_plus=true};m.ctx=&no_plus;
 assert(!bsp_time_start(&m,75000000u)&&!(no_plus.t[0]&1u));
 Fake lost_plus={.lose_plus_on_start=true};m.ctx=&lost_plus;assert(!bsp_time_start(&m,75000000u));
 Fake g={.short_pr=true};m.ctx=&g;assert(!bsp_time_start(&m,75000000u));
 g=(Fake){.stuck=true};assert(!bsp_time_start(&m,75000000u));
 m.ctx=&f;assert(bsp_time_watchdog(&m)&&f.start==1&&f.w[1]==5&&f.w[2]==4095);
 f.wwdt=true;f.en|=1u<<11;assert(!bsp_time_watchdog(&m)&&f.start==1);
 puts("PASS TMR2 PMEN / 16-bit boundary / 32-bit wrap / isolated ownership / rejected mode / stopped counter / watchdog admission");
}
