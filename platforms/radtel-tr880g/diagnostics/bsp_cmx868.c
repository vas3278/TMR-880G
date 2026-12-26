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
#define PB4_MODE_MASK 0x300u
#define PB4_JTAG_MODE 0x200u
#define PB4_PULL_UP 0x100u
#define PB4_AF_MASK 0x000f0000u
#define PB4_PIN 0x10u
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
static const uint32_t gpio_rx_masks[]={3,1,3,3,1}; /* only PA0 */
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
static uint8_t pb4_config(const bsp_cmx868*s){
 return (uint8_t)(((rd(s,PB)&PB4_MODE_MASK)>>2)|
   ((rd(s,PB+0x20)&PB4_AF_MASK)>>14)|((rd(s,PB+12)&PB4_MODE_MASK)>>8));
}
static bsp_cmx_error backend_error(bsp_cmx868*s){
 if((rd(s,CRM+0x30)&0x23u)!=0x23u)return CMX_E_CLOCK;
 if(rd(s,PB)&PB4_MODE_MASK){s->pb4_config=pb4_config(s);return CMX_E_PB4_MODE;}
 if(rd(s,PB+0x10)&PB4_PIN)return CMX_E_PB4_HIGH;
 return CMX_E_NONE;
}
/* AT32F423 RM 6.2.2: PB4 resets as AF0 JNTRST with a pull-up.
 * The bench never initialized it. Only release this exact reset-like mux
 * to input; retain the existing pull, never drive the strap or force LOW.
 * Any other alternate function, output or analog mode is still rejected. */
static bsp_cmx_error prepare_backend(bsp_cmx868*s){
 if((rd(s,CRM+0x30)&0x23u)!=0x23u)return CMX_E_CLOCK;
 s->pb4_config=pb4_config(s);
 uint32_t mode=rd(s,PB)&PB4_MODE_MASK;
 if(mode){
  if(mode!=PB4_JTAG_MODE||(rd(s,PB+0x20)&PB4_AF_MASK)||
     (rd(s,PB+12)&PB4_MODE_MASK)!=PB4_PULL_UP)return CMX_E_PB4_MODE;
  if(!unlocked(s,PB,PB4_PIN))return CMX_E_LOCK;
  s->pb4_changed=true;mod(s,PB,PB4_MODE_MASK,0);
  s->delay_us(s->m->ctx,100);
 }
 return backend_error(s);
}
static bool backend_ok(bsp_cmx868*s){return backend_error(s)==CMX_E_NONE;}
void bsp_cmx868_stop(bsp_cmx868*s){
 if(s->owned&&s->mode==CMX_GPIO_RX){
  /* Stock RX enable is PA0 high. Release before latch restoration so no
     saved high input latch can briefly drive the pin on exit. */
  pin(s,PA,1,false);mod(s,PA,3,0);restore(s,PA,gpio_rx_masks,0);
 }else if(s->owned){
  /* Power-save clears programming RAM. Do not write E1/E2 here:
     cancellation can occur while E8 programming is still busy. */
  if(backend_ok(s))write16(s,0xe0,s->clock_bit);
  pin(s,PF,CS,true);restore(s,PA,a_masks,0);restore(s,PF,f_masks,1);
 }
 /* Only the mode field was changed. Restore it after all C-BUS access. */
 if(s->pb4_changed){
  if((rd(s,CRM+0x30)&2u)&&!(rd(s,PB)&PB4_MODE_MASK))
   mod(s,PB,PB4_MODE_MASK,PB4_JTAG_MODE);
  s->pb4_changed=false;
 }
 s->owned=false;s->state=CMX_OFF;s->armed=false;s->tones=0;s->error=CMX_E_NONE;
}
static int fail(bsp_cmx868*s,bsp_cmx_error e){bsp_cmx868_stop(s);s->error=e;s->state=CMX_FAILED;return -1;}
uint8_t bsp_cmx868_next_selection(uint8_t selection,bsp_cmx_error error){
 if(selection>=4)return 0;
 if(selection&&error==CMX_E_PB4_HIGH)return 4;
 return (uint8_t)((selection+1u)%4u);
}
int bsp_cmx868_start(bsp_cmx868*s,const bsp_mmio*m,void(*delay)(void*,unsigned),uint32_t now,bool xtal11){
 return bsp_cmx868_start_mode(s,m,delay,now,xtal11,CMX_TONES);
}
int bsp_cmx868_start_mode(bsp_cmx868*s,const bsp_mmio*m,void(*delay)(void*,unsigned),uint32_t now,bool xtal11,bsp_cmx_mode mode){
 if(mode>CMX_GPIO_RX||s->owned||!m||!m->read||!m->write||!delay)return -1;
 memset(s,0,sizeof *s);s->m=m;s->delay_us=delay;s->clock_bit=xtal11?0x1000:0;s->mode=mode;
 /* Stock PB4 low selects C-BUS backend. Observe, never drive it. */
 bsp_cmx_error e=prepare_backend(s);
 if(mode==CMX_GPIO_RX){
  if(e!=CMX_E_PB4_HIGH)return fail(s,e?e:CMX_E_PB4_LOW);
  /* Stock 1.16 0800B144..B19A: PB4 high selects PA0 RX enable,
     PA2 is the digital input. No timer, RF routing or TX pins here.
     Refuse unrelated AF/analog PA0, non-input PA2 and locked PA0. */
  uint32_t a=rd(s,PA);
  if((a&3u)>1u||(a&0x30u)||((a&3u)==1u&&(rd(s,PA+0x14)&1u)))
   return fail(s,CMX_E_MUX);
  if(!unlocked(s,PA,1))return fail(s,CMX_E_LOCK);
  for(unsigned i=0;i<5;i++)s->saved[0][i]=rd(s,PA+offsets[i]);
  pin(s,PA,1,false);mod(s,PA+4,1,0);mod(s,PA+8,3,2);mod(s,PA+12,3,0);
  mod(s,PA,3,1);s->owned=true;
  if((rd(s,PA)&0x33u)!=1u||(rd(s,PA+4)&1u)||(rd(s,PA+12)&3u)||
     (rd(s,PA+8)&3u)!=2u||(rd(s,PA+0x14)&1u))return fail(s,CMX_E_MUX);
  pin(s,PA,1,true);
  if(!(rd(s,PA+0x14)&1u))return fail(s,CMX_E_MUX);
  s->state=CMX_WATCH;s->next=now+2000u;return 0;
 }
 if(e)return fail(s,e);
 if(!unlocked(s,PA,7)||!unlocked(s,PF,2))return fail(s,CMX_E_LOCK);
 for(unsigned i=0;i<5;i++){s->saved[0][i]=rd(s,PA+offsets[i]);s->saved[1][i]=rd(s,PF+offsets[i]);}
 pin(s,PF,CS,true);pin(s,PA,SCK,false);pin(s,PA,CMD,false);
 mod(s,PA+4,7,0);mod(s,PA+8,0x3f,0x0a);mod(s,PA+12,0x3f,0x10);
 mod(s,PF+4,2,0);mod(s,PF+8,0x0c,0x08);mod(s,PF+12,0x0c,0);
 mod(s,PF,0x0c,4);mod(s,PA,0x3f,5); /* PA0/1 out; PA2 input */
 s->owned=true;
 if((rd(s,PA)&0x3f)!=5||(rd(s,PF)&0x0c)!=4){
  /* Pin acquisition did not complete; no C-BUS transaction. */
  restore(s,PA,a_masks,0);restore(s,PF,f_masks,1);s->owned=false;return fail(s,CMX_E_MUX);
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
 bsp_cmx_error e=backend_error(s);
 if(s->mode==CMX_GPIO_RX){
  if(e!=CMX_E_PB4_HIGH)return fail(s,e?e:CMX_E_PB4_LOW);
  if(s->state!=CMX_WATCH)return fail(s,CMX_E_STATE);
  if((rd(s,PA)&0x33u)!=1u||!(rd(s,PA+0x14)&1u))return fail(s,CMX_E_MUX);
  uint16_t v=(rd(s,PA+0x10)&REPLY)?1u:0u;
  if(s->polled){
   if(now-s->last_poll>s->max_poll_gap)s->max_poll_gap=now-s->last_poll;
   if(v!=s->status)s->edges++;
  }
  s->status=v;s->polled=true;s->last_poll=now;s->polls++;s->next=now+20u;
  return 2; /* raw GPIO level, not E6; status_valid stays false */
 }
 if(e)return fail(s,e);
 if(s->state==CMX_STARTING){
  if(s->step==0){
   write16(s,0xe0,(uint16_t)(s->clock_bit|0x0100));s->step=1;s->next=now+25000u;return 0;
  }
  if(s->step==1){
   write16(s,0xe1,0);write16(s,0xe2,0);s->step=2;s->deadline=now+10000u;
  }
  uint16_t v=status(s);s->status=v;s->status_valid=true;
  if(v==0xffffu)return fail(s,CMX_E_NO_REPLY);
  if(!(v&PROG_READY)){
   if((int32_t)(now-s->deadline)>=0)return fail(s,CMX_E_READY_TIMEOUT);
   s->next=now+100u;return 0;
  }
  if(s->mode==CMX_TONES&&s->word<sizeof rx_words/sizeof rx_words[0]){
   write16(s,0xe8,rx_words[s->word++]);s->deadline=now+10000u;s->next=now+100u;return 0;
  }
  /* 0x1e04 = programmable tones, 0 dB input gain. E8 complete first. */
  write16(s,0xe2,s->mode==CMX_TONES?0x1e04:s->mode==CMX_BELL202?0x3e00:0x5e00);s->state=CMX_WATCH;s->next=now+2000u;bsp_cmx868_rearm(s);return 0;
 }
 if(s->state!=CMX_WATCH)return fail(s,CMX_E_STATE);
 uint16_t v=status(s);s->next=now+(s->mode==CMX_TONES?POLL_US:60u);
 s->status=v;s->status_valid=true;
 if(v==0xffffu)return fail(s,CMX_E_NO_REPLY);
 if(!(v&PROG_READY))return fail(s,CMX_E_READY_LOST);
 if(s->polled&&now-s->last_poll>s->max_poll_gap)s->max_poll_gap=now-s->last_poll;
 s->polled=true;s->last_poll=now;s->polls++;s->status=v;
 if(s->mode!=CMX_TONES){
  if(v&6u)return fail(s,CMX_E_FSK_STATUS); /* FSK status b2:b1 must be zero */
  return 2;
 }
 uint8_t tones=(uint8_t)((v>>6)&3u);
 if(!tones)s->armed=true; /* need observed clear after starting/gap */
 bool edge=s->armed&&(tones&~s->tones)!=0;
 s->tones=tones;
 if(edge){s->edges++;return 1;}
 return 0;
}
