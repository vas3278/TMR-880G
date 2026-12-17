#include "tmr_ais.h"
#include <assert.h>
#include <stdio.h>
static unsigned tunes,starts,pauses;static uint32_t hz;
static bool tune(void *ctx,uint32_t f){(void)ctx;tunes++;hz=f;return true;}
static bool capture(void *ctx){(void)ctx;starts++;return true;}
static void pause(void *ctx){(void)ctx;pauses++;}
int main(void){
 static RtTmrAis a;RtTmrAisIO io={.tune=tune,.capture=capture,.pause=pause};
 rt_tmr_ais_enter(&a);rt_tmr_ais_step(&a,&io,0);assert(tunes==1&&hz==161975000&&!a.capture);
 rt_tmr_ais_step(&a,&io,1);rt_tmr_ais_step(&a,&io,13);assert(a.capture&&starts==1);
 uint16_t samples[256];for(unsigned i=0;i<256;i++)samples[i]=2048;
 rt_tmr_ais_block(&a,samples,256,14);assert(a.samples==256&&a.min==2048&&a.max==2048&&!a.frames[0]);
 rt_tmr_ais_gap(&a);assert(a.gaps==1&&!a.demod.samples);
 rt_tmr_ais_mode(&a,RT_AIS_CH2);rt_tmr_ais_step(&a,&io,15);
 assert(tunes==2&&hz==162025000&&!a.capture);
 rt_tmr_ais_step(&a,&io,16);rt_tmr_ais_step(&a,&io,28);assert(a.capture&&starts==2);
 rt_tmr_ais_block(&a,samples,256,29);rt_tmr_ais_step(&a,&io,130);assert(a.fault&&!a.capture);
 rt_tmr_ais_leave(&a,&io);assert(a.schedule.phase==RT_AIS_STOP&&pauses>=3);
 rt_tmr_ais_enter(&a);assert(!a.fault&&a.config.mode==RT_AIS_CH1);
 puts("PASS: primary AIS executor fixed A/B, tune acknowledgement, settle, ADC gap and capture timeout");
}
