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
static void scan_visit(RtRxUnified*r,uint32_t t,unsigned ch){
 /* The target calls visit only after a genuine capture or valid CRC. */
 r->ais=true;r->channel=(uint8_t)ch;rt_rx_unified_visit(r,t);r->ais=false;
}
static void full_scan(void){
 RtRxUnified r;uint32_t t=UINT32_MAX-400000u,last[3]={t,t,t},avg,max;
 rt_rx_unified_init(&r,t);rt_rx_unified_observe(&r,t,7,7,last,false);
 scan_visit(&r,t+100000,0);scan_visit(&r,t+150000,0);
 assert(!rt_rx_unified_scan_stats(&r,&avg,&max));
 scan_visit(&r,t+500000,1);t+=500000;
 assert(rt_rx_unified_scan_stats(&r,&avg,&max)==1&&avg==500&&max==500);
 for(unsigned i=0;i<3;i++){t+=30000;last[i]=t;rt_rx_unified_observe(&r,t,7,7,last,false);}
 scan_visit(&r,t+10000,1);scan_visit(&r,t+510000,0);t+=510000;
 assert(rt_rx_unified_scan_stats(&r,&avg,&max)==2&&avg==550&&max==600);
 /* A change of VRS set resets both measurements and partial scan. */
 ++t;rt_rx_unified_observe(&r,t,1,1,last,false);
 assert(!rt_rx_unified_scan_stats(&r,&avg,&max));
 scan_visit(&r,t+1000,0);scan_visit(&r,t+2000,1);t+=2000;
 assert(!rt_rx_unified_scan_stats(&r,&avg,&max));
 t+=1000;last[0]=t;rt_rx_unified_observe(&r,t,1,1,last,false);
 assert(rt_rx_unified_scan_stats(&r,&avg,&max)==1&&avg==3);
 /* An interrupted partial round cannot complete using pre-TX evidence. */
 scan_visit(&r,t+1000,0);t+=2000;rt_rx_unified_observe(&r,t,1,1,last,true);
 t+=60000000;rt_rx_unified_observe(&r,t,1,1,last,true);
 assert(!rt_rx_unified_scan_stats(&r,&avg,&max));
 ++t;rt_rx_unified_observe(&r,t,1,1,last,false);
 scan_visit(&r,t+1000,1);t+=2000;last[0]=t;rt_rx_unified_observe(&r,t,1,1,last,false);
 assert(!rt_rx_unified_scan_stats(&r,&avg,&max));
 scan_visit(&r,t+1000,0);t+=1000;
 assert(rt_rx_unified_scan_stats(&r,&avg,&max)==1&&avg==3);
 assert(rt_rx_unified_set_mode(&r,RT_RX_MODE_AIS,t));
 assert(!rt_rx_unified_scan_stats(&r,&avg,&max));
 puts("PASS full scan all enabled VRS + AIS A/B, wrap, duplicate channel, configuration and exclusive reset");
}
int main(void){full_scan();rolling_stats();prediction_stats();nominal();edge();modes();short_lease();soft_target();slot_gate();long_run();puts("PASS: soft target, fresh voice, exclusive entry metric, bounded lease, early exit, wrap and exploration");}
