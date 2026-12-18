#include "bsp_cmx868.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define PA 0x40020000u
#define PB 0x40020400u
#define PF 0x40021400u
#define CRM 0x40023800u
typedef struct {
 uint32_t ports[6][12],now,ready_at,tx;
 uint16_t status,words[80];uint8_t regs[80];
 unsigned bits,writes,reads;
 bool selected,missing,stalled;
} fake;
static unsigned port(uint32_t a){return (a-PA)/0x400u;}
static uint32_t read(void *ctx,uint32_t a){
 fake*f=ctx;if(a==CRM+0x30)return 0x23;
 unsigned p=port(a),o=(a-PA)%0x400;assert(p<6&&o<48);
 if(p==0&&o==0x10&&f->selected&&f->bits>8){
  assert(f->bits<=24&&((f->tx>>(f->bits-8))&0xff)==0xe6);
  uint16_t v=f->missing?0xffffu:(uint16_t)(f->status|(!f->stalled&&f->now>=f->ready_at?0x2000u:0));
  return ((v>>(24-f->bits))&1u)<<2;
 }
 return f->ports[p][o/4];
}
static void write(void *ctx,uint32_t a,uint32_t v){
 fake*f=ctx;unsigned p=port(a),o=(a-PA)%0x400;assert(p==0||p==5);assert(o<48);
 if(o==0x18||o==0x28){
  unsigned old=f->ports[p][5];if(o==0x18)f->ports[p][5]|=v;else f->ports[p][5]&=~v;
  if(p==5&&(v&2u)){
   if(o==0x28){assert(!f->selected);f->selected=true;f->bits=f->tx=0;}
   else if(f->selected){
    assert(f->bits==24);
    unsigned a=f->tx>>16;uint16_t word=(uint16_t)f->tx;
    if(a==0xe6)f->reads++;
    else{
     assert(f->writes<80);f->regs[f->writes]=(uint8_t)a;f->words[f->writes++]=word;
     assert(a==0xe0||(a==0xe1&&!word)||(a==0xe2&&(word==0||word==0x1e04||word==0x3e00||word==0x5e00))||a==0xe8);
     if(a==0xe8){assert(f->now>=f->ready_at);f->ready_at=f->now+150;}
    }
    f->selected=false;
   }
  }
  if(p==0&&f->selected&&!(old&2u)&&(f->ports[p][5]&2u)){
   f->tx=(f->tx<<1)|!!(f->ports[p][5]&1u);f->bits++;
  }
 }else f->ports[p][o/4]=v;
}
static void delay(void *ctx,unsigned us){fake*f=ctx;f->now+=us;}
static int step(fake*f,bsp_cmx868*s,unsigned us){f->now+=us;return bsp_cmx868_service(s,f->now);}
static void initialize(fake*f,bsp_cmx868*s,bsp_mmio*m){
 memset(f,0,sizeof *f);memset(s,0,sizeof *s);*m=(bsp_mmio){f,read,write};
 f->ports[0][0]=0xa0000000;f->ports[0][3]=0x10000000;
 f->ports[5][0]=0x00001000;f->ports[5][5]=2;
}
int main(void){
 fake f;bsp_cmx868 s;bsp_mmio m;initialize(&f,&s,&m);
 uint32_t saved[6][12];memcpy(saved,f.ports,sizeof saved);
 assert(!bsp_cmx868_start(&s,&m,delay,0,true)&&s.state==CMX_STARTING);
 for(unsigned i=0;i<1000&&s.state==CMX_STARTING;i++)assert(step(&f,&s,200)==0);
 assert(s.state==CMX_WATCH&&s.word==27);
 assert(f.regs[0]==0xe0&&f.words[0]==0x1180&&f.words[1]==0x1100);
 assert(f.regs[2]==0xe1&&!f.words[2]&&f.regs[3]==0xe2&&!f.words[3]);
 assert(f.regs[4]==0xe8&&f.words[4]==0x8001&&f.regs[30]==0xe8&&f.words[30]==9);
 assert(f.regs[31]==0xe2&&f.words[31]==0x1e04);
 f.status=0x40;assert(step(&f,&s,3000)==0); /* no stale asserted trigger */
 f.status=0;assert(step(&f,&s,300)==0);
 f.status=0x40;assert(step(&f,&s,300)==1);
 assert(step(&f,&s,300)==0); /* level is not a new event */
 f.status=0x4c0;assert(step(&f,&s,300)==1); /* second detector */
 bsp_cmx868_rearm(&s);assert(step(&f,&s,300)==0);
 f.status=0;assert(step(&f,&s,300)==0);
 f.status=0x80;assert(step(&f,&s,300)==1);
 f.missing=true;assert(step(&f,&s,300)<0&&s.state==CMX_FAILED&&!s.owned);
 assert(!memcmp(saved,f.ports,sizeof saved));
 initialize(&f,&s,&m);f.ports[1][4]=0x10;assert(bsp_cmx868_start(&s,&m,delay,0,true)<0&&!f.writes);
 initialize(&f,&s,&m);f.stalled=true;
 assert(!bsp_cmx868_start(&s,&m,delay,0,true));
 for(unsigned i=0;i<1000&&s.state==CMX_STARTING;i++)(void)step(&f,&s,200);
 assert(s.state==CMX_FAILED&&!s.owned&&s.word==0);
 initialize(&f,&s,&m);assert(!bsp_cmx868_start(&s,&m,delay,0,true));
 for(unsigned i=0;i<1000&&s.word==0;i++)assert(step(&f,&s,200)==0);
 assert(s.word==1&&s.state==CMX_STARTING);
 unsigned before=f.writes;bsp_cmx868_stop(&s);
 assert(f.writes==before+1&&f.regs[before]==0xe0&&f.words[before]==0x1000&&!s.owned);
 for(unsigned mode=CMX_BELL202;mode<=CMX_V23;mode++){
  initialize(&f,&s,&m);assert(!bsp_cmx868_start_mode(&s,&m,delay,0,true,(bsp_cmx_mode)mode));
  for(unsigned i=0;i<1000&&s.state==CMX_STARTING;i++)assert(step(&f,&s,200)==0);
  assert(s.state==CMX_WATCH&&s.word==0&&f.regs[4]==0xe2&&f.words[4]==(mode==CMX_BELL202?0x3e00:0x5e00));
  f.status=0x401;assert(step(&f,&s,3000)==2&&(s.status&1));
  f.status=0x400;assert(step(&f,&s,20)==2&&!(s.status&1));
  f.status=2;assert(step(&f,&s,60)<0&&s.state==CMX_FAILED);
 }
 puts("PASS: CMX868 RX-only C-BUS framing, 27-word filter program, E6 readiness, edges, rearm, timeout/restore, alternate backend denied");
}
