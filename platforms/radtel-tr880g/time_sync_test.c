#include "time_sync.h"
#include <assert.h>
#include <stdio.h>
static void run(int32_t drift){
 RtTimeSync s;rt_time_init(&s,0);
 uint32_t last=0;
 for(unsigned sec=1;sec<=120;sec++){
  uint64_t raw=(uint64_t)sec*(1000000+drift)+((sec%7)*311u);
  uint32_t now=rt_time_update(&s,(uint32_t)raw);
  assert(now-last>900000u&&now-last<1100000u);last=now;
  rt_time_gps(&s,(uint32_t)raw,(86300000u+sec*1000u)%86400000u);
 }
 assert(s.gps_rate&&s.ppm*drift<0);
 // Three days of slots crossed, 24 actual simulated hours, no reboots.
 uint64_t begin=4501u,qualified=0,first_slot=0,prev_raw=0,prev_mono=0;
 for(uint64_t k=begin;k<begin+3240000u;k+=37u){
  uint64_t true_us=k*80000u/3u+2000u;
  int32_t jitter=(int32_t)(k%19u)*11-99;
  uint64_t packet=(uint64_t)((int64_t)true_us*(1000000+drift)/1000000+jitter);
  rt_time_update(&s,(uint32_t)(packet+80000u));
  assert(s.raw>=prev_raw&&s.mono>=prev_mono);prev_raw=s.raw;prev_mono=s.mono;
  bool accepted=rt_time_phase(&s,packet);
  if(accepted&&rt_time_qualified(&s)){
   uint64_t slot=rt_time_packet_slot(&s,rt_time_at(&s,packet));
   if(!qualified)first_slot=slot-k;
   assert(slot-k==first_slot);qualified++;
   assert(rt_time_error(&s)<=1500u);
  }
 }
 assert(qualified>80000u);
 rt_time_update(&s,s.counter+91000000u);assert(!rt_time_qualified(&s));
 uint64_t mono=s.mono;int32_t ppm=s.ppm;
 rt_time_rebase(&s,1234,true);assert(s.mono==mono&&s.ppm==ppm&&!s.locked);
 rt_time_update(&s,2234);assert(s.mono>mono);
 rt_time_rebase(&s,0,false);assert(s.ppm==0&&!s.gps_rate&&!s.locked);
 printf("PASS drift %+d ppm: %llu qualified observations in simulated 24h, rollover, holdover, rebase\n",drift,(unsigned long long)qualified);
}
/* Sparse no-GPS observations (seconds apart), with unknown oscillator
 * rate and nonuniform skipped slots; include the uint32 raw rollover. */
static void sparse(int32_t drift){
 RtTimeSync s;rt_time_init(&s,UINT32_MAX-4000000u);uint32_t t0=s.counter;
 uint64_t k=10;unsigned good=0;
 for(unsigned i=0;i<60;i++){
  k+=53u+(i*79u)%163u;uint64_t t=k*80000u/3u+2000u;
  uint64_t raw=t*(1000000+drift)/1000000u+(i%7u)*37u;
  rt_time_update(&s,t0+(uint32_t)(raw+18000));rt_time_phase(&s,raw);
  if(rt_time_qualified(&s))good++;
 }
 assert(good>20u&&s.phase_rate&&s.ppm*drift<0);
 printf("PASS sparse no-GPS drift %+d ppm: %u qualified packets\n",drift,good);
}
static void ambiguous(void){
 RtTimeSync s;rt_time_init(&s,0);
 /* Equal 4-second gaps alone cannot distinguish all possible integer
    slot counts over the initial +/-3% clock uncertainty. */
 for(unsigned i=1;i<20;i++){uint32_t t=i*4000000u+2000;rt_time_update(&s,t+10000);rt_time_phase(&s,t);assert(!rt_time_qualified(&s));}
 assert(s.acq_reason==RT_ACQ_AMBIG);
}
static void acquisition_reason(void){
 RtTimeSync s;rt_time_init(&s,0);
 for(unsigned i=1;i<=6;i++){uint32_t t=i*1200000u;rt_time_update(&s,t+10000u);assert(!rt_time_phase(&s,t));}
 assert(s.acquire_count==6&&s.acq_reason==RT_ACQ_SPAN);
 rt_time_rebase(&s,s.counter,true);assert(s.acq_reason==RT_ACQ_WAIT);
 puts("PASS acquisition diagnostics: six stamps without adequate baseline remain ACQ SPAN");
}
static uint64_t stamp(uint64_t slot,int32_t jitter){
 return (uint64_t)((int64_t)(slot*80000u/3u+2000u)*1003647/1000000+jitter);
}
static void adaptive(void){
 RtTimeSync s;rt_time_init(&s,0);uint64_t k=10,raw=0;unsigned quality=0;
 for(unsigned i=0;i<120;i++){
  k+=53u+(i*79u)%163u;raw=stamp(k,(int32_t)(i%7u)*17-51);
  rt_time_update(&s,(uint32_t)(raw+18000));rt_time_phase(&s,raw);
  if(rt_time_qualified(&s))quality++;
 }
 assert(quality>80&&s.rate_count==3&&s.uncertainty_ppm>=10&&s.uncertainty_ppm<100);
 assert(s.residual_valid&&s.residual_us<250&&s.residual_us> -250);
 /* Sparse gap previously fell into HOLD after <=4s at 250 ppm. */
 uint16_t unc=s.uncertainty_ppm;uint32_t before=rt_time_error(&s);
 rt_time_update(&s,(uint32_t)(raw+10000000u));
 assert(rt_time_qualified(&s)&&rt_time_error(&s)>before);
 printf("PASS adaptive sparse rate %+d ppm, uncertainty %u ppm, 10s hold %u us\n",s.ppm,(unsigned)unc,rt_time_error(&s));
 /* A contradictory timestamp may not leave old confidence qualified. */
 k+=450u;uint64_t bad=stamp(k,3000);
 rt_time_update(&s,(uint32_t)(bad+18000));assert(!rt_time_phase(&s,bad));
 assert(!rt_time_qualified(&s)&&s.misses==1&&s.phase_uncertainty_ppm>=250&&s.uncertainty_ppm==unc&&s.rate_count==3&&s.residual_valid);
 assert(s.residual_us>1500);
 /* A new coherent observation still recovers without inventing phase. */
 k+=111u;raw=stamp(k,0);rt_time_update(&s,(uint32_t)(raw+18000));
 assert(rt_time_phase(&s,raw)&&s.misses==0&&s.rate_count==3);
 /* A coarse GPS observation in HOLD cannot wipe AIS slope/epoch. */
 rt_time_update(&s,(uint32_t)(raw+80000000u));assert(!rt_time_qualified(&s));
 s.gps_anchor=true;s.gps_raw=(uint32_t)s.raw-60000000u;s.gps_utc=0;
 uint32_t epoch=s.epoch;int32_t ppm=s.ppm;rt_time_gps(&s,(uint32_t)s.raw,60100u);
 assert(s.epoch==epoch&&s.ppm==ppm&&s.phase_rate);
 rt_time_update(&s,s.counter+900000000u);assert(!rt_time_qualified(&s));
 uint8_t n=s.rate_count;ppm=s.ppm;assert(!rt_time_phase(&s,s.raw-18000u));
 assert(s.rate_count==n&&s.ppm==ppm&&!s.phase_rate&&!rt_time_qualified(&s));
}
static void gps_continuous(void){
 RtTimeSync s;rt_time_init(&s,0);
 for(unsigned i=0;i<8;i++){
  uint32_t raw=i*60218820u+(i%3)*1000u;
  rt_time_update(&s,raw);rt_time_gps(&s,raw,(86300000u+i*60000u)%86400000u);
 }
 assert(s.gps_trained&&s.gps_rate&&s.gps_ppm< -3500&&s.gps_ppm> -3800&&s.gps_uncertainty_ppm<150);
 assert(!rt_time_qualified(&s));
 uint32_t old_fit=(uint32_t)s.gps_fit_at;
 for(unsigned i=8;i<12;i++){
  uint32_t raw=i*60218820u+(i%3)*1000u;
  rt_time_update(&s,raw);rt_time_gps(&s,raw,(86300000u+i*60000u)%86400000u);
 }
 assert((uint32_t)s.gps_fit_at>old_fit&&!rt_time_qualified(&s));
 printf("PASS continuous GPS rate %+d ppm, uncertainty %u ppm; no synthetic AIS lock\n",s.gps_ppm,s.gps_uncertainty_ppm);
}
/* Realistic 14–40 s message gaps after training, with an in-envelope
 * phase innovation above 1.5 ms. The grid epoch must survive HOLD. */
static void coherent_hold(void){
 RtTimeSync s;rt_time_init(&s,0);uint64_t k=10,raw=0;
 for(unsigned i=0;i<380;i++){
  k+=53u+(i*79u)%163u;raw=stamp(k,(int32_t)(i%7u)*17-51);
  rt_time_update(&s,(uint32_t)(raw+18000));rt_time_phase(&s,raw);
 }
 assert(s.rate_count==3&&s.uncertainty_ppm<30&&rt_time_qualified(&s));
 printf("PASS trained long interval rate %+d ppm, uncertainty %u ppm\n",s.ppm,s.uncertainty_ppm);
 uint32_t epoch=s.epoch;uint64_t slot=rt_time_packet_slot(&s,rt_time_at(&s,raw));
 /* Simulate a conservative envelope like the photographed device; a
    calibrated phase can be off >1.5ms yet still identify the same slot. */
 s.phase_uncertainty_ppm=120; s.uncertainty_ppm=120;
 k+=1200u;raw=stamp(k,0)+2200u; /* +69 ppm accumulated clock change over 32 s */rt_time_update(&s,(uint32_t)(raw+18000));
 assert(!rt_time_qualified(&s));
 uint32_t pad_hold=rt_time_scan_error(&s);
 assert(rt_time_phase(&s,raw)&&s.epoch==epoch);
 assert(rt_time_scan_error(&s)<pad_hold);
 assert(rt_time_packet_slot(&s,rt_time_at(&s,raw))==slot+1200u);
 assert(rt_time_qualified(&s)&&s.phase_error_us==500);
 printf("PASS long-window frequency, coherent HOLD recovery, same epoch, phase error %u us\n",s.phase_error_us);
 /* More than 90 s is not by itself loss of the integer slot index.
    Restore the trained uncertainty to model the learned oscillator. */
 s.uncertainty_ppm=s.phase_uncertainty_ppm=19;
 k+=5625u;raw=stamp(k,0);rt_time_update(&s,(uint32_t)(raw+18000));
 assert(!rt_time_qualified(&s));
 assert(rt_time_phase(&s,raw)&&s.epoch==epoch&&rt_time_qualified(&s));
 printf("PASS 150s coherent HOLD without epoch reset\n");
 /* Ambiguous gap still resets the grid and cannot claim coverage. */
 rt_time_update(&s,s.counter+900000000u);assert(!rt_time_qualified(&s));
 assert(!rt_time_phase(&s,s.raw-18000u)&&s.epoch!=epoch);
}
static void gps_blackout(void){
 RtTimeSync s;rt_time_init(&s,0);
 const uint64_t step=60218820u;
 for(unsigned i=0;i<8;i++){
  uint64_t raw=i*step;rt_time_update(&s,(uint32_t)raw);
  rt_time_gps(&s,(uint32_t)raw,i*60000u);
 }
 assert(s.gps_trained&&s.gps_uncertainty_ppm<=40);
 int32_t ppm=s.ppm;uint16_t unc=s.uncertainty_ppm;
 uint64_t fit=s.gps_fit_at,mono=s.mono;
 uint32_t pad_trained=rt_time_scan_error(&s);assert(pad_trained<10000u);
 /* Outage exceeding old 15 minute expiry; missing GPS does not untrain. */
 uint64_t t=38*step;rt_time_update(&s,(uint32_t)t);
 uint32_t utc;assert(!rt_time_utc_ms(&s,&utc));
 assert(s.ppm==ppm&&s.uncertainty_ppm==unc&&s.mono>mono);
 assert(rt_time_scan_error(&s)>20000u);
 rt_time_gps(&s,(uint32_t)t,38*60000u);
 assert(s.gps_trained&&s.gps_fit_at==fit&&s.ppm==ppm&&s.uncertainty_ppm==unc);
 t+=step;rt_time_update(&s,(uint32_t)t);
 rt_time_gps(&s,(uint32_t)t,999u); /* UTC jump, discard window only */
 assert(s.gps_trained&&s.ppm==ppm&&s.uncertainty_ppm==unc);
 for(unsigned i=40;i<=46;i++){
  t=i*step;rt_time_update(&s,(uint32_t)t);rt_time_gps(&s,(uint32_t)t,i*60000u);
 }
 assert(s.gps_trained&&s.gps_fit_at>fit&&s.uncertainty_ppm<=40&&s.ppm==ppm);
 assert(rt_time_scan_error(&s)<10000u);
 /* Stale 32 bit UTC must not look fresh after the raw counter wraps. */
 uint64_t later=s.raw+UINT32_MAX;rt_time_update(&s,(uint32_t)later);
 assert(!rt_time_utc_ms(&s,&utc));
 printf("PASS GPS blackout, bad UTC, retraining and raw wrap: %+d ppm / %u ppm\n",ppm,unc);
}
static void calibrated_sparse_acq(void){
 RtTimeSync s;rt_time_init(&s,0);
 for(unsigned i=0;i<8;i++){
  uint64_t t=i*60218820ull;rt_time_update(&s,(uint32_t)t);rt_time_gps(&s,(uint32_t)t,i*60000u);
 }
 assert(s.gps_trained&&s.uncertainty_ppm<=40&&!rt_time_qualified(&s));
 uint64_t k=17000,raw=0;
 for(unsigned i=0;i<3;i++){
  k+=i==1?2437u:2731u;
  raw=stamp(k,0);rt_time_update(&s,(uint32_t)(raw+18000));
  bool accepted=rt_time_phase(&s,raw);
  assert(accepted==(i==2)); 
 }
 assert(s.phase_rate&&rt_time_qualified(&s)&&s.hits==3);
 printf("PASS calibrated sparse acquisition: 3 independent packets over >90s\n");
}
static void stale_calibration(void){
 RtTimeSync s;rt_time_init(&s,0);
 /* A real oscillator change is not a GPS dropout. A stale but precise
    prior must not prevent independent recovery with six good packets. */
 s.gps_trained=s.gps_rate=true;s.gps_ppm=s.ppm=-2800;
 s.q24=(int32_t)((int64_t)s.ppm*16777216/1000000);
 s.gps_uncertainty_ppm=s.uncertainty_ppm=35;
 uint64_t k=10;unsigned good=0;
 for(unsigned i=0;i<20;i++){
  k+=53u+(i*79u)%163u;uint64_t raw=stamp(k,0);
  rt_time_update(&s,(uint32_t)(raw+18000));
  if(rt_time_phase(&s,raw))good++;
 }
 assert(good&&s.phase_rate&&s.rate_count&&s.ppm< -3500);
 assert(s.uncertainty_ppm>=800); /* conflict cannot claim old precision */
 printf("PASS stale calibrated prior: independently recover, widen conflicting rate envelope\n");
}
static void scan_time_envelope(void){
 RtTimeSync s;rt_time_init(&s,0);
 assert(rt_time_scan_error(&s)>20000u);
 s.uncertainty_ppm=61;s.locked=s.phase_rate=true;s.hits=8;
 s.phase_uncertainty_ppm=61;s.phase_error_us=500;
 assert(rt_time_scan_error(&s)==4160u);
 rt_time_update(&s,300000000u);
 assert(rt_time_scan_error(&s)==22460u);
 uint64_t mono=s.mono;
 s.phase_last=s.raw; /* accepted coherent AIS observation */
 assert(rt_time_scan_error(&s)==4160u&&s.mono==mono);
 s.locked=s.phase_rate=false;
 assert(rt_time_scan_error(&s)>20000u);
 s.gps_trained=s.gps_rate=true;s.gps_fit_at=s.raw;s.gps_uncertainty_ppm=61;
 assert(rt_time_scan_error(&s)==6660u);
 rt_time_update(&s,600000000u);
 assert(rt_time_scan_error(&s)==24960u);
 s.gps_fit_at=s.raw; /* new validated long-baseline GPS rate fit */
 assert(rt_time_scan_error(&s)==6660u);
 s.uncertainty_ppm=1000; /* disagreement between rate sources */
 assert(rt_time_scan_error(&s)>=63000u);
 puts("PASS fresh AIS/GPS references, HOLD growth, recovery, conflict and cold PAD");
}
int main(void){
 RtTimeSync u;uint32_t utc;rt_time_init(&u,0);rt_time_gps(&u,0,86399500u);rt_time_update(&u,1000000);assert(rt_time_utc_ms(&u,&utc)&&utc==500u);
 assert(rt_time_sample_raw(0,0,0)==21);
 assert(rt_time_sample_raw(0,48000,0)==1000341);
 scan_time_envelope();run(25000);run(-25000);run(1000);run(-1000);sparse(17000);sparse(-11000);ambiguous();acquisition_reason();adaptive();gps_continuous();coherent_hold();gps_blackout();calibrated_sparse_acq();stale_calibration();
}


