#include "bsp_cmx868.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define PA 0x40020000u
#define PB 0x40020400u
#define PF 0x40021400u
#define CRM 0x40023800u
typedef struct {
 uint32_t ports[6][12],now,ready_at,tx,clocks;
 uint16_t status,words[80];uint8_t regs[80];
 unsigned bits,writes,reads,pb_writes,pf_writes,pa_writes;
 bool selected,missing,stalled,mux_blocked,pb_mux_blocked;
} fake;
static unsigned port(uint32_t a){return (a-PA)/0x400u;}
static uint32_t read(void *ctx,uint32_t a){
 fake*f=ctx;if(a==CRM+0x30)return f->clocks;
 unsigned p=port(a),o=(a-PA)%0x400;assert(p<6&&o<48);
 if(p==0&&o==0x10&&f->selected&&f->bits>8){
  assert(f->bits<=24&&((f->tx>>(f->bits-8))&0xff)==0xe6);
  uint16_t v=f->missing?0xffffu:(uint16_t)(f->status|(!f->stalled&&f->now>=f->ready_at?0x2000u:0));
  return ((v>>(24-f->bits))&1u)<<2;
 }
 return f->ports[p][o/4];
}
static void write(void *ctx,uint32_t a,uint32_t v){
 fake*f=ctx;unsigned p=port(a),o=(a-PA)%0x400;assert(p==0||p==1||p==5);assert(o<48);
 if(p==1){
  /* Only CFGR PB4 field may change; never pull, AF, latch or other pins. */
  assert(o==0&&((v^f->ports[1][0])&~0x300u)==0);
  assert((v&0x300u)==0||(v&0x300u)==0x200u);
  f->pb_writes++;if(!f->pb_mux_blocked)f->ports[1][0]=v;return;
 }
 if(p==5)f->pf_writes++;else f->pa_writes++;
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
 }else if(!(f->mux_blocked&&p==0&&o==0))f->ports[p][o/4]=v;
}
static void delay(void *ctx,unsigned us){fake*f=ctx;f->now+=us;}
static int step(fake*f,bsp_cmx868*s,unsigned us){f->now+=us;return bsp_cmx868_service(s,f->now);}
static void initialize(fake*f,bsp_cmx868*s,bsp_mmio*m){
 memset(f,0,sizeof *f);memset(s,0,sizeof *s);*m=(bsp_mmio){f,read,write};
 f->clocks=0x23;f->ports[0][0]=0xa0000000;f->ports[0][3]=0x10000000;
 f->ports[5][0]=0x00001000;f->ports[5][5]=2;
}
static void reset_pb4(fake*f){
 /* Other pins deliberately populated to catch whole-port writes. */
 f->ports[1][0]=0x00400280u;f->ports[1][3]=0x00000140u;
 f->ports[1][5]=0xa5a5u;f->ports[1][8]=0x00606000u;
}
int main(void){
 assert(bsp_cmx868_next_selection(0,CMX_E_NONE)==1);
 assert(bsp_cmx868_next_selection(1,CMX_E_NONE)==2&&bsp_cmx868_next_selection(2,CMX_E_NONE)==3);
 assert(bsp_cmx868_next_selection(3,CMX_E_NONE)==0&&bsp_cmx868_next_selection(1,CMX_E_PB4_HIGH)==4);
 assert(bsp_cmx868_next_selection(4,CMX_E_NONE)==0&&bsp_cmx868_next_selection(4,CMX_E_PB4_HIGH)==0);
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
 f.missing=true;assert(step(&f,&s,300)<0&&s.state==CMX_FAILED&&!s.owned&&s.error==CMX_E_NO_REPLY&&s.status_valid&&s.status==0xffffu);
 assert(!memcmp(saved,f.ports,sizeof saved));
 initialize(&f,&s,&m);f.ports[1][4]=0x10;assert(bsp_cmx868_start(&s,&m,delay,0,true)<0&&!f.writes&&s.error==CMX_E_PB4_HIGH&&!s.status_valid);
 initialize(&f,&s,&m);f.ports[1][0]=0x100;assert(bsp_cmx868_start(&s,&m,delay,0,true)<0&&!f.writes&&s.error==CMX_E_PB4_MODE);
 initialize(&f,&s,&m);f.clocks=3;assert(bsp_cmx868_start(&s,&m,delay,0,true)<0&&!f.writes&&s.error==CMX_E_CLOCK);
 initialize(&f,&s,&m);f.ports[0][7]=0x10001;assert(bsp_cmx868_start(&s,&m,delay,0,true)<0&&!f.writes&&s.error==CMX_E_LOCK);
 initialize(&f,&s,&m);f.mux_blocked=true;assert(bsp_cmx868_start(&s,&m,delay,0,true)<0&&!f.writes&&s.error==CMX_E_MUX);
 initialize(&f,&s,&m);f.stalled=true;
 assert(!bsp_cmx868_start(&s,&m,delay,0,true));
 for(unsigned i=0;i<1000&&s.state==CMX_STARTING;i++)(void)step(&f,&s,200);
 assert(s.state==CMX_FAILED&&!s.owned&&s.word==0&&s.error==CMX_E_READY_TIMEOUT&&s.status_valid&&s.status==0);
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
  f.status=2;assert(step(&f,&s,60)<0&&s.state==CMX_FAILED&&s.error==CMX_E_FSK_STATUS&&s.status==0x2002);
 }
 /* Reproduce ERR2 for reset PB4, now release JNTRST without driving. */
 initialize(&f,&s,&m);reset_pb4(&f);memcpy(saved,f.ports,sizeof saved);
 assert(!bsp_cmx868_start(&s,&m,delay,0,true)&&s.pb4_changed&&f.pb_writes==1&&s.pb4_config==0x81);
 assert(!(f.ports[1][0]&0x300u));
 for(unsigned i=0;i<1000&&s.state==CMX_STARTING;i++)assert(step(&f,&s,200)==0);
 assert(s.state==CMX_WATCH&&f.reads>0);bsp_cmx868_stop(&s);
 assert(!s.pb4_changed&&f.pb_writes==2&&!memcmp(saved,f.ports,sizeof saved));
 /* High strap: no C-BUS; restore reset mux. */
 initialize(&f,&s,&m);reset_pb4(&f);f.ports[1][4]=0x10;memcpy(saved,f.ports,sizeof saved);
 assert(bsp_cmx868_start(&s,&m,delay,0,true)<0&&s.error==CMX_E_PB4_HIGH&&!f.writes&&!f.reads);
 assert(f.pb_writes==2&&!memcmp(saved,f.ports,sizeof saved));
 /* Another AF or non-reset pull configuration must not be touched. */
 initialize(&f,&s,&m);reset_pb4(&f);f.ports[1][8]|=0x50000u;
 assert(bsp_cmx868_start(&s,&m,delay,0,true)<0&&s.error==CMX_E_PB4_MODE&&!f.pb_writes&&!f.writes&&s.pb4_config==0x95);
 initialize(&f,&s,&m);reset_pb4(&f);f.ports[1][3]&=~0x300u;
 assert(bsp_cmx868_start(&s,&m,delay,0,true)<0&&s.error==CMX_E_PB4_MODE&&!f.pb_writes&&!f.writes);
 initialize(&f,&s,&m);reset_pb4(&f);f.ports[1][7]=0x10010u;
 assert(bsp_cmx868_start(&s,&m,delay,0,true)<0&&s.error==CMX_E_LOCK&&!f.pb_writes&&!f.writes);
 initialize(&f,&s,&m);reset_pb4(&f);f.pb_mux_blocked=true;memcpy(saved,f.ports,sizeof saved);
 assert(bsp_cmx868_start(&s,&m,delay,0,true)<0&&s.error==CMX_E_PB4_MODE&&!f.writes&&!f.reads);
 assert(f.pb_writes==1&&!memcmp(saved,f.ports,sizeof saved));
 /* Downstream acquisition and bus errors must also return PB4 to JTAG. */
 initialize(&f,&s,&m);reset_pb4(&f);f.mux_blocked=true;memcpy(saved,f.ports,sizeof saved);
 assert(bsp_cmx868_start(&s,&m,delay,0,true)<0&&s.error==CMX_E_MUX&&!f.writes&&!f.reads);
 assert(f.pb_writes==2&&!memcmp(saved,f.ports,sizeof saved));
 initialize(&f,&s,&m);reset_pb4(&f);f.missing=true;memcpy(saved,f.ports,sizeof saved);
 assert(!bsp_cmx868_start(&s,&m,delay,0,true));
 for(unsigned i=0;i<1000&&s.state==CMX_STARTING;i++)(void)step(&f,&s,200);
 assert(s.error==CMX_E_NO_REPLY&&s.status_valid&&f.pb_writes==2&&!memcmp(saved,f.ports,sizeof saved));
 /* Alternate GPIO RX is explicitly selected only with high PB4. */
 initialize(&f,&s,&m);reset_pb4(&f);memcpy(saved,f.ports,sizeof saved);
 assert(bsp_cmx868_start_mode(&s,&m,delay,0,true,CMX_GPIO_RX)<0&&s.error==CMX_E_PB4_LOW);
 assert(!f.pa_writes&&!f.pf_writes&&!memcmp(saved,f.ports,sizeof saved));
 initialize(&f,&s,&m);reset_pb4(&f);f.ports[1][4]=0x10;memcpy(saved,f.ports,sizeof saved);
 assert(!bsp_cmx868_start_mode(&s,&m,delay,0,true,CMX_GPIO_RX)&&s.state==CMX_WATCH);
 assert((f.ports[0][5]&1u)&&f.ports[0][0]==(saved[0][0]|1u)&&!f.pf_writes);
 assert(step(&f,&s,3000)==2&&s.status==0&&s.edges==0&&!s.status_valid);
 f.ports[0][4]=4;assert(step(&f,&s,20)==2&&s.status==1&&s.edges==1);
 assert(step(&f,&s,150)==2&&s.edges==1&&s.max_poll_gap==150);
 f.ports[0][4]=0;assert(step(&f,&s,20)==2&&s.status==0&&s.edges==2);
 bsp_cmx868_stop(&s);assert(!f.writes&&!f.reads&&!f.pf_writes&&!memcmp(saved,f.ports,sizeof saved));
 /* A change to the backend strap aborts sampling, restores PA0 and mux. */
 initialize(&f,&s,&m);reset_pb4(&f);f.ports[1][4]=0x10;memcpy(saved,f.ports,sizeof saved);
 assert(!bsp_cmx868_start_mode(&s,&m,delay,0,true,CMX_GPIO_RX));
 f.ports[1][4]=saved[1][4]=0;
 assert(step(&f,&s,3000)<0&&s.error==CMX_E_PB4_LOW&&!f.writes&&!f.pf_writes&&!f.reads);
 assert(!memcmp(saved,f.ports,sizeof saved));
 /* Refuse non-input PA2, locked PA0 and failed mux without enabling PA0. */
 initialize(&f,&s,&m);reset_pb4(&f);f.ports[1][4]=0x10;f.ports[0][0]|=0x10;
 assert(bsp_cmx868_start_mode(&s,&m,delay,0,true,CMX_GPIO_RX)<0&&s.error==CMX_E_MUX&&!f.pa_writes&&!f.pf_writes);
 initialize(&f,&s,&m);reset_pb4(&f);f.ports[1][4]=0x10;f.ports[0][7]=0x10001;
 assert(bsp_cmx868_start_mode(&s,&m,delay,0,true,CMX_GPIO_RX)<0&&s.error==CMX_E_LOCK&&!f.pa_writes&&!f.pf_writes);
 initialize(&f,&s,&m);reset_pb4(&f);f.ports[1][4]=0x10;f.mux_blocked=true;memcpy(saved,f.ports,sizeof saved);
 assert(bsp_cmx868_start_mode(&s,&m,delay,0,true,CMX_GPIO_RX)<0&&s.error==CMX_E_MUX);
 assert(!f.pf_writes&&!f.writes&&!memcmp(saved,f.ports,sizeof saved));
 puts("PASS: CMX868 RX-only C-BUS framing, 27-word filter program, E6 readiness, edges, rearm, timeout/restore, alternate backend isolated, GPIO RX enable/read/restore");
}

