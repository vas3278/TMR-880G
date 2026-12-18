#include "bsp_cmx868.h"
#include <string.h>
#define PA 0x40020000u
#define PB 0x40020400u
#define PF 0x40021400u
#define CRM 0x40023800u
#define CS 2u
#define CMD 1u
#define SCK 2u
#define REPLY 4u
#define PROG_READY 0x2000u
#define POLL_US 200u
/* CML CMX868 D/868/9, CMX868A D/868A/3: E8 Q13 signed 15 bits:
 * numerator b2,b1,b0, denominator a2,a1, two SOS per filter.
 * 9600 Hz, causal Butterworth order2 BP -> 4th order, gain distributed
 * so no coefficient is +/-2.0. 1-cycle broad, 2-cycle confirm.
 * Experimental thresholds and timing, not hardware-qualified. */
static const uint16_t rx_words[]={
 0x8001,
 0x0a00,0x6c01,0x0a00,0x127a,0x7145,0x0a00,0x13ff,0x0a00,0x127a,0x0ebb,1,3,6,
 0x058a,0x0b14,0x058a,0x183f,0x07e9,0x058a,0x74ec,0x058a,0x183f,0x7817,2,7,9
};
static uint32_t rd(const bsp_cmx868*s,uint32_t a){return s->m->read(s->m->ctx,a);}
static void wr(const bsp_cmx868*s,uint32_t a,uint32_t v){s->m->write(s->m->ctx,a,v);}
static void mod(const bsp_cmx868*s,uint32_t a,uint32_t mask,uint32_t v){wr(s,a,(rd(s,a)&~mask)|(v&mask));}
static void pin(const bsp_cmx868*s,uint32_t a,unsigned bit,bool high){wr(s,a+(high?0x18u:0x28u),bit);}
static void wait(const bsp_cmx868*s){s->delay_us(s->m->ctx,1);}
static void begin(const bsp_cmx868*s){pin(s,PA,SCK,false);pin(s,PF,CS,false);wait(s);}
static void end(const bsp_cmx868*s){pin(s,PA,SCK,false);pin(s,PF,CS,true);pin(s,PA,CMD,false);wait(s);}
static void send(const bsp_cmx868*s,uint32_t v,unsigned n){
 while(n--){pin(s,PA,SCK,false);pin(s,PA,CMD,(v>>n)&1u);wait(s);pin(s,PA,SCK,true);wait(s);}
 pin(s,PA,SCK,false);
}
static uint16_t status(const bsp_cmx868*s){
 begin(s);send(s,0xe6,8);uint16_t v=0;
 for(unsigned i=0;i<16;i++){wait(s);pin(s,PA,SCK,true);wait(s);v=(uint16_t)((v<<1)|!!(rd(s,PA+0x10)&REPLY));pin(s,PA,SCK,false);}
 end(s);return v;
}
/* Private write-only whitelist by construction: only E0 (power/clock/reset),
 * E1=0, E2=0 or programmed RX tones, E8 RX programming words. No data/TX. */
static void write16(const bsp_cmx868*s,uint8_t reg,uint16_t v){
 begin(s);send(s,((uint32_t)reg<<16)|v,24);end(s);
}
static const uint32_t offsets[]={0,4,8,12,0x14};
static const uint32_t a_masks[]={0x3f,7,0x3f,0x3f,7};
static const uint32_t f_masks[]={0x0c,2,0x0c,0x0c,2};
static bool unlocked(const bsp_cmx868*s,uint32_t a,unsigned mask){
 uint32_t v=rd(s,a+0x1c);return !(v&0x10000u)||!(v&mask);
}
static void restore(bsp_cmx868*s,uint32_t a,const uint32_t *mask,unsigned idx){
 /* Restore AF/input mode last; latch restored using set/clear only. */
 for(unsigned i=1;i<4;i++)mod(s,a+offsets[i],mask[i],s->saved[idx][i]);
 uint32_t latch=s->saved[idx][4]&mask[4];wr(s,a+0x18,latch);wr(s,a+0x28,mask[4]&~latch);
 mod(s,a,mask[0],s->saved[idx][0]);
}
static bool backend_ok(const bsp_cmx868*s){return (rd(s,CRM+0x30)&0x23u)==0x23u&&!(rd(s,PB)&0x300u)&&!(rd(s,PB+0x10)&0x10u);}
void bsp_cmx868_stop(bsp_cmx868*s){
 if(s->owned){
  /* Power-save clears programming RAM. Do not write E1/E2 here:
     cancellation can occur while E8 programming is still busy. */
  if(backend_ok(s))write16(s,0xe0,s->clock_bit);
  pin(s,PF,CS,true);restore(s,PA,a_masks,0);restore(s,PF,f_masks,1);
 }
 s->owned=false;s->state=CMX_OFF;s->armed=false;s->tones=0;
}
static int fail(bsp_cmx868*s){bsp_cmx868_stop(s);s->state=CMX_FAILED;return -1;}
int bsp_cmx868_start(bsp_cmx868*s,const bsp_mmio*m,void(*delay)(void*,unsigned),uint32_t now,bool xtal11){
 return bsp_cmx868_start_mode(s,m,delay,now,xtal11,CMX_TONES);
}
int bsp_cmx868_start_mode(bsp_cmx868*s,const bsp_mmio*m,void(*delay)(void*,unsigned),uint32_t now,bool xtal11,bsp_cmx_mode mode){
 if(mode>CMX_V23||s->owned||!m||!m->read||!m->write||!delay)return -1;
 memset(s,0,sizeof *s);s->m=m;s->delay_us=delay;s->clock_bit=xtal11?0x1000:0;s->mode=mode;
 /* Stock PB4 low selects C-BUS backend. Only observe it, never change it.
    Reject if pin mux is not input, if alternate backend or locked pins. */
 if(!backend_ok(s)||!unlocked(s,PA,7)||!unlocked(s,PF,2)){
  s->state=CMX_FAILED;return -1;
 }
 for(unsigned i=0;i<5;i++){s->saved[0][i]=rd(s,PA+offsets[i]);s->saved[1][i]=rd(s,PF+offsets[i]);}
 pin(s,PF,CS,true);pin(s,PA,SCK,false);pin(s,PA,CMD,false);
 mod(s,PA+4,7,0);mod(s,PA+8,0x3f,0x0a);mod(s,PA+12,0x3f,0x10);
 mod(s,PF+4,2,0);mod(s,PF+8,0x0c,0x08);mod(s,PF+12,0x0c,0);
 mod(s,PF,0x0c,4);mod(s,PA,0x3f,5); /* PA0/1 out; PA2 input */
 s->owned=true;
 if((rd(s,PA)&0x3f)!=5||(rd(s,PF)&0x0c)!=4){
  /* Pin acquisition did not complete; no C-BUS transaction. */
  restore(s,PA,a_masks,0);restore(s,PF,f_masks,1);s->owned=false;s->state=CMX_FAILED;return -1;
 }
 /* b14/b13 are reserved on original CMX868; TX mode disabled by reset/E1=0.
    Never change relay or TX outputs/gates. */
 write16(s,0xe0,(uint16_t)(s->clock_bit|0x0180));
 s->state=CMX_STARTING;s->step=0;s->next=now+50000u;return 0;
}
void bsp_cmx868_rearm(bsp_cmx868*s){s->armed=false;s->tones=0;s->polled=false;}
int bsp_cmx868_service(bsp_cmx868*s,uint32_t now){
 if(!s->owned)return 0;
 if((int32_t)(now-s->next)<0)return 0;
 if(!backend_ok(s))return fail(s);
 if(s->state==CMX_STARTING){
  if(s->step==0){
   write16(s,0xe0,(uint16_t)(s->clock_bit|0x0100));s->step=1;s->next=now+25000u;return 0;
  }
  if(s->step==1){
   write16(s,0xe1,0);write16(s,0xe2,0);s->step=2;s->deadline=now+10000u;
  }
  uint16_t v=status(s);
  if(v==0xffffu)return fail(s);
  if(!(v&PROG_READY)){
   if((int32_t)(now-s->deadline)>=0)return fail(s);
   s->next=now+100u;return 0;
  }
  if(s->mode==CMX_TONES&&s->word<sizeof rx_words/sizeof rx_words[0]){
   write16(s,0xe8,rx_words[s->word++]);s->deadline=now+10000u;s->next=now+100u;return 0;
  }
  /* 0x1e04 = programmable tones, 0 dB input gain. E8 complete first. */
  write16(s,0xe2,s->mode==CMX_TONES?0x1e04:s->mode==CMX_BELL202?0x3e00:0x5e00);s->state=CMX_WATCH;s->next=now+2000u;bsp_cmx868_rearm(s);return 0;
 }
 if(s->state!=CMX_WATCH)return fail(s);
 uint16_t v=status(s);s->next=now+(s->mode==CMX_TONES?POLL_US:60u);
 if(v==0xffffu||!(v&PROG_READY))return fail(s);
 if(s->polled&&now-s->last_poll>s->max_poll_gap)s->max_poll_gap=now-s->last_poll;
 s->polled=true;s->last_poll=now;s->polls++;s->status=v;
 if(s->mode!=CMX_TONES){
  if(v&6u)return fail(s); /* FSK status b2:b1 must be zero */
  return 2;
 }
 uint8_t tones=(uint8_t)((v>>6)&3u);
 if(!tones)s->armed=true; /* need observed clear after starting/gap */
 bool edge=s->armed&&(tones&~s->tones)!=0;
 s->tones=tones;
 if(edge){s->edges++;return 1;}
 return 0;
}
