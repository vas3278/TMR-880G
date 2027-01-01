#include "rx_unified.h"
#include <assert.h>
#include <stdio.h>
static void nominal(void){
 RtRxUnified r;uint32_t last[3]={0};uint32_t now=0;
 rt_rx_unified_init(&r,0);
 rt_rx_unified_observe(&r,0,7,0,last,false);
 assert(!rt_rx_unified_budget(&r,0,125000));
 for(unsigned round=0;round<1000;round++){
  for(unsigned i=0;i<3;i++){
   now+=30000;last[i]=now;
   rt_rx_unified_observe(&r,now,7,(uint8_t)(round?7u:(2u<<i)-1u),last,false);
  }
  uint32_t budget=rt_rx_unified_budget(&r,now,125000);
  assert(budget>=RT_RX_MIN_AIS_US&&budget<=180000);
  unsigned q=rt_rx_unified_oldest(&r,now);
  assert(rt_rx_unified_start(&r,now,budget,q));
  assert(!rt_rx_unified_stop_due(&r,now+budget-1,false));
  assert(rt_rx_unified_stop_due(&r,now+budget,true));
  assert(rt_rx_unified_stop_due(&r,now+budget,false));
  rt_rx_unified_captured(&r,now+17000u);rt_rx_unified_visit(&r,now+budget);now+=budget;rt_rx_unified_end(&r,false);
 }
 assert(r.grants==1000&&!r.deadline_misses&&r.max_age_us<=300000);
 printf("1000 RF grants, max simulated valid-observation gap %u us\n",r.max_age_us);
}
static void edge(void){
 RtRxUnified r;uint32_t t=UINT32_MAX-40000,last[3]={0};
 rt_rx_unified_init(&r,t);rt_rx_unified_observe(&r,t,1,0,last,false);
 t+=30000;last[0]=t;rt_rx_unified_observe(&r,t,1,1,last,false);
 uint32_t d=rt_rx_unified_budget(&r,t,60000);
 assert(d==180000&&rt_rx_unified_start(&r,t,d,0));
 assert(!rt_rx_unified_stop_due(&r,t+100,false));
 assert(rt_rx_unified_stop_due(&r,t+100,true));
 rt_rx_unified_end(&r,true);assert(r.preemptions==1);
 t+=100;rt_rx_unified_observe(&r,t,1,1,last,true);
 assert(!rt_rx_unified_budget(&r,t,60000));
 t+=100;rt_rx_unified_observe(&r,t,1,1,last,false);
 assert(!r.seen&&!rt_rx_unified_budget(&r,t,60000));
 t+=300001;rt_rx_unified_observe(&r,t,1,0,last,false);
 assert(r.deadline_misses==1);
 rt_rx_unified_observe(&r,t+100,1,0,last,false);assert(r.deadline_misses==1);
 last[0]=t+100;rt_rx_unified_observe(&r,t+100,1,1,last,false);
 assert(rt_rx_unified_budget(&r,t+100,60000)>0); /* no five-second blackout */
 /* Fresh, valid visits throughout the temporary TMR-only fallback. */
 for(unsigned i=1;i<=50;i++){
  last[0]=t+100+i*100000u;
  rt_rx_unified_observe(&r,last[0],1,1,last,false);
 }
 t+=5000000u;
 assert(rt_rx_unified_budget(&r,t+100,60000)==180000);
 assert(rt_rx_unified_explore(&r,t+100)&2);
 assert(rt_rx_unified_oldest(&r,t+100)==0); /* aborted tune not exploration */
 /* Changed set requires fresh evidence and too-long voice reserve fails closed. */
 rt_rx_unified_observe(&r,t+101,3,1,last,false);assert(!r.seen);
 assert(!rt_rx_unified_budget(&r,t+101,300000));
}
static void modes(void){
 RtRxUnified r;uint32_t last[3]={100,0,0};rt_rx_unified_init(&r,0);
 assert(r.mode==RT_RX_MODE_SHARED);
 rt_rx_unified_observe(&r,0,1,0,last,false);
 rt_rx_unified_observe(&r,100,1,1,last,false);
 assert(rt_rx_unified_start(&r,100,100000,0));
 assert(!rt_rx_unified_set_mode(&r,RT_RX_MODE_AIS,101));
 rt_rx_unified_end(&r,true);
 assert(rt_rx_unified_set_mode(&r,RT_RX_MODE_AIS,101));
 assert(!rt_rx_unified_budget(&r,102,50000));
 assert(!rt_rx_unified_start(&r,103,100000,1));
 assert(rt_rx_unified_set_mode(&r,RT_RX_MODE_TMR,104));
 rt_rx_unified_observe(&r,1000104,1,0,last,false);
 assert(!r.deadline_misses&&!rt_rx_unified_budget(&r,1000104,50000));
 assert(rt_rx_unified_set_mode(&r,RT_RX_MODE_SHARED,1000105));
 rt_rx_unified_observe(&r,1000106,1,1,last,false);
 assert(!rt_rx_unified_budget(&r,1000106,50000));
 last[0]=1000200;rt_rx_unified_observe(&r,1000200,1,1,last,false);
 assert(rt_rx_unified_budget(&r,1000200,50000)>0);
}
static void short_lease(void){
 RtRxUnified r;uint32_t last[3]={100000,120000,130000};rt_rx_unified_init(&r,90000);
 rt_rx_unified_observe(&r,90000,7,0,last,false);
 rt_rx_unified_observe(&r,130000,7,7,last,false);
 uint32_t budget=rt_rx_unified_budget(&r,130000,200000u);
 assert(budget==70000u&&rt_rx_unified_start(&r,130000,budget,1));
 assert(!rt_rx_unified_stop_due(&r,199999,false)&&rt_rx_unified_stop_due(&r,200000,false));
 rt_rx_unified_end(&r,false);
}
static void soft_target(void){
 RtRxUnified r;uint32_t last[3]={10000,0,0};rt_rx_unified_init(&r,0);
 rt_rx_unified_observe(&r,10000,1,1,last,false);
 rt_rx_unified_observe(&r,320000,1,1,last,true);
 assert(r.deadline_misses==1&&r.max_age_us==310000);
 rt_rx_unified_observe(&r,330000,1,0,last,false);
 last[0]=340000;rt_rx_unified_observe(&r,340000,1,1,last,false);
 assert(rt_rx_unified_budget(&r,340000,400000)==RT_RX_MIN_AIS_US);
 assert(rt_rx_unified_start(&r,340000,110000,0));
 rt_rx_unified_captured(&r,370000);assert(r.ready_us==30000);
 /* A subsequent warm acquisition is sampled separately. */
 RtRxUnified warm=r;warm.started=370000;rt_rx_unified_captured(&warm,385000);assert(warm.ready_us<30000&&warm.ready_us>15000);
 rt_rx_unified_finish(&r,340000,60000);
 assert(!rt_rx_unified_done(&r,380000,false,false));
 assert(rt_rx_unified_done(&r,380000,false,true));
 assert(!rt_rx_unified_done(&r,400000,true,false));
 assert(rt_rx_unified_done(&r,400000,false,false));
 assert(rt_rx_unified_stop_due(&r,450000,true));
 rt_rx_unified_end(&r,false);
 assert(!rt_rx_unified_budget(&r,450000,55000)); /* new voice sample required */
 rt_rx_unified_observe(&r,460000,1,0,last,false);
 assert(!r.seen&&!rt_rx_unified_budget(&r,460000,55000));
}
static void slot_gate(void){
 uint32_t t=UINT32_MAX-9000u;
 assert(rt_rx_unified_capture_gate(t+14999,t+15000,t,26000,1000)==RT_RX_WAIT_RF);
 assert(rt_rx_unified_capture_gate(t+15000,t+15000,t,26000,1000)==RT_RX_WAIT_SLOT);
 assert(rt_rx_unified_capture_gate(t+24499,t+15000,t,26000,1000)==RT_RX_WAIT_SLOT);
 assert(rt_rx_unified_capture_gate(t+24500,t+15000,t,26000,1000)==RT_RX_CAPTURE);
 assert(rt_rx_unified_capture_gate(t+25001,t+15000,t,26000,1000)==RT_RX_MISSED_SLOT);
 assert(rt_rx_unified_capture_gate(t+15000,t+15000,t,0,0)==RT_RX_CAPTURE);
 assert(rt_rx_unified_capture_gate(t+15000,t+15000,t,14500,1000)==RT_RX_MISSED_SLOT);
 puts("PASS: common settle and whole slot launch gate, phase loss and timer wrap");
}
static void long_run(void){
 RtRxUnified r;uint32_t last[3]={0};uint64_t t=25000u,lastgrant=0;unsigned grants=0;
 rt_rx_unified_init(&r,0);
 /* More than two complete 32-bit microsecond wraps, no mode changes. */
 for(unsigned i=0;t<9000000000ull;i++,t+=25000u){
  unsigned k=i%3u;last[k]=(uint32_t)t;
  rt_rx_unified_observe(&r,(uint32_t)t,7,i<2?(uint8_t)((2u<<i)-1u):7,last,false);
  uint32_t b=rt_rx_unified_budget(&r,(uint32_t)t,95000u);
  if(b&&rt_rx_unified_start(&r,(uint32_t)t,60000u,grants++%2u)){
   if(lastgrant){assert(t-lastgrant<300000u);}
   lastgrant=t;t+=68000u;rt_rx_unified_end(&r,false);
  }
 }
 assert(t-lastgrant<300000u&&r.deadline_misses==0);printf("PASS uninterrupted 150 min, %u AIS grants, max voice age %u us\n",grants,r.max_age_us);
}
static void prediction_stats(void){
 RtRxUnified r;rt_rx_unified_init(&r,0);
 rt_rx_prediction(&r,true,true);rt_rx_prediction(&r,false,true);rt_rx_prediction(&r,false,false);
 assert(r.pred_ok==1&&r.pred_empty==1&&r.pred_abort==1);
 assert(rt_rx_unified_set_mode(&r,RT_RX_MODE_AIS,0)&&r.pred_ok==1);
 r.pred_abort=UINT32_MAX;rt_rx_prediction(&r,false,false);assert(r.pred_abort==UINT32_MAX);
 puts("PASS measured, empty, aborted SMART slots; counters survive mode changes");
}
static void rolling_stats(void){
 RtRxUnified r;uint32_t t=UINT32_MAX-2000000u,last[3]={t,t,t},avg,max;
 rt_rx_unified_init(&r,t);rt_rx_unified_observe(&r,t,7,7,last,false);
 assert(!rt_rx_unified_stats(&r,&avg,&max));
 for(unsigned i=0;i<3;i++){t+=100000;last[i]=t;rt_rx_unified_observe(&r,t,7,7,last,false);}
 assert(rt_rx_unified_stats(&r,&avg,&max)&&avg==200&&max==300&&!r.deadline_misses);
 t+=1000;rt_rx_unified_observe(&r,t,1,1,last,false);
 assert(!rt_rx_unified_stats(&r,&avg,&max));
 for(unsigned i=0;i<2;i++){t+=25000;last[0]=t;rt_rx_unified_observe(&r,t,1,1,last,false);}
 assert(rt_rx_unified_stats(&r,&avg,&max)&&avg==25&&max==25);
 t+=310000;last[0]=t;rt_rx_unified_observe(&r,t,1,1,last,false);
 assert(rt_rx_unified_stats(&r,&avg,&max)&&avg==168&&max==310&&r.deadline_misses==1);
 for(unsigned i=0;i<2400;i++){t+=25000;last[0]=t;rt_rx_unified_observe(&r,t,1,1,last,false);}
 assert(rt_rx_unified_stats(&r,&avg,&max)&&avg==25&&max==25&&r.deadline_misses==1);
 rt_rx_unified_observe(&r,t,1,1,last,true);
 t+=60000000;rt_rx_unified_observe(&r,t,1,1,last,true);
 assert(!rt_rx_unified_stats(&r,&avg,&max)&&r.deadline_misses==1);
 ++t;rt_rx_unified_observe(&r,t,1,1,last,false);
 t+=25000;last[0]=t;rt_rx_unified_observe(&r,t,1,1,last,false);
 assert(!rt_rx_unified_stats(&r,&avg,&max));
 t+=25000;last[0]=t;rt_rx_unified_observe(&r,t,1,1,last,false);
 assert(rt_rx_unified_stats(&r,&avg,&max)&&avg==25&&max==25);
 assert(rt_rx_unified_set_mode(&r,RT_RX_MODE_AIS,t));
 assert(!rt_rx_unified_stats(&r,&avg,&max)&&r.deadline_misses==1);
 puts("PASS rolling VRS gaps, expiry, wrap, VRS/mode reset, exclusive exclusion");
}
static void full_scan(void){
 RtRxUnified r;uint32_t t=UINT32_MAX-400000u,last[3]={t,t,t},avg,max;
 rt_rx_unified_init(&r,t);rt_rx_unified_observe(&r,t,7,7,last,false);
 rt_rx_unified_scan_phase(&r,t,1000,1,true);
 for(unsigned i=0;i<3;i++){t+=1000;last[i]=t;rt_rx_unified_observe(&r,t,7,7,last,false);}
 /* Same slot next minute must not count twice; slot 2249 wraps to zero. */
 r.ais=true;rt_rx_unified_scan_slots(&r,t,0,2249,2);rt_rx_unified_scan_slots(&r,t,0,4499,2);r.ais=false;
 assert(r.scan_new_grants==1u);
 assert(r.scan_slots[0]==2&&!rt_rx_unified_scan_stats(&r,&avg,&max));
 rt_rx_unified_scan_slots(&r,t,0,1,2248);rt_rx_unified_scan_slots(&r,t,1,0,2249);
 assert(r.scan_slots[0]==2250&&r.scan_slots[1]==2249&&!r.scan_rounds);
 t+=60000000;rt_rx_unified_observe(&r,t,7,7,last,true);
 rt_rx_unified_scan_phase(&r,t,61000,1,false);
 rt_rx_unified_scan_slots(&r,t,1,2249,1);assert(r.scan_slots[1]==2249);
 ++t;rt_rx_unified_observe(&r,t,7,7,last,false);
 rt_rx_unified_scan_phase(&r,t,62000,1,true);
 rt_rx_unified_scan_slots(&r,t,1,2249,1);
 assert(r.scan_rounds==1&&r.scan_last_ms==61000&&r.scan_slots[0]==0&&r.scan_slots[1]==0);
 assert(rt_rx_unified_scan_stats(&r,&avg,&max)==1&&avg==61000&&max==61000);
 rt_rx_unified_scan_slots(&r,t,0,0,42);
 rt_rx_unified_scan_phase(&r,t,62001,2,true);
 assert(!r.scan_slots[0]&&r.scan_rounds==1);
 rt_rx_unified_observe(&r,t,1,1,last,false);assert(!r.scan_rounds&&!r.scan_active);
 rt_rx_unified_scan_phase(&r,t,62002,2,true);
 assert(rt_rx_unified_set_mode(&r,RT_RX_MODE_AIS,t)&&!r.scan_active);
 puts("PASS exact 4500 unique slots, minute wrap, phase loss/rebase, exclusive pause and config reset");
}
static void shared_coverage_voice(void){
 RtRxUnified r;uint32_t last[3]={0,0,0};rt_rx_unified_init(&r,0);
 rt_rx_unified_observe(&r,0,7,0,last,false);
 rt_rx_unified_scan_phase(&r,0,0,1,true);
 rt_rx_unified_scan_slots(&r,1,0,0,2250);rt_rx_unified_scan_slots(&r,1,1,0,2250);
 assert(r.scan_rounds==0&&rt_rx_scan_permille(&r,2)==999);
 last[0]=last[1]=1000u;rt_rx_unified_observe(&r,1000,7,3,last,false);
 assert(r.scan_rounds==0&&rt_rx_scan_permille(&r,2)==999);
 last[2]=2000u;rt_rx_unified_scan_phase(&r,2000,2,1,true);
 rt_rx_unified_observe(&r,2000,7,7,last,false);
 assert(r.scan_rounds==1&&r.scan_last_ms==2);
 puts("PASS shared TOTAL cannot complete before all enabled VRS");
}
static void ais_only_scan(void){
 RtRxUnified r;rt_rx_unified_init(&r,0);rt_rx_unified_set_mode(&r,RT_RX_MODE_AIS,0);
 r.exclusive=true;rt_rx_unified_scan_phase(&r,0,0,1,true);
 rt_rx_unified_scan_slots(&r,1,0,0,2250);
 rt_rx_unified_scan_slots(&r,1,1,2249,2250-1);
 assert(rt_rx_scan_known(&r,1,4499)&&!rt_rx_scan_known(&r,1,2248));
 assert(rt_rx_scan_permille(&r,0)==1000&&rt_rx_scan_permille(&r,1)==999&&rt_rx_scan_permille(&r,2)==999);
 rt_rx_unified_scan_phase(&r,2,1000,1,false);
 rt_rx_unified_scan_slots(&r,2,1,2248,1);assert(!r.scan_rounds);
 rt_rx_unified_scan_phase(&r,3,2000,1,true);
 rt_rx_unified_scan_slots(&r,3,1,2248,1);
 assert(r.scan_rounds==1&&r.scan_last_ms==2000&&!rt_rx_scan_permille(&r,2));
 puts("PASS AIS-only full scan, exact percentage, no credit during phase loss");
}
static void measured_switch(void){
 RtRxUnified r;rt_rx_unified_init(&r,0);
 assert(rt_rx_unified_voice_cost(&r,10,5)==15000u);
 assert(rt_rx_unified_lead(&r,10)==10000u);
 assert(rt_rx_unified_restore_cost(&r)==RT_RX_RESTORE_US);
 rt_rx_unified_switch_sample(&r,RT_RX_SW_COLD,18400u);
 assert(!r.warm_us&&rt_rx_unified_lead(&r,10)==10000u);
 rt_rx_unified_switch_sample(&r,RT_RX_SW_WARM,3500u);
 assert(rt_rx_unified_voice_cost(&r,10,5)==18500u&&rt_rx_unified_lead(&r,10)==13500u);
 rt_rx_unified_switch_sample(&r,RT_RX_SW_WARM,2500u);
 assert(r.warm_us<3500u&&r.warm_us>2500u&&r.switch_stats[RT_RX_SW_WARM].count==2&&r.switch_stats[RT_RX_SW_WARM].total==6000u&&r.switch_stats[RT_RX_SW_WARM].max==3500u);
 rt_rx_unified_switch_sample(&r,RT_RX_SW_AIS_BACK,4000u);assert(rt_rx_unified_restore_cost(&r)==4000u);
 rt_rx_unified_switch_sample(&r,RT_RX_SW_AIS_BACK,10000u);assert(rt_rx_unified_restore_cost(&r)==10000u);
 r.ais=true;r.started=10000u;rt_rx_unified_captured(&r,35000u);
 assert(rt_rx_unified_lead(&r,10)==25000u&&r.switch_stats[RT_RX_SW_AIS_READY].max==25000u);
 r.voice_visit_us=35000u;assert(rt_rx_unified_voice_cost(&r,10,5)==35000u);
 puts("PASS measured warm/cold/ready/return costs, no fixed RF padding");
}
static void grid_rebase(void){
 RtRxUnified r;rt_rx_unified_init(&r,0);assert(rt_rx_unified_set_mode(&r,RT_RX_MODE_AIS,0));
 rt_rx_unified_scan_grid(&r,0,0,1,true,0,79000,0,10,500);
 rt_rx_unified_scan_slots(&r,0,0,2249,3);rt_rx_unified_scan_slots(&r,0,1,10,10);
 rt_rx_unified_scan_grid(&r,1000,1,2,false,1000,0,0,10,0);
 assert(r.scan_slots[0]==3&&r.scan_slots[1]==10&&!r.scan_qualified);
 rt_rx_unified_scan_grid(&r,2000,2,2,true,2000,0,0,10,500);
 assert(r.scan_slots[0]==3&&r.scan_slots[1]==10&&r.scan_qualified);
 assert(rt_rx_scan_known(&r,0,0)&&rt_rx_scan_known(&r,0,1)&&rt_rx_scan_known(&r,0,2));
 assert(!rt_rx_scan_known(&r,0,2249)&&rt_rx_scan_known(&r,1,11));
 rt_rx_unified_scan_slots(&r,2000,0,3,1);assert(r.scan_slots[0]==4);
 rt_rx_unified_scan_grid(&r,300002000,300002,3,false,300002000,0,0,100,0);
 rt_rx_unified_scan_grid(&r,300003000,300003,3,true,300003000,0,0,100,500);
 assert(r.scan_slots[0]==2&&r.scan_slots[1]==8);
 assert(rt_rx_scan_known(&r,0,1)&&rt_rx_scan_known(&r,0,2)&&!rt_rx_scan_known(&r,0,0));
 rt_rx_unified_scan_grid(&r,600003000,600003,4,false,600003000,0,0,1000,0);
 rt_rx_unified_scan_grid(&r,600004000,600004,4,true,600004000,0,0,1000,500);
 assert(r.scan_slots[0]==0&&r.scan_slots[1]==0&&r.scan_qualified);
 puts("coverage preserved on unique grid rebase; intersection on ambiguity; clear only if no proof");
}
static void clock_padding(void){
 RtRxUnified r;rt_rx_unified_init(&r,0);assert(rt_rx_unified_set_mode(&r,RT_RX_MODE_AIS,0));
 rt_rx_unified_scan_clock(&r,0,0,2700);
 rt_rx_unified_scan_slots(&r,0,0,0,3);
 rt_rx_unified_scan_clock(&r,300000000u,300000000u,27000);
 assert(rt_rx_scan_error_us(&r)==27000u&&rt_rx_scan_padding(&r)==20000u&&rt_rx_scan_plan_padding(&r)==10000u);
 rt_rx_unified_scan_clock(&r,600000000u,600000000u,4200);
 assert(rt_rx_scan_error_us(&r)==4200u&&r.scan_slots[0]==3);
 rt_rx_unified_scan_slots(&r,600000000u,0,0,2250);
 rt_rx_unified_scan_slots(&r,600000000u,1,0,2250);
 assert(r.scan_rounds==1&&rt_rx_scan_padding(&r)==4200u&&rt_rx_scan_plan_padding(&r)==2100u);
 puts("PASS independent coverage, current time-service padding, no reset on reference or full round");
}
static void zone_timestamp_test(void){
 static RtRxUnified r;rt_rx_unified_init(&r,0);
 const uint64_t quantum=1ull<<RT_RX_AGE_SHIFT;
 rt_rx_unified_scan_clock(&r,0,0,0);
 assert(r.scan_age[0]==0x88&&rt_rx_zone_rank(&r,0,0)==4);
 rt_rx_unified_scan_slots(&r,0,0,0,2);
 assert(r.scan_age[0]==0x88); /* not a complete zone */
 rt_rx_unified_scan_slots(&r,0,0,2,1);
 assert(r.scan_age[0]==0x80);
 rt_rx_unified_scan_clock(&r,0,3*quantum,0);
 assert(r.scan_age[0]==0x80&&rt_rx_zone_age(&r,0,0)==3);
 rt_rx_unified_scan_slots(&r,0,1,0,3);
 assert(r.scan_age[0]==0x30&&rt_rx_zone_age(&r,1,0)==0);
 rt_rx_unified_scan_clock(&r,0,9*quantum,0);
 assert(rt_rx_zone_age(&r,0,0)==9&&rt_rx_zone_rank(&r,0,0)==4);
 rt_rx_unified_scan_clock(&r,0,16*quantum,0);
 assert(r.scan_age[0]==0x30&&rt_rx_zone_age(&r,0,0)==0);
 assert(rt_rx_zone_rank(&r,0,3)==4); /* actually missing even after wrap */
 rt_rx_unified_scan_slots(&r,0,0,3,2247);
 rt_rx_unified_scan_slots(&r,0,1,3,2247);
 assert(r.scan_rounds==1&&r.scan_age[0]==0x30); /* history survives round */
 assert(rt_rx_unified_set_mode(&r,RT_RX_MODE_AIS,0)&&r.scan_age[0]==0x30);
 rt_rx_unified_scan_clock(&r,0,17*quantum,0);
 assert(rt_rx_zone_age(&r,0,0)==1&&rt_rx_zone_age(&r,1,0)==14);
 puts("PASS packed time nibble, full zone evidence, no background aging, wrap and round/mode retention");
}
static void evidence_rollover(void){
 static RtRxUnified r;rt_rx_unified_init(&r,0);
 rt_rx_unified_scan_clock(&r,0,0,9000);
 for(unsigned q=0;q<2;q++)rt_rx_unified_scan_slots(&r,0,q,0,2228);
 assert(r.scan_slots[0]==2228&&r.scan_slots[1]==2228);
 for(unsigned e=1;e<=2;e++){
  uint64_t t=(uint64_t)e*16u*(1ull<<RT_RX_AGE_SHIFT);
  rt_rx_unified_scan_clock(&r,(uint32_t)t,t,20000);
  assert(r.scan_slots[0]==2228&&r.scan_slots[1]==2228&&!r.scan_rounds);
  assert(rt_rx_zone_rank(&r,0,2249)==4&&rt_rx_zone_rank(&r,1,2249)==4);
 }
 r.ais=true;r.grant_new=false;
 rt_rx_unified_scan_slots(&r,0,0,2228,1);
 rt_rx_unified_scan_slots(&r,0,0,2229,1);
 assert(r.scan_new_grants==1u);
 rt_rx_unified_scan_slots(&r,0,0,2230,20);
 rt_rx_unified_scan_slots(&r,0,1,2228,22);
 assert(r.scan_rounds==1u&&r.scan_new_grants==1u);
 puts("PASS 99% evidence after two age wraps, missing cells remain urgent, incremental grant counted once");
}
int main(void){evidence_rollover();zone_timestamp_test();clock_padding();grid_rebase();measured_switch();full_scan();shared_coverage_voice();ais_only_scan();rolling_stats();prediction_stats();nominal();edge();modes();short_lease();soft_target();slot_gate();long_run();puts("PASS: soft target, fresh voice, exclusive entry metric, bounded lease, early exit, wrap and exploration");}


