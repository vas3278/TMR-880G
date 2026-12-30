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
 io.mute(io.ctx,false);assert(audio&&regs[0x48]==0xb0a8);
 for(unsigned gain=0;gain<=15;gain++){
  assert(rt_tmr_radio_gain(&r,gain)&&regs[0x48]==(0xb0a0u|gain)&&audio);
  unsigned count=writes;assert(rt_tmr_radio_gain(&r,gain)&&writes==count);
 }
 assert(!rt_tmr_radio_gain(&r,16)&&regs[0x48]==0xb0af);
 regs[0x67]=180;regs[0x65]=32;regs[0x63]=12;regs[0x64]=1234;
 TrProbeSample s;assert(io.sample(io.ctx,&s)&&s.rssi==180&&s.noise==32&&s.glitch==12&&s.voice==1234);
 assert(io.tune(io.ctx,336050000,TR_FMN)&&!audio&&regs[0x33]==0x20);
 assert(io.tune(io.ctx,121500000,TR_AM)&&regs[0x47]==0x6740&&regs[0x48]==0xb0af);
 #ifdef RT_AIS_UNIFIED
 assert(r.fast_rx&&settles==1); /* ordinary tunes use warm RX by default */
 #else
 assert(!r.fast_rx&&settles==3); /* archival build */
 #endif
 unsigned n=writes,base=settles;assert(io.tune(io.ctx,121500000,TR_AM)&&writes==n&&settles==base);
 /* Warm mode keeps RX power but PA/link safely off; after a
    cold off, the stock delay is still mandatory. */
 r.fast_rx=true;rt_tmr_radio_quiet(&r);assert(!r.tuned&&!audio&&regs[0x30]==0&&regs[0x36]==0x007f&&regs[0x37]==0x1f0f);
 unsigned quiet_writes=writes;r.prequiet_once=true;
 assert(io.tune(io.ctx,161975000,TR_FMW)&&settles==base&&r.tuned&&!r.prequiet_once&&!r.last_tune_cold);
 assert(writes-quiet_writes==10); /* no repeated three quiet writes */
 rt_tmr_radio_quiet(&r);unsigned regular=writes;
 assert(io.tune(io.ctx,161975000,TR_FMW)&&writes-regular==13); /* normal path still checks/shuts down */
 rt_tmr_radio_off(&r);assert(regs[0x37]==0x1d0f);
 r.prequiet_once=true;assert(io.tune(io.ctx,162025000,TR_FMW)&&settles==base+1&&r.last_tune_cold&&!r.prequiet_once);
 r.fast_rx=false;assert(io.tune(io.ctx,156800000,TR_FMW)&&settles==base+2);
 fail_reg=0x38;assert(!io.tune(io.ctx,145620000,TR_FMN)&&r.fault&&!r.tuned&&!audio&&regs[0x30]==0&&regs[0x36]==0x007f&&regs[0x33]==0);
 n=writes;assert(!io.tune(io.ctx,156800000,TR_FMW)&&writes==n);
 puts("TMR adapter: key mapping, primary VHF/UHF tune, raw samples, mute, no TX, fail-closed OK");
}
