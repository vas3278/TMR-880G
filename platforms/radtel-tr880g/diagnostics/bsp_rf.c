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
static void end(bsp_rf *r,const bus *b){
 level(r,b->cs,1);pause(r,3);level(r,b->sck,0);level(r,b->data,0);mode(r,b->data,1);
 /* A complete register word is about 150 us; an entire tune is several
  * ms. Service unrelated UART RX only with CS high, never mid-word. */
 if(r->idle_service)r->idle_service();
}
/* Common physical write only: callers retain all access/PA guards. */
static __attribute__((noinline,noclone)) void write_word(bsp_rf*r,unsigned i,uint8_t reg,uint16_t v){
 const bus*b=&buses[i];begin(r,b);send(r,b,((uint32_t)reg<<16)|v,24);end(r,b);
}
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
 write_word(r,i,reg,value);return 0;
}

/* Application RX only. PA4 is display, PF8 is qualified AF output.
 * PC15/PB11 PA gates, PC4/PC5 stay LOW, B never written by application.
 * No general-purpose register write API is exposed. */
int bsp_rf_rx_guard(bsp_rf *r){
 return !r||!r->ready||bsp_mmio_check_low(r->io,2,0x8030)||bsp_mmio_check_low(r->io,1,0x800);
}
int bsp_rf_rx_read(bsp_rf *r,uint8_t reg,uint16_t *v){
 if(!v||bsp_rf_rx_guard(r))return -1;
 switch(reg){case 0x3b:case 0x3c:case 0x3d:case 0x3e:case 0x37:case 0x33:case 0x36:case 0x30:case 0x38:case 0x39:case 0x48:case 0x63:case 0x64:case 0x65:case 0x67:break;default:return -1;}
 return read_word(r,0,reg,v);
}
int bsp_rf_rx_write(bsp_rf *r,uint8_t reg,uint16_t v){
 if(bsp_rf_rx_guard(r))return -1;
 bool ok=false;
 switch(reg){
 case 0x33:ok=v==0||v==0x10||v==0x20;break;
 case 0x36:ok=v==0x007f;break;
 case 0x30:ok=v==0||v==0x0200||v==0xbff1;break;
 case 0x37:ok=v==0x1d00||v==0x1d0f||v==0x1f0f;break;
 case 0x13:ok=v==0x03be;break;case 0x12:ok=v==0x037b;break;
 case 0x11:ok=v==0x027b;break;case 0x10:ok=v==0x007a;break;
 case 0x14:ok=v==0x0019;break;case 0x49:ok=v==0x2a38;break;
 case 0x7b:ok=v==0x8420;break;case 0x43:ok=v==0x3028||v==0x4048;break;
 case 0x38:case 0x39:ok=true;break;
 case 0x51:ok=v==0;break;
 case 0x47:ok=v==0x6040||v==0x6140||v==0x6740;break;
 case 0x48:ok=(v&0xfff0u)==0xb0a0u;break;
 default:break;
 }
 if(!ok)return -1;
 write_word(r,0,reg,v);return 0;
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

/* RT880 1.16 ordinary V/U TX: PC3 LOW selects internal microphone,
 * PF0 LOW selects V/U; PC15/PB11 are HF gates and must stay LOW.
 * A33 bit3 (VHF) / bit2 (UHF) and A36 enable primary PA only.
 * Never activate chip B or an HF gate here. */
static void write_a(bsp_rf *r,uint8_t reg,uint16_t v){
 write_word(r,0,reg,v);
}
/* Related stock 1.16 cold prefix 04DC0..04E62, with documented
 * nominal 26MHz reference, explicit safe off and no stock TX activation.
 * Do not reset chip B, write NOR, or modify factory frequency offsets. */
int bsp_rf_cold_init(bsp_rf *r){
 if(bsp_rf_rx_guard(r)||bsp_mmio_check_low(r->io,5,0x100))return -1;
 write_a(r,0x33,0);write_a(r,0x36,0x007f);write_a(r,0x30,0);
 write_a(r,0x00,0x8000);pause(r,10000);
 write_a(r,0x00,0);pause(r,10000);
 write_a(r,0x33,0);write_a(r,0x36,0x007f);write_a(r,0x30,0);
 /* After reset, force documented 26MHz setting, preserve undefined low bits. */
 uint16_t ref,comp,lo,hi,ifword,band,pa,link,gate;
 if(read_word(r,0,0x3c,&ref)||ref==0xffffu)goto fail;
 write_a(r,0x3b,0x5880);write_a(r,0x3c,(uint16_t)(0x4f80u|(ref&0x3fu)));
 write_a(r,0x37,0x1d0f);pause(r,10000);
 static const uint16_t init[][2]={
  {0x13,0x03be},{0x12,0x037b},{0x11,0x027b},{0x10,0x007a},
  {0x14,0x0019},{0x49,0x2a38},{0x7b,0x8420},{0x33,0},{0x34,0},{0x35,0},
  {0x1e,0x4c58},{0x1f,0xa656},{0x3d,0x2aab},{0x3e,0xa037},{0x7d,0xe950},
  {0x26,0x13a0},{0x28,0x6b38},{0x29,0xab40},{0x51,0},{0x70,0},{0x71,0},{0x47,0x6040}
 };
 for(unsigned i=0;i<sizeof init/sizeof init[0];i++)write_a(r,(uint8_t)init[i][0],init[i][1]);
 if(read_word(r,0,0x31,&comp)||comp==0xffffu)goto fail;
 write_a(r,0x31,(uint16_t)(comp&~8u));
 if(read_word(r,0,0x3b,&lo)||read_word(r,0,0x3c,&hi)||
    read_word(r,0,0x3d,&ifword)||read_word(r,0,0x3e,&band)||
    read_word(r,0,0x36,&pa)||read_word(r,0,0x30,&link)||read_word(r,0,0x33,&gate)||
    lo!=0x5880u||(hi&0xffc0u)!=0x4f80u||ifword!=0x2aabu||band!=0xa037u||
    pa!=0x007fu||link||gate||bsp_rf_rx_guard(r)||bsp_mmio_check_low(r->io,5,0x100))goto fail;
 return 0;
fail:
 write_a(r,0x33,0);write_a(r,0x36,0x007f);write_a(r,0x30,0);write_a(r,0x37,0x1d00);
 return -1;
}
int bsp_rf_tx_guard(bsp_rf *r){
 if(bsp_rf_rx_guard(r)||bsp_mmio_check_low(r->io,5,0x100))return -1;
 const uint32_t a=0x40020800u,pf=0x40021400u;
 if((rd(r,pf)&3u)!=1u||(rd(r,pf+0x14)&1u))return -1;
 return (rd(r,a+0x14)&8u)||(rd(r,a+4)&8u)||(rd(r,a+12)&0xc0u)||
 (rd(r,a)&0xc0u)!=0x40u||(rd(r,a+8)&0xc0u)!=0x80u?-1:0;
}
int bsp_rf_tx_prepare(bsp_rf *r){
 if(bsp_rf_rx_guard(r)||bsp_rf_rx_audio(r,false))return -1;
 const pin mic={0x40020800u,3};
 if(!unlocked(r,mic))return -1;
 level(r,mic,0);config(r,mic);mode(r,mic,1);
 if(bsp_rf_rx_route(r))return -1;
 return bsp_rf_tx_guard(r);
}
int bsp_rf_tx_read(bsp_rf *r,uint8_t reg,uint16_t *v){
 if(!v||bsp_rf_tx_guard(r))return -1;
 switch(reg){case 0x31:case 0x33:case 0x36:case 0x30:case 0x38:case 0x39:break;default:return -1;}
 return read_word(r,0,reg,v);
}
int bsp_rf_tx_write(bsp_rf *r,uint8_t reg,uint16_t v){
 if(bsp_rf_tx_guard(r))return -1;
 bool ok=false;
 switch(reg){
 case 0x33:ok=v==0||v==4||v==8;break;
 case 0x36:ok=v==0x007f||((v&0x03ffu)==0x00ffu&&(v>>10)>0);break;
 case 0x30:ok=v==0||v==0x0200||v==0xc1fe;break;
 case 0x37:ok=v==0x1d00||v==0x1d0f;break;
 case 0x43:ok=v==0x3028||v==0x4048;break;
 case 0x47:ok=v==0x6040||v==0x6140;break;
 case 0x51:ok=v==0||v==0x9041||v==0x802c||v==0xa02c;break;
 case 0x07:ok=v<=0x1fffu;break;case 0x08:ok=v<=0x0fffu||(v>=0x8000u&&v<=0x87ffu);break;
 case 0x70:ok=v==0;break;case 0x71:ok=v==0x68dc;break;
 case 0x31:ok=!(v&0xau)&&v!=0xffffu;break;
 case 0x28:ok=v==0x6b38;break;case 0x29:ok=v==0xab40;break;
 case 0x3e:ok=v==0xa037;break;
 case 0x44:case 0x45:case 0x74:case 0x40:case 0x38:case 0x39:ok=true;break;
 case 0x7d:ok=v>=0xe940u&&v<=0xe95fu;break;case 0x52:ok=v==0x028f;break;
 default:break;
 }
 if(!ok)return -1;
 write_a(r,reg,v);return 0;
}
int bsp_rf_tx_shutdown(bsp_rf *r){
 if(!r||!r->ready)return -1;
 /* Attempt all shutdown writes even after a GPIO/readback error. */
 int e=0;
 if(bsp_mmio_low(r->io,2,0x8030))e=-1;
 if(bsp_mmio_low(r->io,1,0x800))e=-1;
 if(bsp_mmio_low(r->io,5,0x100))e=-1;
 write_a(r,0x33,0);write_a(r,0x36,0x007f);write_a(r,0x30,0);
 write_a(r,0x70,0);write_a(r,0x47,0x6040);write_a(r,0x37,0x1d0f);
 uint16_t a=0xffff,b=0xffff,c=0xffff;
 if(read_word(r,0,0x33,&a)||read_word(r,0,0x36,&b)||read_word(r,0,0x30,&c))e=-1;
 if(a||b!=0x007f||c||bsp_rf_tx_guard(r))e=-1;
 return e;
}

/* Documented BK4819 V3 2B[10:8] RX filter bypass, 31[3] compander,
 * 30[8] discriminator. Only A RX route; PA stays off. Save/restore
 * original voice and RF filter values rather than changing the voice profile. */
int bsp_rf_ais_begin(bsp_rf *r,bsp_rf_ais_state *s){
 if(!s||bsp_rf_rx_guard(r))return -1;
 uint16_t pa,link,gate;
 if(read_word(r,0,0x36,&pa)||read_word(r,0,0x30,&link)||read_word(r,0,0x33,&gate)||pa!=0x007f||link!=0||gate!=0)return -1;
 if(read_word(r,0,0x2b,&s->filters)||read_word(r,0,0x31,&s->compander)||read_word(r,0,0x43,&s->bandwidth)||
    read_word(r,0,0x48,&s->af_gain)||read_word(r,0,0x4b,&s->alc)||
    s->filters==0xffffu||s->compander==0xffffu||s->bandwidth==0xffffu||s->af_gain==0xffffu||s->alc==0xffffu)return -1;
 s->saved=true;return 0;
}
int bsp_rf_ais_config(bsp_rf *r,const bsp_rf_ais_state *s,unsigned profile,bool wide){
 if(!s||!s->saved||(profile!=1u&&profile!=2u)||bsp_rf_rx_guard(r))return -1;
 uint16_t pa,link,gate,a,b,c,d;
 if(read_word(r,0,0x36,&pa)||read_word(r,0,0x30,&link)||read_word(r,0,0x33,&gate)||
    pa!=0x007f||link!=0xbff1u||gate!=0x10u)return -1;
 uint16_t filters=(uint16_t)(s->filters|0x0700u);
 uint16_t comp=(uint16_t)(s->compander&~8u);
 uint16_t ctrl=profile==2u?0xbef1u:0xbff1u;
 /* V3 REG43 14:12 and 11:9 select normal/weak RF filters.
    Preserve the stock 25 kHz mode bits and all remaining fields. */
 uint16_t bw=wide?BSP_RF_AIS_BW_WIDE:BSP_RF_AIS_BW_STOCK;
 write_a(r,0x43,bw);write_a(r,0x2b,filters);write_a(r,0x31,comp);write_a(r,0x30,ctrl);
 if(read_word(r,0,0x2b,&a)||read_word(r,0,0x31,&b)||read_word(r,0,0x30,&c)||read_word(r,0,0x43,&d))return -1;
 if(a!=filters||b!=comp||c!=ctrl||d!=bw)return -1;
 /* PC4/PC5 already verified LOW by RX guard (A source); PF8 opens
    the SAME audio path as ordinary TMR. Never enable the secondary PA. */
 #ifdef RT_AIS_LIVE
 return bsp_rf_rx_audio(r,false); /* PA5 is upstream of the speaker gate. */
#else
 return bsp_rf_rx_audio(r,true);
#endif
}
static int ais_gain_apply(bsp_rf *r,const bsp_rf_ais_state *s,unsigned db){
 /* REG48 voice baseline B0A8, AF gain field in 0.5 dB steps.
    +18 exactly matches the measured PA5 corpus B2E8. */
 uint16_t gain=(uint16_t)(0xb0a8u+db*32u);
 uint16_t alc=(uint16_t)(s->alc|0x20u);
 write_a(r,0x48,gain);write_a(r,0x4b,alc);
 uint16_t read_gain,read_alc;
 if(read_word(r,0,0x48,&read_gain)||read_word(r,0,0x4b,&read_alc)||read_gain!=gain||read_alc!=alc)return -1;
 return 0;
}
int bsp_rf_ais_gain(bsp_rf *r,const bsp_rf_ais_state *s,unsigned db){
 if(!s||!s->saved||db>24u||db%6u||bsp_rf_rx_guard(r))return -1;
 uint16_t pa,link,gate;
 if(read_word(r,0,0x36,&pa)||read_word(r,0,0x30,&link)||read_word(r,0,0x33,&gate)||
    pa!=0x007f||(link!=0xbef1u&&link!=0xbff1u)||gate!=0x10u)return -1;
 return ais_gain_apply(r,s,db);
}
int bsp_rf_ais_config_gain(bsp_rf *r,const bsp_rf_ais_state *s,unsigned profile,bool wide,unsigned db){
 /* One RX-only transaction: config verified PA/link/gate and link readback.
    Keep the GPIO guard and gain/ALC readback; no second RF gate probe. */
 if(db>24u||db%6u||bsp_rf_ais_config(r,s,profile,wide)||bsp_rf_rx_guard(r))return -1;
 return ais_gain_apply(r,s,db);
}
int bsp_rf_ais_end(bsp_rf *r,bsp_rf_ais_state *s){
 if(!s||!s->saved)return 0;
 if(bsp_rf_rx_guard(r))return -1;
 uint16_t pa,link,a,b,d,g,l;
 if(read_word(r,0,0x36,&pa)||read_word(r,0,0x30,&link)||pa!=0x007f||link!=0)return -1;
 write_a(r,0x2b,s->filters);write_a(r,0x31,s->compander);write_a(r,0x43,s->bandwidth);write_a(r,0x48,s->af_gain);write_a(r,0x4b,s->alc);
 if(read_word(r,0,0x2b,&a)||read_word(r,0,0x31,&b)||read_word(r,0,0x43,&d)||read_word(r,0,0x48,&g)||read_word(r,0,0x4b,&l)||a!=s->filters||b!=s->compander||d!=s->bandwidth||g!=s->af_gain||l!=s->alc)return -1;
 s->saved=false;return 0;
}

/* Engineering receiver only. Explicit RX register whitelist, readback and
 * restore; no arbitrary address writes and no B/PA enable. BK4819 V3 list:
 * 2B RX filter bypass, 43 normal/weak RF bandwidth, 48 AF stages,
 * 4B bit 5 ALC bypass, 7E AGC/DC, 54/55/75 RX equalizer coefficients. */
static const uint8_t air_regs[]={0x2b,0x31,0x43,0x48,0x4b,0x47,0x30,0x33};
/* Preserve AIRREC2 wire offsets. Slots 5..8 are absent, never probed. */
static const uint8_t air_slots[]={0,1,2,3,4,9,10,11};
_Static_assert(sizeof air_regs==sizeof air_slots && sizeof air_regs==BSP_AIR_SAVED+2u,"AIR register layout");
static int air_off(bsp_rf*r){
 uint16_t pa,link,gate;
 return bsp_rf_rx_guard(r)||read_word(r,0,0x36,&pa)||read_word(r,0,0x30,&link)||
  read_word(r,0,0x33,&gate)||pa!=0x007fu||link!=0||gate!=0;
}
int bsp_rf_air_begin(bsp_rf*r,bsp_rf_air_state*s){
 if(!s||s->saved||air_off(r))return -1;
 for(unsigned i=0;i<BSP_AIR_SAVED;i++)if(read_word(r,0,air_regs[i],&s->old[i])||s->old[i]==0xffffu)return -(int)(0x100u+air_regs[i]);
 s->saved=true;return 0;
}
int bsp_rf_air_config(bsp_rf*r,const bsp_rf_air_state*s,const TrAirSettings*c,uint16_t actual[BSP_RF_AIR_REGS]){
 if(!s||!s->saved||!c||!actual||!tr_air_valid(c)||bsp_rf_rx_guard(r))return -1;
 uint16_t pa,link,gate;
 if(read_word(r,0,0x36,&pa)||read_word(r,0,0x30,&link)||read_word(r,0,0x33,&gate)||
    pa!=0x007fu||link!=0xbff1u||gate!=(c->hz<260000000u?0x10u:0x20u))return -1;
 uint16_t v[BSP_AIR_SAVED];for(unsigned i=0;i<BSP_AIR_SAVED;i++)v[i]=s->old[i];
 v[0]=(uint16_t)((v[0]&~0x0700u)|(!c->hpf?0x0400u:0)|(!c->lpf?0x0200u:0)|(!c->deemph?0x0100u:0));
 v[1]=(uint16_t)((v[1]&~8u)|(c->comp?8u:0u));
 /* Preserve all non-RX fields of the established 25 kHz base. */
 v[2]=(uint16_t)((0x3028u&~0x7e34u)|((unsigned)c->bw<<12)|((unsigned)c->weak<<9)|((unsigned)c->bwmode<<4)|(c->fmgain?4u:0));
 /* Gain2 baseline code 10; one code = 0.5 dB. gain field encoded +4. */
 v[3]=(uint16_t)(0xb000u|((unsigned)c->gain1<<10)|((2u+2u*c->gain)<<4)|c->dac);
 v[4]=(uint16_t)((v[4]&~0x20u)|(c->alc?0:0x20u));
 v[5]=c->mode==2u?0x6740u:0x6140u; /* existing AM / FM AF selection */
 for(unsigned i=0;i<BSP_AIR_SAVED;i++)write_a(r,air_regs[i],v[i]);
 write_a(r,0x30,c->mode==0u?0xbef1u:0xbff1u);
 for(unsigned i=5;i<=8;i++)actual[i]=0xffffu;
 for(unsigned i=0;i<sizeof air_regs;i++){
  unsigned slot=air_slots[i];
  if(read_word(r,0,air_regs[i],&actual[slot]))return -(int)(0x200u+air_regs[i]);
  if(actual[slot]!=(i<BSP_AIR_SAVED?v[i]:i==BSP_AIR_SAVED?(c->mode==0u?0xbef1u:0xbff1u):gate))return -(int)(0x200u+air_regs[i]);
 }
 return bsp_rf_rx_audio(r,false);
}
int bsp_rf_air_end(bsp_rf*r,bsp_rf_air_state*s){
 if(!s||!s->saved)return 0;
 if(air_off(r))return -1;
 for(unsigned i=0;i<BSP_AIR_SAVED;i++){write_a(r,air_regs[i],s->old[i]);}
 for(unsigned i=0;i<BSP_AIR_SAVED;i++){uint16_t v;if(read_word(r,0,air_regs[i],&v)||v!=s->old[i])return -1;}
 s->saved=false;return 0;
}

