#include "bsp_rf.h"
typedef struct {uint32_t port;unsigned bit;} pin;
typedef struct {pin cs,sck,data;} bus;
static const bus buses[]={{{0x40020000u,8},{0x40021400u,6},{0x40020800u,9}},{{0x40020800u,7},{0x40020800u,8},{0x40020800u,6}}};
static uint32_t rd(bsp_rf *r,uint32_t a){return r->io->read(r->io->ctx,a);}
static void wr(bsp_rf *r,uint32_t a,uint32_t v){r->io->write(r->io->ctx,a,v);}
static void mod(bsp_rf *r,uint32_t a,uint32_t mask,uint32_t v){wr(r,a,(rd(r,a)&~mask)|v);}
static void level(bsp_rf *r,pin p,int high){wr(r,p.port+(high?0x18u:0x28u),1u<<p.bit);}
static void mode(bsp_rf *r,pin p,int out){mod(r,p.port,3u<<(2*p.bit),(unsigned)out<<(2*p.bit));}
static void config(bsp_rf *r,pin p){mod(r,p.port+4,1u<<p.bit,0);mod(r,p.port+8,3u<<(2*p.bit),2u<<(2*p.bit));mod(r,p.port+12,3u<<(2*p.bit),0);}
static void pause(bsp_rf *r,unsigned us){r->delay_us(r->io->ctx,us);}
static int gates(bsp_rf *r){return bsp_mmio_check_low(r->io,2,0x8030)||bsp_mmio_check_low(r->io,1,0x800)||bsp_mmio_check_low(r->io,5,0x100)||bsp_mmio_check_low(r->io,0,0x10);}
static int unlocked(bsp_rf *r,pin p){uint32_t v=rd(r,p.port+0x1c);return !(v&0x10000u)||!(v&(1u<<p.bit));}
int bsp_rf_prepare(bsp_rf *r,const bsp_mmio *m,void (*delay)(void *,unsigned)){
 if(!r)return -1;
 *r=(bsp_rf){.io=m,.delay_us=delay};
 if(!m||!m->read||!m->write||!delay||gates(r))return -1;
 if((rd(r,0x40023830u)&0x25u)!=0x25u)return -1;
 for(unsigned i=0;i<2;i++){const bus *b=&buses[i];if(!unlocked(r,b->cs)||!unlocked(r,b->sck)||!unlocked(r,b->data))return -1;}
 for(unsigned i=0;i<2;i++){
  const bus *b=&buses[i];mode(r,b->data,0);
  level(r,b->cs,1);config(r,b->cs);mode(r,b->cs,1);
  level(r,b->sck,0);config(r,b->sck);mode(r,b->sck,1);
  config(r,b->data);level(r,b->data,0);mode(r,b->data,1);
 }
 r->ready=1;return 0;
}
static void begin(bsp_rf *r,const bus *b){level(r,b->cs,1);level(r,b->sck,0);pause(r,3);level(r,b->cs,0);pause(r,3);}
static void send(bsp_rf *r,const bus *b,uint32_t v,unsigned n){while(n){level(r,b->sck,0);level(r,b->data,(v>>(--n))&1u);pause(r,3);level(r,b->sck,1);pause(r,3);}}
static void end(bsp_rf *r,const bus *b){level(r,b->cs,1);pause(r,3);level(r,b->sck,0);level(r,b->data,0);mode(r,b->data,1);}
static int read_word(bsp_rf *r,unsigned i,uint8_t reg,uint16_t *value){
 const bus *b=&buses[i];begin(r,b);send(r,b,reg|0x80u,8);
 mode(r,b->data,0);pause(r,3); /* First data bit follows the address's last rising edge. */
 uint16_t v=0;
 for(unsigned j=0;j<16;j++){level(r,b->sck,1);pause(r,3);level(r,b->sck,0);pause(r,3);v=(uint16_t)((v<<1)|((rd(r,b->data.port+0x10)>>b->data.bit)&1u));}
 end(r,b);*value=v;return 0;
}
int bsp_rf_read(void *ctx,unsigned i,uint8_t reg,uint16_t *value){
 bsp_rf *r=ctx;if(!r||!r->ready||i>1||reg>127||!value||gates(r))return -1;
 return read_word(r,i,reg,value);
}
int bsp_rf_off_write(void *ctx,unsigned i,uint8_t reg,uint16_t value){
 bsp_rf *r=ctx;if(!r||!r->ready||i>1||gates(r))return -1;
 if(!((reg==0x33&&!(value&(i?0x1fu:0x3fu)))||(reg==0x36&&value==0x007f)||(reg==0x30&&!value)||(reg==0x37&&value==0x1d00)))return -1;
 const bus *b=&buses[i];begin(r,b);send(r,b,((uint32_t)reg<<16)|value,24);end(r,b);return 0;
}

/* Application RX only. PA4 is display, PF8 is qualified AF output.
 * PC15/PB11 PA gates, PC4/PC5 stay LOW, B never written by application.
 * No general-purpose register write API is exposed. */
int bsp_rf_rx_guard(bsp_rf *r){
 return !r||!r->ready||bsp_mmio_check_low(r->io,2,0x8030)||bsp_mmio_check_low(r->io,1,0x800);
}
int bsp_rf_rx_read(bsp_rf *r,uint8_t reg,uint16_t *v){
 if(!v||bsp_rf_rx_guard(r))return -1;
 switch(reg){case 0x33:case 0x36:case 0x30:case 0x38:case 0x39:case 0x63:case 0x64:case 0x65:case 0x67:break;default:return -1;}
 return read_word(r,0,reg,v);
}
int bsp_rf_rx_write(bsp_rf *r,uint8_t reg,uint16_t v){
 if(bsp_rf_rx_guard(r))return -1;
 bool ok=false;
 switch(reg){
 case 0x33:ok=v==0||v==0x10||v==0x20;break;
 case 0x36:ok=v==0x007f;break;
 case 0x30:ok=v==0||v==0x0200||v==0xbff1;break;
 case 0x37:ok=v==0x1d00||v==0x1f0f;break;
 case 0x13:ok=v==0x03be;break;case 0x12:ok=v==0x037b;break;
 case 0x11:ok=v==0x027b;break;case 0x10:ok=v==0x007a;break;
 case 0x14:ok=v==0x0019;break;case 0x49:ok=v==0x2a38;break;
 case 0x7b:ok=v==0x8420;break;case 0x43:ok=v==0x3028||v==0x4048;break;
 case 0x38:case 0x39:ok=true;break;
 case 0x51:ok=v==0;break;
 case 0x47:ok=v==0x6040||v==0x6140||v==0x6740;break;
 case 0x48:ok=v==0xb0a8;break;
 default:break;
 }
 if(!ok)return -1;
 const bus *b=&buses[0];begin(r,b);send(r,b,((uint32_t)reg<<16)|v,24);end(r,b);return 0;
}
int bsp_rf_rx_route(bsp_rf *r){
 if(bsp_rf_rx_guard(r))return -1;
 const pin p={0x40021400u,0};
 if(!unlocked(r,p))return -1;
 level(r,p,0);config(r,p);mode(r,p,1);
 return (rd(r,p.port)&3u)!=1u||(rd(r,p.port+0x14)&1u)?-1:0;
}
int bsp_rf_rx_audio(bsp_rf *r,bool open){
 if(!r||!r->ready)return -1;
 const pin p={0x40021400u,8};
 if(open&&bsp_rf_rx_guard(r))return -1;
 level(r,p,open);
 return ((rd(r,p.port+0x14)>>8)&1u)!=(unsigned)open?-1:0;
}
