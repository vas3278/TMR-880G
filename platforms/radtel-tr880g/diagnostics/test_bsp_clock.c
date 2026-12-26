#include "bsp_clock.h"
#include <assert.h>
#include <stdio.h>
typedef struct{uint32_t a[128],v[128];unsigned n,w,feeds,settles;int stuck,stuck_pll;} fixture;
static unsigned slot(fixture *f,uint32_t a){for(unsigned i=0;i<f->n;i++)if(f->a[i]==a)return i;assert(f->n<128);f->a[f->n]=a;return f->n++;}
static uint32_t rd(void *c,uint32_t a){fixture *f=c;return f->v[slot(f,a)];}
static void wr(void *c,uint32_t a,uint32_t v){fixture *f=c;f->w++;
 if(a==0x40023800u&&!f->stuck){v=(v&~((1u<<25)|2u))|((v&(1u<<24))&&!f->stuck_pll?1u<<25:0)|((v&1u)?2u:0);}
 if(a==0x40023808u&&!f->stuck)v=(v&~12u)|((v&3u)<<2);
 if(a==0x40003000u){assert(v==0xaaaau);f->feeds++;}
 f->v[slot(f,a)]=v;
}
static void settle(void *c){((fixture *)c)->settles++;}
static void prepare(fixture *f){
 wr(f,0x40023830u,0x27);wr(f,0x40023820u,0xc000);
 unsigned ports[]={0,1,2,5};uint32_t modes[]={0x100,0x400000,0x40000500,0x10000};
 for(unsigned i=0;i<4;i++){uint32_t a=0x40020000u+ports[i]*0x400u;wr(f,a,modes[i]);wr(f,a+8,modes[i]*2);}
 wr(f,0x40003010u,0xfff);wr(f,0x40003008u,0xfff);
}
int main(void){
 fixture f={0};bsp_mmio m={&f,rd,wr};bsp_clock_profile p;
 assert(bsp_clock_init(&m,settle,100,&p)==CLOCK_PRECONDITION&&!p.core&&!f.w);
 prepare(&f);wr(&f,0x40003010u,0x123);assert(bsp_clock_init(&m,settle,100,&p)==CLOCK_WATCHDOG&&!f.feeds);
 wr(&f,0x40003010u,0xfff);f.stuck=1;assert(bsp_clock_init(&m,settle,100,&p)==CLOCK_TIMEOUT&&!p.core);
 f.stuck=0;assert(bsp_clock_init(&m,settle,100,&p)==CLOCK_OK&&p.core==48000000&&p.apb1==24000000&&p.apb2==48000000&&f.settles==3);
 assert(rd(&f,0x40023820u)==0xc000);
 static const uint32_t mhz[]={24,48,72,96,120,135,150};
 for(unsigned i=0;i<sizeof mhz/sizeof mhz[0];i++){
  uint32_t pll,apb;assert(!bsp_clock_plan(mhz[i]*1000000u,&p,&pll,&apb));
  unsigned ns=(pll>>6)&511,ms=pll&15,fr=(pll>>16)&7;
  uint32_t vco=8000000u/ms*ns;
  assert(vco>=500000000&&vco<=1000000000&&vco/(2u<<fr)==p.core);
  assert(!bsp_clock_select(&m,settle,100,p.core,&p));
  assert(p.core==mhz[i]*1000000u&&p.apb1<=37500000u&&p.apb2==p.core);
 }
 uint32_t pll,apb;assert(bsp_clock_plan(151000000u,&p,&pll,&apb)<0);
 f.stuck_pll=1;
 assert(bsp_clock_select(&m,settle,100,48000000u,&p)==CLOCK_TIMEOUT);
 assert(!p.core);
 assert(bsp_clock_recover_hick(&m,settle,100)==CLOCK_OK);
 assert((rd(&f,0x40023808u)&0xfcffu)==(4u<<10));
 assert(!(rd(&f,0x400238a4u)&0x70030u));
 puts("PASS: clock prerequisites, watchdog window rejection, bounded timeout, nominal 48/24/48 profile");
}
