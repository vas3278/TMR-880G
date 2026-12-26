#include "tmr_ais.h"
#include <assert.h>
#include <stdio.h>
static unsigned tunes,starts,pauses;static uint32_t hz;
static bool tune(void *ctx,uint32_t f){(void)ctx;tunes++;hz=f;return true;}
static bool capture(void *ctx){(void)ctx;starts++;return true;}
static void pause(void *ctx){(void)ctx;pauses++;}
int main(int argc,char **argv){
 /* Monotone thresholds, measured level 3, open/strict and missing read. */
 for(unsigned l=1;l<9;l++){assert(rt_tmr_ais_sql_noise(l)>=rt_tmr_ais_sql_noise(l+1));assert(rt_tmr_ais_sql_delta(l)<=rt_tmr_ais_sql_delta(l+1));}
 assert(rt_tmr_ais_sql_accept(0,127,0,false,0));
 assert(rt_tmr_ais_sql_accept(3,74,0,false,0));
 assert(rt_tmr_ais_sql_accept(3,76,80,true,0));
 assert(!rt_tmr_ais_sql_accept(3,78,81,true,899));
 assert(rt_tmr_ais_sql_accept(3,78,81,true,900));
 assert(rt_tmr_ais_sql_accept(9,42,0,false,0));
 assert(!rt_tmr_ais_sql_accept(9,43,127,true,1000));
 assert(rt_tmr_ais_sql_accept(9,128,0,false,0));
 static RtTmrAis a;RtTmrAisIO io={.tune=tune,.capture=capture,.pause=pause};
 rt_tmr_ais_enter(&a);rt_tmr_ais_step(&a,&io,0);assert(tunes==1&&hz==161975000&&!a.capture);
 rt_tmr_ais_step(&a,&io,1);rt_tmr_ais_step(&a,&io,13);assert(a.capture&&starts==1);
 uint16_t samples[256];for(unsigned i=0;i<256;i++)samples[i]=2048;
 rt_tmr_ais_noise_read(&a,128,63);rt_tmr_ais_noise_read(&a,128,1);
 rt_tmr_ais_noise_read(&a,700,1);rt_tmr_ais_noise_read(&a,220,128);
 assert(a.noise.have==1);
 rt_tmr_ais_block(&a,samples,256,14);assert(a.noise.stat[0].count==1&&a.noise.stat[0].mean==63&&!a.noise.stat[1].count);
 rt_tmr_ais_block(&a,samples,256,14);assert(a.noise.stat[0].count==1); /* old sample too far */
 assert(a.samples==512&&a.stat_min==2048&&a.stat_max==2048&&!a.stats_valid&&!a.frames[0]);
 rt_tmr_ais_modem_hint(&a,a.epoch+1,512);assert(!a.modem_events);
 rt_tmr_ais_modem_hint(&a,a.epoch,526);assert(a.modem_events==1&&a.demod.hint_valid);
 rt_tmr_ais_gap(&a);assert(a.gaps==1&&!a.demod.samples&&!a.demod.hint_valid&&a.modem_events==1&&!a.noise.have&&a.noise.stat[0].count==1);
 rt_tmr_ais_mode(&a,RT_AIS_CH2);rt_tmr_ais_step(&a,&io,15);
 assert(tunes==2&&hz==162025000&&!a.capture&&!a.noise.stat[0].count);
 rt_tmr_ais_step(&a,&io,16);rt_tmr_ais_step(&a,&io,28);assert(a.capture&&starts==2);
 rt_tmr_ais_block(&a,samples,256,29);rt_tmr_ais_step(&a,&io,130);assert(a.fault&&!a.capture);
 rt_tmr_ais_leave(&a,&io);assert(a.schedule.phase==RT_AIS_STOP&&pauses>=3);
 rt_tmr_ais_enter(&a);assert(!a.fault&&a.config.mode==RT_AIS_CH1);
 /* Profile changes pause, retune, restart capture and discard old statistics. */
 rt_tmr_ais_step(&a,&io,140);rt_tmr_ais_step(&a,&io,141);rt_tmr_ais_step(&a,&io,153);
 assert(a.capture&&a.profile==RT_AIS_DISC&&a.wide_rf);
 rt_tmr_ais_profile(&a,&io,(RtAisProfile)0);assert(a.capture&&a.profile==RT_AIS_DISC);
 rt_tmr_ais_cycle_profile(&a,&io);assert(!a.capture&&!a.stats_valid&&a.schedule.phase==RT_AIS_STOP);
 rt_tmr_ais_step(&a,&io,154);rt_tmr_ais_step(&a,&io,155);rt_tmr_ais_step(&a,&io,167);
 assert(a.capture&&a.profile==RT_AIS_RAW);
 for(unsigned i=0;i<256;i++)samples[i]=(i&1)?2148:1948;
 for(unsigned ms=168;ms<=1173;ms+=5){rt_tmr_ais_block(&a,samples,256,ms);rt_tmr_ais_step(&a,&io,ms);}
 assert(a.stats_valid&&a.min==1948&&a.max==2148&&a.rms==100&&!a.frames[0]);
 rt_tmr_ais_cycle_profile(&a,&io);assert(!a.capture&&!a.stats_valid&&a.profile==RT_AIS_DISC);
 rt_tmr_ais_cycle_profile(&a,&io);assert(a.profile==RT_AIS_RAW);
 rt_tmr_ais_cycle_profile(&a,&io);assert(a.profile==RT_AIS_DISC);
 a.candidates=20;a.preambles=17;rt_tmr_ais_bandwidth(&a,&io,false);assert(!a.wide_rf&&!a.candidates&&!a.preambles&&!a.capture);
 rt_tmr_ais_bandwidth(&a,&io,true);assert(a.wide_rf&&a.profile==RT_AIS_DISC);
 rt_tmr_ais_enter(&a);
 rt_tmr_ais_step(&a,&io,10);rt_tmr_ais_step(&a,&io,11);rt_tmr_ais_step(&a,&io,23);
 assert(a.capture);a.demod.locked=a.demod.track_flag=true;
 rt_tmr_ais_step(&a,&io,24);a.last_block_ms=204;
 unsigned starts_before=starts;
 rt_tmr_ais_step(&a,&io,204);
 assert(a.capture&&starts==starts_before+1&&a.gaps==1&&!a.demod.samples);
 rt_tmr_ais_leave(&a,&io);rt_tmr_ais_enter(&a);
 /* Calibration is RX-only and exclusive with raw UART trace; change
    level without retune, preserve prior rows, and clear on profile change. */
 rt_ais_trace_arm(&a.trace,true);
 rt_tmr_ais_calibration(&a,&io,true);
 assert(a.cal.enabled&&!a.capture&&!a.trace.armed);
 rt_tmr_ais_step(&a,&io,220);rt_tmr_ais_step(&a,&io,221);rt_tmr_ais_step(&a,&io,233);
 assert(a.capture);
 rt_tmr_ais_block(&a,samples,256,234);
 assert(a.cal.row[0].samples==256&&a.demod.samples==256&&!a.demod.candidates);
 rt_tmr_ais_cal_level(&a,5);assert(a.cal.level==5&&a.cal.row[0].samples==256&&a.capture);
 rt_tmr_ais_block(&a,samples,256,240);assert(a.cal.row[5].samples==256);
 rt_tmr_ais_cal_clear(&a);assert(!a.cal.row[5].samples&&a.cal.row[0].samples==256);
 rt_tmr_ais_gap(&a);assert(a.cal.row[0].samples==256&&!a.demod.samples);
 rt_tmr_ais_mode(&a,RT_AIS_ALTERNATE);assert(a.config.mode==RT_AIS_CH1);
 TrAisSettings cfg=tr_ais_defaults();rt_ais_cal_crc_mode(&a.cal,true,&cfg.band[1]);
 assert(a.cal.crc_mode&&a.cal.crc.completed==0&&a.cal.crc_budget==RT_AIS_CRC_BUDGET);
 rt_tmr_ais_cal_level(&a,8);assert(a.cal.level==5);
 a.cal.crc.completed=10;a.cal.crc.wins[0]=4;a.cal.crc_hits[0]=1;a.cal.trial=20;
 rt_tmr_ais_gap(&a);assert(a.cal.crc.completed==10&&a.cal.crc.wins[0]==4&&!a.cal.crc_hits[0]&&!a.cal.trial);
 rt_tmr_ais_cal_clear(&a);assert(!a.cal.crc.completed&&!a.cal.crc.wins[0]);
 rt_tmr_ais_calibration(&a,&io,false);assert(!a.cal.enabled&&!a.capture&&!a.cal.crc_mode);
 rt_tmr_ais_enter(&a);assert(!a.cal.row[0].samples);
 puts("PASS: calibration exclusive scratch, level rows, epoch and normal mode isolation");
 puts("PASS: primary AIS profiles, RF retune, AC RMS, fixed A/B, settle, ADC gap and capture timeout");
 if(argc>=2){
  FILE *in=fopen(argv[1],"rb");assert(in);
  rt_tmr_ais_step(&a,&io,200);rt_tmr_ais_step(&a,&io,201);rt_tmr_ais_step(&a,&io,213);
  assert(a.capture&&a.schedule.channel==0);
  uint32_t now=214;size_t n;
  while((n=fread(samples,sizeof samples[0],256,in))!=0){
   for(unsigned j=0;j<n;j+=80u)rt_tmr_ais_noise_read(&a,a.demod.samples+j,12);
   rt_tmr_ais_block(&a,samples,(unsigned)n,now);now+=6;
  }
  fclose(in);assert(a.sql_ok==1&&a.sql_skip==0);
  assert(a.frames[0]==1&&a.store.records[0].mmsi==123456789u&&a.store.records[0].fix.valid);
  assert(a.candidates>=1&&a.preambles==1);
  assert(a.noise.stat[1].count==1&&a.noise.stat[1].mean==12&&a.noise.stat[2].count==1&&a.noise.stat[2].mean==12);
  assert(a.corr_result.valid&&a.corr_result.ok[0]==1&&a.corr_result.last.mmsi==123456789u);
  assert(a.corr_result.path>=2u&&a.corr_result.path<=4u&&a.path_ok[a.corr_result.path-1u]==1u);
  assert(a.corr_result.last.fix.sog_ckn==1230&&a.corr_result.last.fix.cog_cdeg==9000&&!a.modem_result.valid);
  assert(a.bit_stats.fcs_ok==1&&a.bit_stats.closed==a.bit_stats.format_bad+a.bit_stats.fcs_bad+a.bit_stats.fcs_ok);
  RtAisBitStats prior=a.bit_stats;rt_tmr_ais_gap(&a);
  assert(a.bit_stats.fcs_ok==prior.fcs_ok&&a.bit_stats.closed==prior.closed&&!a.demod.bit_stats.fcs_ok);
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
   rt_tmr_ais_compare_clear(&a);assert(!a.modem_result.valid&&!a.corr_result.valid&&!a.modem_reads&&!a.modem_gaps&&!a.bit_stats.fcs_ok&&!a.bit_stats.closed&&!a.noise.stat[1].count&&!a.noise.have);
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
  /* Real executor: default parameters survive epoch changes; strong valid
     packets remain decodable with noisy or missing hardware observations. */
  for(unsigned test=0;test<3;test++){
   rt_tmr_ais_leave(&a,&io);rt_tmr_ais_enter(&a);
   TrAisSettings cfg=tr_ais_defaults();cfg.wide=false;cfg.sql=0;cfg.band[0].filter=test==2;
   rt_tmr_ais_settings(&a,&cfg);assert(!a.wide_rf&&a.demod.settings.filter==cfg.band[0].filter);
   rt_tmr_ais_step(&a,&io,1000);rt_tmr_ais_step(&a,&io,1001);rt_tmr_ais_step(&a,&io,1013);
   assert(a.capture&&!a.wide_rf&&a.demod.settings.noise_limit==55);
   in=fopen(argv[1],"rb");assert(in);now=1014;
   while((n=fread(samples,sizeof samples[0],256,in))!=0){
    if(test)for(unsigned j=0;j<n;j+=80u)rt_tmr_ais_noise_read(&a,a.demod.samples+j,100);
    rt_tmr_ais_block(&a,samples,(unsigned)n,now);now+=6;
   }
   fclose(in);assert(a.frames[0]==1&&a.corr_result.last.mmsi==123456789u);
   rt_tmr_ais_gap(&a);assert(a.demod.settings.filter==cfg.band[0].filter&&a.demod.settings.noise_limit==55&&!a.demod.noise_valid);
  }
  puts("PASS: optional filter, narrow mode, strong correlation with high or missing noise, epoch configuration");
  for(unsigned test=0;test<4;test++){
   rt_tmr_ais_leave(&a,&io);rt_tmr_ais_enter(&a);rt_tmr_ais_sql(&a,test==0?0:9);
   rt_tmr_ais_step(&a,&io,2000);rt_tmr_ais_step(&a,&io,2001);rt_tmr_ais_step(&a,&io,2013);
   assert(a.capture);in=fopen(argv[1],"rb");assert(in);now=2014;
   while((n=fread(samples,sizeof samples[0],256,in))!=0){
    if(test!=3)for(unsigned j=0;j<n;j+=80u)rt_tmr_ais_noise_read(&a,a.demod.samples+j,test==2?30:100);
    rt_tmr_ais_block(&a,samples,(unsigned)n,now);now+=6;
   }
   fclose(in);
   if(test==1){assert(a.sql_skip>=1&&!a.sql_ok&&!a.frames[0]);}
   else {assert(a.sql_ok==1&&a.frames[0]==1&&!a.sql_skip);}
   if(test==3)assert(a.sql_unknown>=1);
  }
  rt_tmr_ais_sql(&a,3);assert(a.settings.sql==3&&!a.sql_ok&&!a.sql_bad&&!a.sql_skip);
  puts("PASS: AIS SQL 0/9, reject noisy frame, admit strong/missing observations, counter reset");

 }
}

