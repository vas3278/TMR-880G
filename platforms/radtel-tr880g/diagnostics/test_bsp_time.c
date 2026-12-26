#include "bsp_time.h"
#include <assert.h>
#include <stdio.h>
#define CRM 0x40023800u
#define TMR 0x40000000u
#define WDT 0x40003000u
typedef struct {uint32_t en,rst,t[12],w[5];unsigned start,reload,unlock;bool stuck,short_pr,wwdt;} Fake;
static uint32_t rd(void*c,uint32_t a){
 Fake*f=c;if(a==CRM+0x40)return f->en;if(a==CRM+0x20)return f->rst;
 if(a>=TMR&&a<TMR+48){unsigned i=(a-TMR)/4;if(i==9&&!f->stuck&&(f->t[0]&1))f->t[i]++;return f->t[i];}
 if(a>=WDT&&a<WDT+20)return f->w[(a-WDT)/4];
 if(a==0x40002c00u)return f->wwdt?0x80:0;
 return 0;
}
static void wr(void*c,uint32_t a,uint32_t v){
 Fake*f=c;if(a==CRM+0x40){f->en=v;return;}if(a==CRM+0x20){f->rst=v;return;}
 if(a>=TMR&&a<TMR+48){unsigned i=(a-TMR)/4;f->t[i]=i==11&&f->short_pr?v&65535:v;return;}
 if(a==WDT){if(v==0x5555)f->unlock++;else if(v==0xcccc)f->start++;else if(v==0xaaaa)f->reload++;return;}
 if(a>=WDT&&a<WDT+20&&f->unlock)f->w[(a-WDT)/4]=v;
}
int bsp_watchdog_reload(const bsp_mmio*m){if((m->read(m->ctx,CRM+0x40)&(1u<<11))&&(m->read(m->ctx,0x40002c00u)&0x80))return -1;if(m->read(m->ctx,WDT+0xc)&7u)return -1;if(m->read(m->ctx,WDT+0x10)!=4095)return -1;m->write(m->ctx,WDT,0xaaaa);return 0;}
int main(void){
 Fake f={.en=2,.rst=2,.w={0,0,4095,0,4095}};bsp_mmio m={&f,rd,wr};
 assert(bsp_time_start(&m,75000000u));assert(f.en==3&&f.rst==2&&f.t[10]==74&&f.t[11]==UINT32_MAX);
 assert(!bsp_time_start(&m,75000000u));uint32_t a=bsp_time_read(&m);assert(bsp_time_read(&m)>a);
 Fake g={.short_pr=true};m.ctx=&g;assert(!bsp_time_start(&m,75000000u));
 g=(Fake){.stuck=true};assert(!bsp_time_start(&m,75000000u));
 m.ctx=&f;assert(bsp_time_watchdog(&m)&&f.start==1&&f.w[1]==5&&f.w[2]==4095);
 f.wwdt=true;f.en|=1u<<11;assert(!bsp_time_watchdog(&m)&&f.start==1);
 puts("PASS TMR2 isolated ownership / 32-bit readback / stopped counter / watchdog admission");
}
