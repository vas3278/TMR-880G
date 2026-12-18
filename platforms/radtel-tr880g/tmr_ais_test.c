#include "tmr_ais.h"
#include <assert.h>
#include <stdio.h>
static unsigned tunes,starts,pauses;static uint32_t hz;
static bool tune(void *ctx,uint32_t f){(void)ctx;tunes++;hz=f;return true;}
static bool capture(void *ctx){(void)ctx;starts++;return true;}
static void pause(void *ctx){(void)ctx;pauses++;}
int main(int argc,char **argv){
 static RtTmrAis a;RtTmrAisIO io={.tune=tune,.capture=capture,.pause=pause};
 rt_tmr_ais_enter(&a);rt_tmr_ais_step(&a,&io,0);assert(tunes==1&&hz==161975000&&!a.capture);
 rt_tmr_ais_step(&a,&io,1);rt_tmr_ais_step(&a,&io,13);assert(a.capture&&starts==1);
 uint16_t samples[256];for(unsigned i=0;i<256;i++)samples[i]=2048;
 rt_tmr_ais_block(&a,samples,256,14);assert(a.samples==256&&a.stat_min==2048&&a.stat_max==2048&&!a.stats_valid&&!a.frames[0]);
 rt_tmr_ais_modem_hint(&a,a.epoch+1,256);assert(!a.modem_events);
 rt_tmr_ais_modem_hint(&a,a.epoch,270);assert(a.modem_events==1&&a.demod.hint_valid);
 rt_tmr_ais_gap(&a);assert(a.gaps==1&&!a.demod.samples&&!a.demod.hint_valid&&a.modem_events==1);
 rt_tmr_ais_mode(&a,RT_AIS_CH2);rt_tmr_ais_step(&a,&io,15);
 assert(tunes==2&&hz==162025000&&!a.capture);
 rt_tmr_ais_step(&a,&io,16);rt_tmr_ais_step(&a,&io,28);assert(a.capture&&starts==2);
 rt_tmr_ais_block(&a,samples,256,29);rt_tmr_ais_step(&a,&io,130);assert(a.fault&&!a.capture);
 rt_tmr_ais_leave(&a,&io);assert(a.schedule.phase==RT_AIS_STOP&&pauses>=3);
 rt_tmr_ais_enter(&a);assert(!a.fault&&a.config.mode==RT_AIS_CH1);
 /* Profile changes pause, retune, restart capture and discard old statistics. */
 rt_tmr_ais_step(&a,&io,140);rt_tmr_ais_step(&a,&io,141);rt_tmr_ais_step(&a,&io,153);
 assert(a.capture&&a.profile==RT_AIS_DISC);
 rt_tmr_ais_profile(&a,&io,RT_AIS_VOICE);assert(!a.capture&&!a.stats_valid&&a.schedule.phase==RT_AIS_STOP);
 rt_tmr_ais_step(&a,&io,154);rt_tmr_ais_step(&a,&io,155);rt_tmr_ais_step(&a,&io,167);
 assert(a.capture&&a.profile==RT_AIS_VOICE);
 for(unsigned i=0;i<256;i++)samples[i]=(i&1)?2148:1948;
 for(unsigned ms=168;ms<=1173;ms+=5){rt_tmr_ais_block(&a,samples,256,ms);rt_tmr_ais_step(&a,&io,ms);}
 assert(a.stats_valid&&a.min==1948&&a.max==2148&&a.rms==100&&!a.frames[0]);
 rt_tmr_ais_profile(&a,&io,RT_AIS_RAW);assert(!a.capture&&!a.stats_valid);
 rt_tmr_ais_profile(&a,&io,RT_AIS_DISC);assert(a.profile==RT_AIS_DISC);
 rt_tmr_ais_enter(&a);
 rt_tmr_ais_step(&a,&io,10);rt_tmr_ais_step(&a,&io,11);rt_tmr_ais_step(&a,&io,23);
 assert(a.capture);a.demod.locked=a.demod.track_flag=true;
 rt_tmr_ais_step(&a,&io,24);a.last_block_ms=204;
 unsigned starts_before=starts;
 rt_tmr_ais_step(&a,&io,204);
 assert(a.capture&&starts==starts_before+1&&a.gaps==1&&!a.demod.samples);
 rt_tmr_ais_leave(&a,&io);rt_tmr_ais_enter(&a);
 puts("PASS: primary AIS profiles, RF retune, AC RMS, fixed A/B, settle, ADC gap and capture timeout");
 if(argc>=2){
  FILE *in=fopen(argv[1],"rb");assert(in);
  rt_tmr_ais_step(&a,&io,200);rt_tmr_ais_step(&a,&io,201);rt_tmr_ais_step(&a,&io,213);
  assert(a.capture&&a.schedule.channel==0);
  uint32_t now=214;size_t n;
  while((n=fread(samples,sizeof samples[0],256,in))!=0){rt_tmr_ais_block(&a,samples,(unsigned)n,now);now+=6;}
  fclose(in);assert(a.frames[0]==1&&a.store.records[0].mmsi==123456789u&&a.store.records[0].fix.valid);
  assert(a.corr_result.valid&&a.corr_result.ok[0]==1&&a.corr_result.last.mmsi==123456789u);
  assert(a.corr_result.path>=2u&&a.corr_result.path<=4u&&a.path_ok[a.corr_result.path-1u]==1u);
  assert(a.corr_result.last.fix.sog_ckn==1230&&a.corr_result.last.fix.cog_cdeg==9000&&!a.modem_result.valid);
  puts("PASS: synthetic ADC12 -> correlation -> NRZI/HDLC/FCS -> decoded target store");
  if(argc==3){
   FILE *mod=fopen(argv[2],"r");assert(mod);unsigned t,level;
   while(fscanf(mod,"%u %u",&t,&level)==2)rt_tmr_ais_modem_sample(&a,a.epoch,t,level!=0,now);
   fclose(mod);
   assert(a.modem_result.ok[0]==1&&a.modem_result.last.mmsi==123456789u&&a.modem_result.last.fix.valid);
   assert(a.modem_result.last.fix.sog_ckn==1230&&a.modem_result.last.fix.cog_cdeg==9000);
   assert(a.corr_result.ok[0]==1&&a.modem_gaps>=2&&a.modem_reads>100);
   assert(a.modem_result.valid&&a.corr_result.valid);
   rt_tmr_ais_modem_sample(&a,a.epoch+1,0,false,now);assert(a.modem_result.ok[0]==1);
   rt_tmr_ais_compare_clear(&a);assert(!a.modem_result.valid&&!a.corr_result.valid&&!a.modem_reads&&!a.modem_gaps);
   puts("PASS: independent ideal E6 level replay, timing gaps, corrupted FCS, matching payload and separate counts");
   uint32_t nstarts=starts;
   rt_tmr_ais_baseline(&a,&io,true);
   assert(a.baseline_enabled&&!a.demod.baseline_disabled&&!a.capture&&!a.corr_result.valid&&!a.path_ok[0]);
   rt_tmr_ais_step(&a,&io,now);rt_tmr_ais_step(&a,&io,now+1);rt_tmr_ais_step(&a,&io,now+13);
   assert(a.capture&&starts==nstarts+1&&!a.demod.baseline_disabled);
   rt_tmr_ais_baseline(&a,&io,false);
   assert(!a.baseline_enabled&&a.demod.baseline_disabled&&!a.capture);
   puts("PASS: legacy optional mode, fresh DMA epoch and independent source counters");
  }
 }
}

