#include "tmr_radio.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint16_t regs[128];static unsigned writes,audio,route,fail_reg=255,settles;
static void delay(void *ctx,unsigned us){(void)ctx;assert(us==10000u&&regs[0x37]==0x1f0f&&regs[0x30]==0&&regs[0x36]==0x007f);settles++;}
int bsp_rf_rx_write(bsp_rf *r,uint8_t reg,uint16_t value){
 (void)r;writes++;
 if(reg==fail_reg)return -1;
 assert(reg!=0x36||value==0x007f);
 assert(reg!=0x33||value==0||value==0x10||value==0x20);
 assert(reg!=0x30||value==0||value==0x0200||value==0xbff1);
 regs[reg]=value;return 0;
}
int bsp_rf_rx_read(bsp_rf *r,uint8_t reg,uint16_t *value){(void)r;*value=regs[reg];return 0;}
int bsp_rf_rx_route(bsp_rf *r){(void)r;route++;return 0;}
int bsp_rf_rx_audio(bsp_rf *r,bool on){(void)r;audio=on;return 0;}
int main(void){
 static const TrKey expected[]={K1,K4,K7,KSTAR,K2,K5,K8,K0,K3,K6,K9,KF,KM,KUP,KDOWN,KEXIT};
 for(unsigned i=0;i<16;i++)assert(rt_tmr_key((uint16_t)(1u<<i))==expected[i]);
 assert(rt_tmr_key(0)==KNONE&&rt_tmr_key(0x11)==KNONE);
 assert(rt_tmr_ptt(1,4095)==1&&rt_tmr_ptt(0,1310)==4&&rt_tmr_ptt(0,2465)==2&&rt_tmr_ptt(0,2990)==0xff&&rt_tmr_ptt(0,1080)==0xff&&rt_tmr_ptt(1,65535)==0xff);
 bsp_rf b={.delay_us=delay};RtTmrRadio r;rt_tmr_radio_init(&r,&b);TrRxIO io=rt_tmr_radio_io(&r);
 assert(io.tune(io.ctx,156800000,TR_FMW)&&r.tuned&&regs[0x33]==0x10);
 assert((((uint32_t)regs[0x39]<<16)|regs[0x38])==15680000u);
 io.mute(io.ctx,false);assert(audio);
 regs[0x67]=180;regs[0x65]=32;regs[0x63]=12;regs[0x64]=1234;
 TrProbeSample s;assert(io.sample(io.ctx,&s)&&s.rssi==180&&s.noise==32&&s.glitch==12&&s.voice==1234);
 assert(io.tune(io.ctx,336050000,TR_FMN)&&!audio&&regs[0x33]==0x20);
 assert(io.tune(io.ctx,121500000,TR_AM)&&regs[0x47]==0x6740);
 unsigned n=writes;assert(settles==3&&io.tune(io.ctx,121500000,TR_AM)&&writes==n&&settles==3);
 fail_reg=0x38;assert(!io.tune(io.ctx,145620000,TR_FMN)&&r.fault&&!r.tuned&&!audio&&regs[0x30]==0&&regs[0x36]==0x007f&&regs[0x33]==0);
 n=writes;assert(!io.tune(io.ctx,156800000,TR_FMW)&&writes==n);
 puts("TMR adapter: key mapping, primary VHF/UHF tune, raw samples, mute, no TX, fail-closed OK");
}
