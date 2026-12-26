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
 rt_time_update(&s,s.counter+20000000u);assert(!rt_time_qualified(&s));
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
}
int main(void){
 RtTimeSync u;uint32_t utc;rt_time_init(&u,0);rt_time_gps(&u,0,86399500u);rt_time_update(&u,1000000);assert(rt_time_utc_ms(&u,&utc)&&utc==500u);
 assert(rt_time_sample_raw(0,0,0)==21);
 assert(rt_time_sample_raw(0,48000,0)==1000341);
 run(25000);run(-25000);run(1000);run(-1000);sparse(17000);sparse(-11000);ambiguous();
}
