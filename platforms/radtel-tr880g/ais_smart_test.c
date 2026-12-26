#include "ais_smart_exec.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static RtAisPlan dense,sparse;
static RtAisRewardEvent ev[24];
static unsigned count;
static uint16_t reward(void*c,unsigned q,uint64_t slot){
 (void)c;for(unsigned i=0;i<count;i++)if(ev[i].offset==slot)return q?ev[i].b:ev[i].a;return 0;
}
static void oracle(void){
 uint32_t rng=12345;
 for(unsigned trial=0;trial<1000;trial++){
  unsigned horizon=1+trial%2250u,cost=trial%61u;count=0;
  for(unsigned i=0;i<horizon&&count<24;i++){
   rng=rng*1664525u+1013904223u;
   if((rng>>24)<12)ev[count++]=(RtAisRewardEvent){(uint16_t)i,(uint16_t)(rng%1000u),(uint16_t)((rng>>10)%1000u)};
  }
  assert(!rt_ais_dp(&dense,0,1,1,0,horizon,cost,reward,0));
  assert(rt_ais_dp_sparse(&sparse,0,1,1,0,horizon,cost,ev,count));
  assert(dense.value[0]==sparse.value[0]&&dense.value[1]==sparse.value[1]&&dense.decisions[0]%4==sparse.decisions[0]);
 }
}
static void set(uint8_t*p,unsigned at,unsigned n,unsigned v){for(unsigned i=n;i--;){unsigned k=at+i;if(v&1)p[k/8]|=128u>>(k%8);else p[k/8]&=~(128u>>(k%8));v>>=1;}}
static RtTimeSync ts;
static void phase(void){
 RtAisSmart s={0};rt_time_init(&ts,UINT32_MAX-10u);rt_time_update(&ts,20u);assert(ts.raw==31);
 rt_time_init(&ts,0);rt_ais_smart_bind(&s,&ts);
 rt_time_update(&ts,100000u);rt_ais_smart_tune(&s,100000u);rt_time_update(&ts,113000u);rt_ais_smart_capture(&s,0,113000u);
 rt_time_update(&ts,200000u);rt_ais_smart_tune(&s,200000u);rt_time_update(&ts,214000u);rt_ais_smart_capture(&s,1,214000u);
 assert(s.ready_mask==3&&s.worst_ready_us==14000u&&!s.rf_slow);
 /* Synthetic previously qualified common clock; packet timestamps from PA5. */
 ts.phase3=(int32_t)(((ts.raw+21)*3+80000u-6000u)%80000u);
 ts.locked=ts.phase_rate=true;ts.hits=8;ts.uncertainty_ppm=250;ts.phase_last=ts.phase_ref=ts.raw-1000u;
 ts.phase_ref_slot=rt_time_packet_slot(&ts,ts.mono);ts.epoch=1;
 uint8_t raw[23]={0};set(raw,0,6,1);set(raw,8,30,1234567);set(raw,151,3,2);
 rt_time_update(&ts,240000u);rt_ais_smart_packet(&s,1,raw,23,0,0);
 assert(s.locked&&s.map[1][0].mmsi==1234567&&s.map[1][0].repeats==2);
 uint64_t slot=rt_time_packet_slot(&ts,rt_time_at(&ts,rt_time_sample_raw(s.capture_us,0,0)));
 assert(s.map[1][0].slot==slot+2250u);
 set(raw,151,3,0);set(raw,154,14,12);rt_time_update(&ts,270000u);rt_ais_smart_packet(&s,1,raw,23,1280,0);
 assert(s.map[1][0].slot==slot+13u);
 set(raw,154,14,0);rt_time_update(&ts,300000u);rt_ais_smart_packet(&s,1,raw,23,2560,0);assert(!s.map[1][0].mmsi);
 memset(raw,0,sizeof raw);set(raw,0,6,4);set(raw,8,30,2730001);set(raw,151,3,1);
 rt_time_update(&ts,330000u);rt_ais_smart_packet(&s,1,raw,23,3840,0);
 assert(s.map[1][0].type==4&&s.map[1][0].repeats==1);
 memset(raw,0,sizeof raw);set(raw,0,6,20);set(raw,8,30,2730001);set(raw,40,12,15);set(raw,52,4,2);
 rt_time_update(&ts,360000u);rt_ais_smart_packet(&s,1,raw,11,5120,0);
 unsigned hints=0;for(unsigned i=0;i<RT_AIS_SMART_PER_CH;i++)if(s.map[1][i].type==20){hints++;assert(s.map[1][i].repeats==1);}
 assert(hints==1&&rt_ais_smart_reward(&s,1,2730001,20,360)==150);
 rt_time_update(&ts,400000u);rt_ais_smart_tune(&s,400000u);rt_time_update(&ts,430000u);rt_ais_smart_capture(&s,0,430000u);assert(s.rf_slow&&s.retry_us==60430000u);
}
static RtTmrAis a;
typedef struct {unsigned tunes;uint32_t hz,us;} Fake;
static bool tune(void*c,uint32_t hz){Fake*f=c;rt_time_update(&ts,f->us);f->tunes++;f->hz=hz;rt_ais_smart_tune(&a.smart,f->us);return true;}
static bool capture(void*c){Fake*f=c;rt_time_update(&ts,f->us);rt_ais_smart_capture(&a.smart,a.schedule.channel,f->us);return true;}
static void pause(void*c){(void)c;}
static void executor(void){
 Fake f={0};RtTmrAisIO io={.ctx=&f,.tune=tune,.capture=capture,.pause=pause};RtAisPlanExec x={0};
 rt_time_init(&ts,0);rt_ais_smart_bind(&a.smart,&ts);rt_tmr_ais_enter(&a);TrAisSettings cfg=tr_ais_defaults();rt_tmr_ais_settings(&a,&cfg);
 /* Real production entry is SMART, conventional scan before qualified. */
 assert(a.settings.rx_mode==TR_AIS_RX_SMART&&a.config.mode==RT_AIS_ALTERNATE);
 f.us=0;rt_time_update(&ts,f.us);rt_tmr_ais_smart_step(&a,&io,&x,0,f.us);
 f.us=1000;rt_time_update(&ts,f.us);rt_tmr_ais_smart_step(&a,&io,&x,1,f.us);
 f.us=13000;rt_time_update(&ts,f.us);rt_tmr_ais_smart_step(&a,&io,&x,13,f.us);
 assert(a.capture&&!a.smart.active&&f.tunes==1);
 /* Qualified phase/receiver from simulated observations; start a fixed
  * A epoch at a real slot boundary after the training time. */
 a.smart.locked=true;a.smart.lock_us=0;
 a.smart.ready_mask=3;a.smart.worst_ready_us=14000u;
 rt_time_update(&ts,60000000u);ts.phase_last=ts.raw;ts.phase3=0;ts.hits=8;ts.locked=ts.phase_rate=true;ts.uncertainty_ppm=250;
 a.config.mode=a.schedule.mode=RT_AIS_CH1;a.last_block_ms=60000u;
 f.us=60000000u;a.smart.map[1][0]=(RtAisReservation){2251,1234567,1,0};
 rt_time_update(&ts,f.us);rt_tmr_ais_smart_step(&a,&io,&x,60000,f.us);
 assert(f.tunes==2&&f.hz==162025000u&&!a.capture&&a.smart.active);
 f.us=60001000;rt_time_update(&ts,f.us);rt_tmr_ais_smart_step(&a,&io,&x,60001,f.us);
 f.us=60013000;rt_time_update(&ts,f.us);rt_tmr_ais_smart_step(&a,&io,&x,60013,f.us);
 assert(a.capture&&f.tunes==2);
 f.us=60026667;rt_time_update(&ts,f.us);rt_tmr_ais_smart_step(&a,&io,&x,60026,f.us);
 assert(a.smart.active&&a.capture&&f.tunes==2);
 /* Temporary RF failure must not permanently disable SMART. */
 a.smart.rf_slow=true;a.smart.retry_us=60027000u;
 f.us=60027000;rt_time_update(&ts,f.us);rt_tmr_ais_smart_step(&a,&io,&x,60027,f.us);
 assert(!a.smart.rf_slow&&!a.smart.active&&!a.smart.ready_mask&&a.config.mode==RT_AIS_ALTERNATE);
}
static void fresh_lease(void){
 memset(&a,0,sizeof a);rt_time_init(&ts,0);rt_ais_smart_bind(&a.smart,&ts);
 rt_tmr_ais_enter(&a);TrAisSettings cfg=tr_ais_defaults();rt_tmr_ais_settings(&a,&cfg);
 RtAisRecord*r=&a.store.records[0];r->mmsi=1234567;
 r->fix=(RtFix){.valid=true,.ms=59900};r->sog_valid=r->cog_valid=true;
 assert(rt_ais_info_reward(&a.store,1234567,60000,0)==10);
 assert(rt_ais_info_reward(&a.store,1234567,60000,4899)==10);
 assert(rt_ais_info_reward(&a.store,1234567,60000,4900)==1000);
 assert(rt_ais_info_reward(&a.store,7654321,60000,0)==1000);
 r->emergency=true;assert(rt_ais_info_reward(&a.store,1234567,60000,0)==1000);r->emergency=false;
 r->cog_valid=false;assert(rt_ais_info_reward(&a.store,1234567,60000,0)==1000);r->cog_valid=true;
 a.smart.locked=true;a.smart.lock_us=0;a.smart.ready_mask=3;a.smart.worst_ready_us=14000u;
 rt_time_update(&ts,60000000u);ts.phase_last=ts.raw;ts.phase3=0;ts.hits=8;ts.locked=ts.phase_rate=true;ts.uncertainty_ppm=250;
 a.smart.phase_epoch=ts.epoch;
 RtAisLease lease;uint32_t slot=(uint32_t)rt_ais_smart_slot(&a.smart,ts.mono,NULL);
 a.smart.map[0][0]=(RtAisReservation){slot+1u,1234567,1,0};
 a.smart.map[1][0]=(RtAisReservation){slot+1u,7654321,1,0};
 assert(rt_ais_smart_lease(&a,60000,60000000,180000,14000,26667,0,0,&lease));
 assert(lease.channel==1&&lease.predicted&&lease.slot==slot+1u&&lease.slot_in_us==26667u&&lease.normal_us==62667u&&lease.hard_us<=180000u);
 /* The later useful slot leaves time for another TMR visit. */
 a.smart.map[1][0].slot=slot+2u;
 assert(!rt_ais_smart_lease(&a,60000,60000000,180000,14000,26667,0,0,&lease));
 rt_time_update(&ts,60026667u);
 /* A 60 ms budget cannot fit slot + 36 ms tail; do not silently
    expand to 106 ms. At 65 ms rescue gets only the remaining margin. */
 assert(!rt_ais_smart_lease(&a,60026,60026667,60000,14000,26667,0,0,&lease));
 assert(rt_ais_smart_lease(&a,60026,60026667,65000,14000,26667,0,0,&lease)&&lease.channel==1&&lease.predicted);
 assert(lease.normal_us<=lease.hard_us&&lease.hard_us==65000u);
 /* Overdue exploration takes priority over a valuable reservation. */
 assert(rt_ais_smart_lease(&a,60026,60026667,65000,14000,26667,1,1,&lease)&&lease.channel==0&&!lease.predicted);
 a.smart.map[1][0].mmsi=0;a.smart.map[0][0].slot=slot+2u;
 assert(!rt_ais_smart_lease(&a,60026,60026667,60000,14000,26667,0,0,&lease));
 assert(r->fix.ms==59900);
 r->fix.ms=54900;
 assert(rt_ais_smart_lease(&a,60026,60026667,65000,14000,26667,0,1,&lease)&&lease.predicted&&lease.channel==0);
 a.settings.rx_mode=TR_AIS_RX_B;
 assert(rt_ais_smart_lease(&a,60026,60026667,65000,14000,26667,0,0,&lease)&&lease.channel==1&&!lease.predicted);

}
static void ready_vs_capture(void){
 RtAisSmart smart={0};rt_time_init(&ts,0);rt_ais_smart_bind(&smart,&ts);
 rt_time_update(&ts,200000u);rt_ais_smart_tune(&smart,200000u);
 rt_time_update(&ts,214000u);rt_ais_smart_ready(&smart,1,214000u);
 assert(!smart.capture_valid&&smart.worst_ready_us==14000u);
 rt_time_update(&ts,240000u);rt_ais_smart_capture(&smart,1,240000u);
 assert(!smart.rf_slow&&smart.worst_ready_us==14000u&&smart.capture_us==ts.raw);
}
static void aligned_leases(void){
 unsigned grants=0,denied=0;
 for(unsigned offset=0;offset<26667u;offset+=97u){
  memset(&a,0,sizeof a);rt_time_init(&ts,0);rt_ais_smart_bind(&a.smart,&ts);
  rt_tmr_ais_enter(&a);TrAisSettings cfg=tr_ais_defaults();rt_tmr_ais_settings(&a,&cfg);
  uint32_t t=60000000u+offset;rt_time_update(&ts,t);
  ts.phase_last=ts.raw;ts.phase3=0;ts.hits=8;ts.locked=ts.phase_rate=true;ts.uncertainty_ppm=250;
  for(unsigned budget=60000;budget<=180000;budget+=1000){
   RtAisLease lease;
   if(!rt_ais_smart_lease(&a,t/1000u,t,budget,15000,25000,3,0,&lease)){denied++;continue;}
   grants++;
   assert(lease.slot_in_us>=15000&&lease.slot_in_us<15000+26667+1);
   assert(lease.normal_us>=lease.slot_in_us+36000u&&lease.hard_us>=lease.normal_us);
   assert(lease.hard_us<=budget&&lease.hard_us<=172000u);
  }
  ts.locked=false;
  RtAisLease lease;assert(rt_ais_smart_lease(&a,t/1000,t,60000,15000,25000,3,0,&lease));
  assert(!lease.slot_in_us&&!lease.predicted&&lease.hard_us==60000);
 }
 printf("Qualified phase sweep: %u bounded grants, %u insufficient budgets; unlocked starts immediately\n",grants,denied);
 assert(grants&&denied);
}
static void recorded(RtAisSmart*s,unsigned q,uint8_t*p,unsigned n,uint32_t raw){
 rt_time_update(&ts,raw);rt_ais_smart_capture(s,q,raw);rt_time_update(&ts,raw+40000u);
 rt_ais_smart_packet(s,q,p,n,0,0);
}
static void independent_learning(void){
 memset(&a,0,sizeof a);rt_time_init(&ts,0);rt_ais_smart_bind(&a.smart,&ts);
 rt_tmr_ais_enter(&a);TrAisSettings cfg=tr_ais_defaults();rt_tmr_ais_settings(&a,&cfg);
 uint8_t raw[55]={0};set(raw,0,6,5);set(raw,8,30,123456789);
 for(unsigned k=1;k<=4;k++)recorded(&a.smart,0,raw,55,k*10000000u);
 assert(!rt_time_qualified(&ts));
 assert(a.smart.history[0].intervals==3&&a.smart.history[0].period_ms==10000u);
 assert(rt_ais_smart_reward(&a.smart,0,123456789,5,40100)==10);
 assert(rt_ais_smart_reward(&a.smart,0,123456789,5,45000)==1000);
 RtAisLease lease;
 assert(!rt_ais_smart_lease(&a,40040,40040000,172000,15000,26667,0,0,&lease)&&lease.cooldown);
 /* Forced exploration and the other channel remain reachable. */
 assert(rt_ais_smart_lease(&a,40040,40040000,172000,15000,26667,1,0,&lease));
 assert(!lease.soft&&!lease.cooldown&&lease.channel==0);
 assert(rt_ais_smart_lease(&a,40040,40040000,172000,15000,26667,0,1,&lease)&&lease.channel==1);
 /* Invalidating absolute slot phase does not discard relative observations. */
 ts.epoch++;rt_ais_smart_quality(&a.smart);assert(a.smart.history[0].intervals==3);
 rt_time_update(&ts,49970000u);
 assert(rt_ais_smart_lease(&a,49970,49970000,172000,15000,26667,0,1,&lease));
 assert(lease.soft&&!lease.predicted&&!lease.slot_in_us&&lease.channel==0&&lease.normal_us>=110000u);
 /* New information ends the duplicate cooldown immediately. */
 set(raw,112,6,2);recorded(&a.smart,0,raw,55,50000000u);
 assert(rt_ais_smart_reward(&a.smart,0,123456789,5,50040)==1000);
 assert(rt_ais_smart_lease(&a,50040,50040000,172000,15000,26667,0,0,&lease));
 /* A distress MMSI and unknown safety message must never be throttled. */
 set(raw,0,6,14);set(raw,8,30,972123456u);recorded(&a.smart,0,raw,12,51000000u);
 assert(rt_ais_smart_reward(&a.smart,0,972123456,14,51040)==1000);
 puts("PASS relative recurrence, duplicate cooldown, mandatory exploration, phase loss and safety override");
}
int main(void){oracle();phase();executor();fresh_lease();ready_vs_capture();aligned_leases();independent_learning();puts("PASS: SMART sparse DP matches dense oracle (1000), PA5 phase/rollover, SOTDMA and actual live tune");}
