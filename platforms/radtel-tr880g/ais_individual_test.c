#include "ais_smart_exec.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void capacity_test(void){
 static RtAisStore store;RtAisSmart s={.store=&store};
 uint8_t owner[2][RT_AIS_WINDOW_SLOTS];
 for(unsigned i=0;i<RT_NAV_CAP;i++){
  store.records[i].mmsi=100000000u+i;
  for(unsigned j=0;j<RT_AIS_TARGET_RES;j++)
   rt_ais_smart_reserve(&s,store.records[i].mmsi,j&1u,100u+i*RT_AIS_TARGET_RES+j,3,0);
 }
 for(unsigned i=0;i<RT_NAV_CAP;i++){
  unsigned occupied=0;for(unsigned j=0;j<RT_AIS_TARGET_RES;j++)occupied+=store.records[i].reservations[j]!=0;
  assert(occupied==RT_AIS_TARGET_RES);
 }
 for(unsigned i=0;i<RT_NAV_CAP;i++){
  unsigned slot=2350u+i*RT_AIS_TARGET_RES;
  rt_ais_smart_project(&s,slot,owner);
  for(unsigned j=0;j<RT_AIS_TARGET_RES;j++)assert(owner[j&1u][j]==i+1u);
 }
 printf("PASS %u individual targets x %u distinct reservations (%u)\n",RT_NAV_CAP,RT_AIS_TARGET_RES,RT_NAV_CAP*RT_AIS_TARGET_RES);
}
static __attribute__((unused)) void lease_test(void){
 static RtTmrAis a;static RtTimeSync ts;
 rt_time_init(&ts,0);rt_ais_smart_bind(&a.smart,&ts);rt_tmr_ais_enter(&a);
 TrAisSettings cfg=tr_ais_defaults();rt_tmr_ais_settings(&a,&cfg);
 rt_time_update(&ts,60000000u);ts.phase_last=ts.raw;ts.phase3=0;ts.hits=8;
 ts.locked=ts.phase_rate=true;ts.uncertainty_ppm=250;
 a.smart.phase_epoch=ts.epoch;
 unsigned current=(unsigned)rt_ais_smart_slot(&a.smart,ts.mono,NULL);
 a.store.records[0].mmsi=1234567;
 a.store.records[0].fix=(RtFix){.valid=true,.ms=59000};
 a.store.records[1].mmsi=7654321;
 a.store.records[1].fix=(RtFix){.valid=true,.ms=30000};
 rt_ais_smart_reserve(&a.smart,1234567,0,current-10,0,11);
 rt_ais_smart_reserve(&a.smart,7654321,1,current-10,0,11);
 RtAisLease lease;
 assert(rt_ais_smart_lease(&a,60000,60000000,170000,14000,25000,0,0,&lease));
 assert(lease.predicted&&lease.channel==1&&lease.slot==current+1u&&lease.mmsi==7654321u);
 assert(lease.normal_us<=lease.hard_us&&lease.hard_us<=170000u);
 /* No reserve on either band: use the spare window but not beyond budget. */
 memset(a.store.records,0,sizeof a.store.records);
 assert(rt_ais_smart_lease(&a,60000,60000000,170000,14000,25000,0,0,&lease));
 assert(!lease.predicted&&lease.continuous&&lease.normal_us<=170000u);
 assert(!rt_ais_smart_lease(&a,60000,60000000,60000,14000,25000,0,0,&lease));
 /* A forecast just beyond the next voice quantum must not be sacrificed. */
 a.store.records[0].mmsi=1234567;
 rt_ais_smart_reserve(&a.smart,1234567,0,current-10,0,12);
 assert(!rt_ais_smart_lease(&a,60000,60000000,170000,14000,25000,0,0,&lease));
 puts("PASS individual lease freshness, whole-slot discovery and bounded voice protection");
}
static __attribute__((unused)) void discovery_batch(void){
 static RtTmrAis a;rt_tmr_ais_enter(&a);a.settings.rx_mode=TR_AIS_RX_SMART;
 RtAisLease lease;assert(rt_ais_smart_lease_with_restore(&a,1000,1000000,172000,18000,26000,13000,3,0,&lease));
 assert(lease.continuous&&!lease.predicted&&lease.normal_us==160667u&&lease.hard_us<=167000u);
 assert(rt_ais_smart_lease_with_restore(&a,1000,1000000,60000,18000,26000,13000,3,0,&lease));
 assert(!lease.continuous&&lease.normal_us==60000u&&lease.hard_us==60000u);
}
static __attribute__((unused)) void directed_test(void){
 static RtTmrAis a;static RtTimeSync ts;static RtRxUnified r;
 rt_time_init(&ts,0);rt_ais_smart_bind(&a.smart,&ts);rt_tmr_ais_enter(&a);
 TrAisSettings cfg=tr_ais_defaults();rt_tmr_ais_settings(&a,&cfg);
 rt_time_update(&ts,60000000u);ts.phase_last=ts.raw;ts.phase3=0;ts.hits=8;
 ts.locked=ts.phase_rate=true;ts.uncertainty_ppm=250;
 a.smart.phase_epoch=ts.epoch;
 unsigned current=(unsigned)rt_ais_smart_slot(&a.smart,ts.mono,NULL);
 r.mode=RT_RX_MODE_SHARED;r.scan_active=r.scan_qualified=true;r.scan_epoch=ts.epoch;
 memset(r.scan_map,255,sizeof r.scan_map);r.scan_slots[0]=2250;r.scan_slots[1]=2248;
 for(unsigned i=3;i<=4;i++){unsigned k=(current+i)%2250u;r.scan_map[rt_rx_scan_bank(1)][k>>3]&=(uint8_t)~(1u<<(k&7u));}
 RtAisLease lease;
 assert(rt_ais_smart_lease_coverage(&a,60000,60000000,170000,14000,25000,RT_RX_RESTORE_US,0,0,&r,&lease));
 assert(lease.channel==1&&lease.continuous&&lease.slot<=current+3u&&lease.normal_us<=lease.hard_us);
 assert(r.scan_slots[1]==2248&&!rt_rx_scan_known(&r,1,current+3u));
 memset(r.scan_map,255,sizeof r.scan_map);r.scan_slots[1]=2250;
 assert(!rt_ais_smart_lease_coverage(&a,60000,60000000,170000,14000,25000,RT_RX_RESTORE_US,0,0,&r,&lease));
 puts("PASS directed exploration prefers remaining holes, never credits a plan");
}
static __attribute__((unused)) void directed_full_scan(void){
 static RtTmrAis a;static RtTimeSync ts;static RtRxUnified r;
 rt_time_init(&ts,0);rt_ais_smart_bind(&a.smart,&ts);rt_tmr_ais_enter(&a);
 TrAisSettings cfg=tr_ais_defaults();rt_tmr_ais_settings(&a,&cfg);
 rt_rx_unified_init(&r,0);
 uint32_t us=60000000u;
 rt_time_update(&ts,us);ts.hits=8;ts.locked=ts.phase_rate=true;ts.uncertainty_ppm=250;
 a.smart.phase_epoch=ts.epoch;
 unsigned grants=0,steps=0;
 for(;steps<40000u&&!r.scan_rounds;steps++){
  rt_time_update(&ts,us);ts.phase_last=ts.raw;
  rt_rx_unified_scan_phase(&r,us,us/1000u,ts.epoch,true);
  RtAisLease lease;
  if(rt_ais_smart_lease_coverage(&a,us/1000u,us,170000u,14000u,25000u,RT_RX_RESTORE_US,0,grants&1u,&r,&lease)){
   assert(lease.continuous&&lease.slot_in_us&&lease.normal_us<=170000u);
   /* Model a capture starting before the selected boundary, ending at
      the normal deadline. Only actually complete slots are credited. */
   uint64_t end=rt_time_slot(&ts,ts.mono+lease.normal_us,0);
   assert(end>lease.slot);
   rt_rx_unified_scan_slots(&r,us,lease.channel,lease.slot,(unsigned)(end-lease.slot));
   ++grants;r.grants++;
   us+=lease.normal_us+RT_RX_RESTORE_US+25000u;
  }else us+=25000u;
 }
 assert(r.scan_rounds==1&&r.scan_last_ms>0&&r.scan_slots[0]==0&&r.scan_slots[1]==0);
 printf("PASS directed full 4500-slot sweep: %u grants, %u opportunities, %u ms model time\n",grants,steps,r.scan_last_ms);
}
static void prediction_misses(void){
 static RtAisStore store;RtAisSmart s={.store=&store};
 RtAisRecord*a=&store.records[0];a->mmsi=1234567;
 rt_ais_smart_reserve(&s,a->mmsi,0,100,7,0);
 /* A skipped slot or wrong band is not an observed miss. */
 rt_ais_smart_watch(&s,0,2349);rt_ais_smart_watch_reset(&s); /* canceled capture */
 rt_ais_smart_watch_finish(&s,0,2350,2351,60000);assert(rt_ais_smart_misses(a,0,2350)==0);
 rt_ais_smart_watch(&s,0,2349);rt_ais_smart_watch_finish(&s,1,2350,2351,60000);
 assert(rt_ais_smart_misses(a,0,2350)==0);
 rt_ais_smart_watch_finish(&s,0,2351,2352,60000);assert(rt_ais_smart_misses(a,0,2350)==0);
 rt_ais_smart_watch(&s,0,4599);
 rt_ais_smart_watch_packet(&s,0,4600,7654321); /* different MMSI is not a hit */
 rt_ais_smart_watch_finish(&s,0,4600,4601,120000);
 assert(rt_ais_smart_misses(a,0,4600)==1);
 rt_ais_smart_watch_finish(&s,0,4600,4601,120000);assert(rt_ais_smart_misses(a,0,4600)==1);
 rt_ais_smart_watch(&s,0,6849);rt_ais_smart_watch_packet(&s,0,6850,a->mmsi);
 rt_ais_smart_watch_finish(&s,0,6850,6851,180000);assert(rt_ais_smart_misses(a,0,6850)==0);
 for(unsigned k=0;k<3;k++){
  uint32_t slot=9100u+2250u*k;rt_ais_smart_watch(&s,0,slot-1);
  rt_ais_smart_watch_finish(&s,0,slot,slot+1,240000u+k*60000u);
  if(k<2)assert(rt_ais_smart_misses(a,0,slot)==k+1);
 }
 uint8_t owner[2][RT_AIS_WINDOW_SLOTS];rt_ais_smart_project(&s,15850,owner);
 assert(!owner[0][0]&&a->mmsi==1234567);
 /* Far and receding -> two; close/approaching and emergency retain
    their reservation. Use independent resets so fits are deterministic. */
 for(unsigned mode=0;mode<4;mode++){
  rt_ais_smart_reset(&s);memset(&store,0,sizeof store);
  store.own=(RtFix){.lat_e7=600000000,.lon_e7=250000000,.valid=true,.motion_valid=true,.sog_ckn=0};
  a=&store.records[0];a->mmsi=mode==3?970000001u:1234567u;a->emergency=mode==3;
  a->fix=(RtFix){.lat_e7=mode==1?600100000:602000000,.lon_e7=250000000,.valid=true,.motion_valid=true,.sog_ckn=1000,.cog_cdeg=mode==2?18000:0};
  rt_ais_smart_reserve(&s,a->mmsi,1,100,7,0);
  for(unsigned k=0;k<2;k++){
   uint32_t slot=2350u+2250u*k,now=60000u+k*60000u;store.own.ms=now;
   rt_ais_smart_watch(&s,1,slot-1);rt_ais_smart_watch_finish(&s,1,slot,slot+1,now);
   if(mode==0&&k==0)assert(rt_ais_smart_misses(a,1,slot)==1);
   if(mode)assert(rt_ais_smart_misses(a,1,slot)==0);
  }
  rt_ais_smart_project(&s,6850,owner);assert((owner[1][0]!=0)==(mode!=0));
  assert(a->mmsi);
 }
 puts("PASS per-MMSI confirmed misses, hit, other MMSI, partial/band, far/receding, close/approaching and emergency");
}
static void preventive_monitor(void){
 static RtAisStore s;RtAisRecord*a=&s.records[0];
 s.own=(RtFix){.lat_e7=600000000,.lon_e7=250000000,.valid=true,.motion_valid=true,.sog_ckn=0,.ms=1000};
 a->mmsi=1234567;a->sog_valid=a->cog_valid=true;
 a->fix=(RtFix){.lat_e7=600500000,.lon_e7=250000000,.valid=true,.motion_valid=true,.sog_ckn=1000,.cog_cdeg=18000,.ms=1000};
 rt_ais_monitor_refresh(&s,0,1000);assert(rt_ais_monitor_class(a)==RT_MONITOR_DANGER); /* 3 NM, TCPA 18 min */
 s.own.valid=false;rt_ais_monitor_refresh(&s,0,2000);assert(rt_ais_monitor_class(a)==RT_MONITOR_DANGER);
 s.own.valid=true;a->fix.cog_cdeg=0;rt_ais_monitor_refresh(&s,0,2000);assert(rt_ais_monitor_class(a)==RT_MONITOR_NORMAL);
 a->fix.lat_e7=600100000;rt_ais_monitor_refresh(&s,0,2000);assert(rt_ais_monitor_class(a)==RT_MONITOR_NEAR);
 a->fix.lat_e7=601200000;a->fix.cog_cdeg=18000;rt_ais_monitor_refresh(&s,0,2000);assert(rt_ais_monitor_class(a)==RT_MONITOR_NORMAL); /* TCPA >30 min */
 a->fix.lat_e7=600500000;rt_ais_monitor_refresh(&s,0,2000);assert(rt_ais_monitor_class(a)==RT_MONITOR_DANGER);
 rt_ais_monitor_refresh(&s,0,181001);assert(rt_ais_monitor_class(a)==RT_MONITOR_NORMAL);
 a->emergency=true;assert(rt_ais_monitor_class(a)==RT_MONITOR_EMERGENCY);
 puts("PASS preventive CPA/TCPA, distance, receding, GPS HOLD, stale and emergency");
}
static void saturated_store(void){
 static RtAisStore s;memset(&s,0,sizeof s);
 s.own=(RtFix){.lat_e7=600000000,.lon_e7=250000000,.valid=true,.ms=1000};
 RtAisMessage m={.position=true,.fix={.lat_e7=600001000,.lon_e7=250000000,.valid=true,.ms=1000}};
 for(unsigned i=0;i<RT_NAV_CAP;i++){m.mmsi=100000000u+i;assert(rt_ais_ingest(&s,&m,1000));assert(rt_ais_monitor_class(&s.records[i])==RT_MONITOR_DANGER);}
 m.mmsi=200000001u;m.fix.lat_e7=610000000;
 assert(!rt_ais_ingest(&s,&m,1000)); /* distant newcomer cannot evict danger */
 s.own.valid=false;assert(!rt_ais_ingest(&s,&m,1000)); /* risk retained in GPS HOLD */
 s.own.valid=true;s.records[RT_NAV_CAP-1u].fix.valid=false;
 assert(rt_ais_ingest(&s,&m,1000)&&s.records[RT_NAV_CAP-1u].mmsi==m.mmsi);
 m.mmsi=970000001u;assert(rt_ais_ingest(&s,&m,1000)&&s.records[RT_NAV_CAP-1u].emergency);
 puts("PASS saturated 72-target database protects danger and emergency, prefers stale");
}
static void packet_bits(uint8_t*p,unsigned at,unsigned n,uint32_t v){
 for(unsigned i=n;i--;){unsigned k=at+i;if(v&1u)p[k/8]|=(uint8_t)(128u>>(k%8));v>>=1;}
}
static void information_packet_path(void){
 static RtAisStore store;static RtTimeSync ts;RtAisSmart s={.store=&store};
 memset(&store,0,sizeof store);rt_time_init(&ts,0);rt_ais_smart_bind(&s,&ts);
 RtAisRecord*a=&store.records[0];a->mmsi=123456789u;
 uint8_t packet[55]={0};packet_bits(packet,0,6,5);packet_bits(packet,8,30,a->mmsi);
 /* Exercise the actual accepted-packet observation path, not just helper. */
 for(unsigned i=0;i<4;i++){
  uint32_t us=1000000u+i*360000000u;
  rt_time_update(&ts,us);rt_ais_smart_capture(&s,1,us);
  rt_time_update(&ts,us+1000u);rt_ais_smart_packet_index(&s,1,packet,sizeof packet,0,0,i&1u?RT_AIS_NONE:0u);
 }
 uint32_t d;unsigned q;
 assert(a->info_intervals==3u&&a->info_period==360000u&&a->info_tag==(128u|5u));
 assert(rt_ais_smart_info_next(a,1440950u,&d,&q)==3u&&d==50u&&q==1u);
 /* Completed static data still records its actual arrival; it is not
    eligible for costly information-only visits. */
 RtAisMessage m={.mmsi=a->mmsi,.type=5,.named=true,.ship_type=70,.length_m=10,.beam_m=3};
 strcpy(m.name,"ACTUAL");assert(rt_ais_ingest(&store,&m,1441000u));
 rt_ais_smart_info_observe(a,1,5,1441000u);
 assert(a->info_at==1441000u&&!rt_ais_smart_info_next(a,1441000u,&d,&q));
 a->static_seen=0;a->name[0]=0;a->ship_type=a->length_m=a->beam_m=0;
 /* Static part B is distinct from name-bearing A. */
 a->info_tag=0;a->info_intervals=0;
 memset(packet,0,sizeof packet);packet_bits(packet,0,6,24);packet_bits(packet,8,30,a->mmsi);packet_bits(packet,38,2,1);
 rt_time_update(&ts,1100000000u);rt_ais_smart_capture(&s,0,1100000000u);
 rt_time_update(&ts,1100001000u);rt_ais_smart_packet(&s,0,packet,23,0,0);
 assert(a->info_tag==56u&&rt_ais_smart_info_value(a,56u)==2u);
 puts("PASS accepted packet path records long static recurrence and separates 24A/24B");
}
static void indexed_packet_equivalence(void){
 static RtAisStore db[2];static RtTimeSync ts[2];RtAisSmart s[2]={{0},{0}};
 const unsigned idx=RT_NAV_CAP-1u;
 for(unsigned j=0;j<2;j++){
  db[j].records[idx].mmsi=123456789u;db[j].records[0].mmsi=987654321u;
  rt_time_init(&ts[j],0);rt_ais_smart_bind(&s[j],&ts[j]);s[j].store=&db[j];
  rt_time_update(&ts[j],60000000u);ts[j].phase_last=ts[j].raw;
  ts[j].hits=8;ts[j].locked=ts[j].phase_rate=true;ts[j].uncertainty_ppm=10;
  s[j].phase_epoch=ts[j].epoch;
 }
 uint8_t packet[23]={0};packet_bits(packet,0,6,1);packet_bits(packet,151,3,2);
 for(unsigned k=0;k<4;k++){
  packet_bits(packet,8,30,k==3?123456780u:123456789u);
  uint32_t us=60000000u+k*80000u;
  for(unsigned j=0;j<2;j++){
   rt_time_update(&ts[j],us);ts[j].phase_last=ts[j].raw;rt_ais_smart_capture(&s[j],0,us);
   rt_time_update(&ts[j],us+1000u);
  }
  rt_ais_smart_packet(&s[0],0,packet,sizeof packet,0,0);
  rt_ais_smart_packet_index(&s[1],0,packet,sizeof packet,0,0,k==0?idx:k==1?0u:RT_AIS_NONE);
  assert(!memcmp(&db[0],&db[1],sizeof db[0]));
  assert(s[0].generation==s[1].generation&&s[0].cursor==s[1].cursor);
 }
 assert(db[0].records[idx].last_zone&&s[0].cursor_valid);
 puts("PASS indexed packet equals independent lookup for reserved, wrong-index and unknown MMSI");
}
static __attribute__((unused)) void information_test(void){
 static RtTmrAis a;static RtTimeSync ts;static RtRxUnified r;
 memset(&a,0,sizeof a);rt_time_init(&ts,0);rt_ais_smart_bind(&a.smart,&ts);rt_tmr_ais_enter(&a);
 TrAisSettings cfg=tr_ais_defaults();rt_tmr_ais_settings(&a,&cfg);
 /* Independent per-contact long-period recurrence despite dynamic traffic. */
 for(unsigned i=0;i<RT_NAV_CAP;i++){
  RtAisRecord*b=&a.store.records[i];b->mmsi=100000000u+i;
  for(unsigned n=0;n<4;n++){
   rt_ais_smart_info_observe(b,1,5,360000u*n+i);
   rt_ais_smart_info_observe(b,0,1,360000u*n+i+1u);
  }
  uint32_t d;unsigned q;
  assert(rt_ais_smart_info_next(b,1440000u+i-50u,&d,&q)==3u&&d==50u&&q==1u);
  assert(rt_ais_smart_info_next(b,1440000u+i,&d,&q)==3u&&d==360000u&&q==1u);
  assert(rt_ais_smart_info_next(b,1800000u+i-50u,&d,&q)==3u&&d==50u&&q==1u);
  assert(!rt_ais_smart_info_next(b,1800000u+i,&d,&q)); /* no third unconfirmed occurrence */
 }
 /* No phase lock, known long static recurrence may use ordinary budget. */
 uint32_t us=1439950000u;rt_time_update(&ts,us);
 rt_rx_unified_init(&r,0);memset(r.scan_map,255,sizeof r.scan_map);r.scan_slots[0]=r.scan_slots[1]=2250;
 RtAisLease x;assert(rt_ais_zone_lease(&a,us/1000u,us,214000u,352000u,20000u,26300u,8000u,0,&r,&x));
 assert(x.channel==1&&!x.priority&&x.hard_us+8000u<=RT_RX_ZONE_NORMAL_CAP_US);
 /* Protect unexplored cells even though the same recurrence is imminent. */
 memset(r.scan_map,0,sizeof r.scan_map);r.scan_slots[0]=r.scan_slots[1]=0;r.grants=2;
 assert(rt_ais_zone_lease(&a,us/1000u,us,214000u,352000u,20000u,26300u,8000u,0,&r,&x)&&x.channel==0&&x.has_hole);
 r.grants=1;assert(rt_ais_zone_lease(&a,us/1000u,us,214000u,352000u,20000u,26300u,8000u,0,&r,&x)&&x.channel==0&&x.has_hole);
 r.grants=0;assert(rt_ais_zone_lease(&a,us/1000u,us,214000u,352000u,20000u,26300u,8000u,0,&r,&x)&&x.channel==1&&!x.priority);
 /* Ordinary mode-1 lease can catch one subsequent opportunity too, with
    no change to the RF/voice cap and no claim of an observed first one. */
 us+=360000000u;rt_time_update(&ts,us);
 memset(r.scan_map,255,sizeof r.scan_map);r.scan_slots[0]=r.scan_slots[1]=2250;
 assert(rt_ais_zone_lease(&a,us/1000u,us,214000u,352000u,20000u,26300u,8000u,0,&r,&x));
 assert(x.channel==1&&!x.priority&&x.hard_us+8000u<=RT_RX_ZONE_NORMAL_CAP_US);
 /* Once complete, the same observed packet earns no information appointment. */
 for(unsigned i=0;i<RT_NAV_CAP;i++){RtAisRecord*b=&a.store.records[i];b->name[0]='N';b->ship_type=70;b->length_m=10;b->beam_m=3;
  uint32_t d;unsigned q;assert(!rt_ais_smart_info_next(b,us/1000u,&d,&q));}
 memset(r.scan_map,255,sizeof r.scan_map);r.scan_slots[0]=r.scan_slots[1]=2250;
 assert(!rt_ais_zone_lease(&a,us/1000u,us,214000u,352000u,20000u,26300u,8000u,0,&r,&x));
 puts("PASS 72 long-period information forecasts, GPS/phase-independent ordinary lease, protected coverage, no stale/complete forecast");
}
static void information_missed_and_late(void){
 const uint32_t period=360000u;
 /* Exercise wrap of the real raw-ms timestamp as well as late packets. */
 for(unsigned wrap=0;wrap<2u;wrap++){
  uint32_t t=wrap?UINT32_MAX-2u*period+1000u:1000u;
  RtAisRecord a={.mmsi=123456789u};
  for(unsigned i=0;i<4;i++)rt_ais_smart_info_observe(&a,1,5,t+i*period);
  uint32_t at=t+3u*period,d;unsigned q;
  assert(a.info_intervals==3u&&a.info_period==period);
  /* Older/duplicate packet of another type AND another channel cannot
     rewind the recurrence or evict the trained static stream. */
  rt_ais_smart_info_observe(&a,0,1,at-1u);
  rt_ais_smart_info_observe(&a,0,24,at-1u);
  rt_ais_smart_info_observe(&a,0,24,at);
  assert(a.info_tag==(128u|5u)&&a.info_at==at&&a.info_intervals==3u&&a.info_period==period);
  assert(rt_ais_smart_info_next(&a,at+period-50u,&d,&q)==3u&&d==50u&&q==1u);
  assert(rt_ais_smart_info_next(&a,at+period+1u,&d,&q)==3u&&d==period-1u);
  assert(rt_ais_smart_info_next(&a,at+2u*period-50u,&d,&q)==3u&&d==50u);
  assert(!rt_ais_smart_info_next(&a,at+2u*period,&d,&q));
  rt_ais_smart_info_observe(&a,1,5,at+2u*period+40u);
  assert(a.info_intervals==3u&&a.info_period==period+5u&&a.info_at==at+2u*period+40u);
  assert(rt_ais_smart_info_next(&a,a.info_at+a.info_period-50u,&d,&q)==3u&&d==50u);
  /* A third-period gap is not inferred as verified periodicity. */
  rt_ais_smart_info_observe(&a,1,5,a.info_at+3u*period);
  assert(a.info_intervals<3u&&!rt_ais_smart_info_next(&a,a.info_at+100u,&d,&q));
 }
 /* A doubled gap above the single-period limit can still be recognized. */
 RtAisRecord long_p={.mmsi=123456789u};
 for(unsigned i=0;i<4;i++)rt_ais_smart_info_observe(&long_p,1,5,1000u+i*600000u);
 rt_ais_smart_info_observe(&long_p,1,5,3001000u);
 assert(long_p.info_intervals==3u&&long_p.info_period==600000u);
 /* Do not treat 2:1 as evidence until the original stream was trained. */
 RtAisRecord young={.mmsi=123456789u};
 rt_ais_smart_info_observe(&young,1,5,1000u);
 rt_ais_smart_info_observe(&young,1,5,361000u);
 rt_ais_smart_info_observe(&young,1,5,1081000u);
 assert(young.info_intervals==1u&&young.info_period==720000u);
 puts("PASS late cross-type/band, raw-ms wrap, bounded second forecast and doubled-gap reacquisition");
}
static void named_retention(void){
 static RtAisStore s;memset(&s,0,sizeof s);
 RtAisMessage m={.position=true,.fix={.lat_e7=600000000,.lon_e7=250000000,.valid=true,.ms=1000}};
 for(unsigned i=0;i<RT_NAV_CAP;i++){
  m.mmsi=100000000u+i;
  if(i<RT_NAV_CAP-1u){m.named=true;strcpy(m.name,"NAMED");m.ship_type=70;m.length_m=10;m.beam_m=3;}
  else{m.named=false;m.name[0]=0;m.ship_type=0;m.length_m=m.beam_m=0;}
  assert(rt_ais_ingest(&s,&m,1000+i));
 }
 /* Oldest contact is displaced, not the sole newly discovered MMSI. */
 m.mmsi=200000001u;m.fix.ms=2000;
 assert(rt_ais_ingest(&s,&m,2000));
 assert(s.records[0].mmsi==m.mmsi&&s.records[RT_NAV_CAP-1u].mmsi==100000000u+RT_NAV_CAP-1u);
 /* Existing MMSI can still be enriched when every position is live. */
 RtAisMessage name={.mmsi=s.records[RT_NAV_CAP-1u].mmsi,.type=24,.named=true};strcpy(name.name,"MERGED");
 assert(rt_ais_ingest(&s,&name,2001));
 assert(!strcmp(s.records[RT_NAV_CAP-1u].name,"MERGED")&&s.records[RT_NAV_CAP-1u].fix.ms==1000u);
 /* No duplicate cache: a static-only stranger cannot evict live positions. */
 name.mmsi=300000001u;assert(!rt_ais_ingest(&s,&name,2002));
 /* With one free record, static A/B before position merge by MMSI. */
 memset(&s.records[1],0,sizeof s.records[1]);
 assert(rt_ais_ingest(&s,&name,2003));
 RtAisMessage fields={.mmsi=name.mmsi,.type=24,.ship_type=70,.length_m=30,.beam_m=8};
 assert(rt_ais_ingest(&s,&fields,2004));
 m.mmsi=name.mmsi;m.fix.ms=2005;assert(rt_ais_ingest(&s,&m,2005));
 unsigned found=0;for(unsigned i=0;i<RT_NAV_CAP;i++)if(s.records[i].mmsi==m.mmsi){
  RtAisRecord*a=&s.records[i];assert(!strcmp(a->name,"MERGED")&&a->length_m==30&&a->beam_m==8&&a->static_seen==3u&&a->fix.valid);found++;
 }
 assert(found==1u&&s.records[1].mmsi==m.mmsi);
 puts("PASS saturated database admission age, direct static A/B merge and new contact retention");
}
static __attribute__((unused)) void preventive_lease(void){
 static RtTmrAis a;static RtTimeSync ts;static RtRxUnified r;
 rt_time_init(&ts,0);rt_ais_smart_bind(&a.smart,&ts);rt_tmr_ais_enter(&a);
 TrAisSettings cfg=tr_ais_defaults();rt_tmr_ais_settings(&a,&cfg);
 rt_time_update(&ts,60000000u);ts.phase_last=ts.raw;ts.phase3=0;ts.hits=8;
 ts.locked=ts.phase_rate=true;ts.uncertainty_ppm=250;a.smart.phase_epoch=ts.epoch;
 unsigned current=(unsigned)rt_ais_smart_slot(&a.smart,ts.mono,NULL);
 r.mode=RT_RX_MODE_SHARED;r.scan_active=r.scan_qualified=true;r.scan_epoch=ts.epoch;
 a.store.records[0].mmsi=100000001;a.store.records[1].mmsi=100000002;
 rt_ais_monitor_set(&a.store.records[1],RT_MONITOR_DANGER);
 rt_ais_smart_reserve(&a.smart,100000001,0,current-10,0,11);
 rt_ais_smart_reserve(&a.smart,100000002,1,current-10,0,13);
 RtAisLease lease;
 for(unsigned g=0;g<2;g++){
  r.grants=g;assert(rt_ais_smart_lease_coverage(&a,60000,60000000,170000,14000,25000,RT_RX_RESTORE_US,0,0,&r,&lease));
  assert(lease.predicted&&lease.channel==1&&lease.mmsi==100000002u&&lease.slot==current+3u);
 }
 r.grants=2;assert(rt_ais_smart_lease_coverage(&a,60000,60000000,170000,14000,25000,RT_RX_RESTORE_US,0,0,&r,&lease));
 assert(lease.continuous&&!lease.predicted&&lease.channel==1); /* novel slots plus the danger when tied */
 a.store.records[0].emergency=true;
 assert(rt_ais_smart_lease_coverage(&a,60000,60000000,170000,14000,25000,RT_RX_RESTORE_US,0,0,&r,&lease));
 assert(lease.predicted&&lease.channel==0&&lease.mmsi==100000001u);
 /* A conflicting stale ordinary reservation cannot hide the danger. */
 a.store.records[2].mmsi=100000003;a.store.records[1].fix.ms=59000;
 rt_ais_smart_reserve(&a.smart,100000003,1,current-9,0,12);
 uint8_t owner[2][RT_AIS_WINDOW_SLOTS];rt_ais_smart_project(&a.smart,current,owner);
 assert(owner[1][3]==2);
 rt_ais_smart_reset(&a.smart);assert(rt_ais_monitor_class(&a.store.records[1])==RT_MONITOR_DANGER);
 a.store.records[0].emergency=false;
 rt_ais_smart_reserve(&a.smart,100000001,0,current-10,0,12);
 r.grants=2;
 assert(rt_ais_smart_lease_coverage(&a,60000,60000000,70000,14000,60000,RT_RX_RESTORE_US,0,0,&r,&lease));
 assert(lease.continuous&&!lease.predicted&&lease.normal_us<=70000u); /* unfit appointment cannot block useful discovery */
 puts("PASS danger beyond next voice quantum, two monitoring grants, one reconnaissance, emergency and conflicting owners");
}
static __attribute__((unused)) void priority_dp_test(void){
 RtAisPlan p;RtAisRewardEvent ev[39];
 for(unsigned i=0;i<39;i++)ev[i]=(RtAisRewardEvent){.offset=(uint16_t)i,.a=(4u<<6)|63u};
 ev[1].b=6u<<6;
 assert(rt_ais_dp_priority(&p,0,1,1,0,39,ev,39));
 assert(rt_ais_dp_switch(&p,0,1,1,0,true,true,false)); /* one emergency beats all danger */
 ev[0].a=6u<<6;ev[1].b=5u<<6;
 assert(rt_ais_dp_priority(&p,0,1,1,0,39,ev,39));
 assert(!rt_ais_dp_switch(&p,0,1,1,0,true,true,false)); /* don't drop present emergency */
 ev[0].a=4u<<6;
 assert(rt_ais_dp_priority(&p,0,1,1,0,39,ev,39));
 assert(rt_ais_dp_switch(&p,0,1,1,0,true,true,false)); /* protected exploration beats danger */
 puts("PASS lexicographic 39-slot emergency, protected exploration and preventive priority");
}
static __attribute__((unused)) void zone_grid_test(void){
 assert(!rt_rx_scan_tail_ready(0,0,100)&&!rt_rx_scan_tail_ready(100,98,100)&&!rt_rx_scan_tail_ready(100,99,99)&&rt_rx_scan_tail_ready(100,99,100));
 static unsigned char seen[2][RT_RX_ZONES_PER_MIN];
 for(unsigned pass=0;pass<4;pass++){
  memset(seen,0,sizeof seen);
  for(uint64_t z=(uint64_t)pass*4u*RT_RX_ZONES_PER_MIN;z<(uint64_t)(pass+1u)*4u*RT_RX_ZONES_PER_MIN;z++){
   unsigned q,n;
   if(rt_ais_zone_scan(z,&q,&n)){assert(q<2&&n>=1&&n<=2);seen[q][z%RT_RX_ZONES_PER_MIN]++;}
  }
  for(unsigned q=0;q<2;q++)for(unsigned i=0;i<RT_RX_ZONES_PER_MIN;i++)assert(seen[q][i]==1);
 }
 puts("PASS four deterministic passes cover all 750 zones on both bands exactly once");
}
static void zone_model(unsigned scenario){
 /* 0: empty map, 1: phase changes, 2: cold/high PAD and DMA drops,
    3: 97% pre-covered with scattered holes on both bands,
    4: field-like 2% loss and cold PAD, 5: final two coincident holes,
    6: ten consecutive field-PAD 9 ms rounds (no injected loss),
    7/8: fixed A/B ordinary shared coverage, 9/10: fixed A/B with DMA losses and varying voice windows. */
 static RtTmrAis a;static RtTimeSync ts;static RtRxUnified r;
 memset(&a,0,sizeof a);rt_time_init(&ts,0);rt_ais_smart_bind(&a.smart,&ts);rt_tmr_ais_enter(&a);
 bool fixed=scenario>=7u;unsigned qfixed=fixed?(scenario-7u)%2u:2u;
 TrAisSettings cfg=tr_ais_defaults();if(fixed)cfg.rx_mode=(uint8_t)qfixed;rt_tmr_ais_settings(&a,&cfg);
 rt_rx_unified_init(&r,0);rt_rx_unified_scan_select(&r,qfixed,0);
 bool long_run=scenario==6,intermittent=scenario==1,stress=scenario>=2&&!long_run&&(!fixed||scenario>=9u);
 uint16_t unc=stress?2000:45;
 ts.uncertainty_ppm=unc;ts.gps_uncertainty_ppm=unc;ts.gps_trained=ts.gps_rate=!stress;
 uint32_t us=0;unsigned steps=0,grants=0,productive=0,partial=0,repeat=0,missed=0,chased=0;
 uint32_t last_progress=0,max_stall=0,minute=0;
 rt_rx_unified_scan_clock(&r,us,ts.mono,rt_time_scan_error(&ts));
 if(scenario==3||scenario==5){
  /* Different sparse holes on A and B, including minute boundaries. */
  for(unsigned q=0;q<2;q++)for(unsigned k=0;k<RT_RX_SCAN_SLOTS;k++)
   if(scenario==5?k!=0u:(k+q*17u)%33u)rt_rx_unified_scan_slots(&r,0,q,k,1u);
  if(scenario==3)assert(rt_rx_scan_permille(&r,2)>960u&&rt_rx_scan_permille(&r,2)<980u);
  else assert(r.scan_slots[0]==2249u&&r.scan_slots[1]==2249u);
 }
 /* Model voice observations in cursor order, including individual returns
    following each grant. Use production admission, chase and PAD credit. */
 r.enabled=r.seen=r.served=r.scan_seen=7u;unsigned cursor=2;
 uint32_t last[3]={0,0,0};
 unsigned rounds=long_run?10u:1u;
 for(;steps<(long_run?200000u:65000u)&&r.scan_rounds<rounds;steps++){
  rt_time_update(&ts,us);
  if(stress&&us/60000000u>minute){minute=us/60000000u;printf("stress %u minute %u covered %u/%u\n",scenario,minute,r.scan_slots[0],r.scan_slots[1]);}
  ts.locked=ts.phase_rate=intermittent&&(us/17000000u%3u==1u);ts.hits=ts.locked?8:0;
  ts.phase_last=ts.raw;ts.uncertainty_ppm=unc;ts.gps_fit_at=ts.raw;ts.epoch=us/17000000u;
  ts.phase3=intermittent?(int32_t)(ts.epoch*19271u%80000u):0;
  rt_rx_unified_scan_clock(&r,us,ts.mono,long_run?9000u:rt_time_scan_error(&ts));
  RtAisLease lease;
  uint32_t lead=stress?19500u:21000u,back=8000u,per=stress?28600u:26300u;
  uint32_t normal=rt_rx_unified_zone_budget(&r,us,per,back,cursor,true,false);
  bool short_round=r.served!=r.enabled;
  if(short_round)normal=rt_rx_unified_chase_budget(&r,us,per,back,cursor,true);
  uint32_t cap=stress?(213000u-(steps%5u)*(scenario==4?2000u:7000u)):214000u;
  if(normal>cap)normal=cap;
  bool offer=rt_ais_zone_lease(&a,us/1000u,us,normal,normal,lead,per,back,grants&1u,&r,&lease);
  if(offer&&rt_ais_zone_wait_voice(&r,&lease,lead,per))offer=false;
  if(offer&&short_round&&!rt_ais_zone_chase_due(&r,&lease,lead,per))offer=false;
  if(offer){
   if(fixed)assert(lease.channel==qfixed);
   assert(lease.continuous&&!lease.slot_in_us&&!lease.priority&&lease.zones<=2u&&lease.hard_us<=normal);
   assert(short_round?rt_rx_unified_start_chase(&r,us,lease.hard_us,lease.channel,back):rt_rx_unified_start_zone(&r,us,lease.hard_us,lease.channel,back,false));
   if(short_round)chased++;
   uint32_t pad=rt_rx_scan_plan_padding(&r);
   uint64_t padded_first=rt_rx_clock_slot(ts.mono+lead+500u+pad,0)+1u,padded_end=rt_rx_clock_slot(ts.mono+lease.normal_us-5000u-pad,0);
   assert(lease.slot>=padded_first&&lease.slot<padded_end);
   uint64_t first=rt_rx_clock_slot(ts.mono+lead+500u,0)+1u,end=rt_rx_clock_slot(ts.mono+lease.normal_us-4500u,0);
   unsigned before=r.scan_slots[0]+r.scan_slots[1],before_round=r.scan_rounds,count=0;
   uint32_t end_us=us+lease.normal_us;
   rt_time_update(&ts,end_us);rt_rx_unified_scan_clock(&r,end_us,ts.mono,long_run?9000u:rt_time_scan_error(&ts));
   if(stress&&scenario!=5&&grants%(scenario==4?46u:11u)==4u)missed++;
   else if(end>first){count=(unsigned)(end-first);rt_rx_unified_scan_slots(&r,end_us,lease.channel,first,count);}
   unsigned after=r.scan_rounds!=before_round?(fixed?1u:2u)*RT_RX_SCAN_SLOTS:r.scan_slots[0]+r.scan_slots[1];
   if(long_run&&r.scan_rounds!=before_round)printf("PAD9 round %u: %u ms, max %u ms\n",r.scan_rounds,r.scan_last_ms,r.scan_max_ms);
   if(after>before){productive++;if(after-before<count)repeat+=count-(after-before);
    uint32_t gap=end_us-last_progress;if(gap>max_stall)max_stall=gap;last_progress=end_us;
   }
   if(lease.zones==2u&&end-first<6u)partial++;
   ++grants;rt_rx_unified_end(&r,false);
   us=end_us+back;
  }
  /* No idle waiting: the next complete voice observation sets a fresh
     deadline. Test the actual voice gap, not just planned lease cap. */
  us+=stress?26000u+(steps%7u)*433u:per;
  cursor=(cursor+1u)%3u;last[cursor]=us;
  rt_rx_unified_observe(&r,us,7,7,last,false);
 }
 printf("directed timer scenario %u: grants=%u productive=%u partial=%u repeat=%u missed=%u chased=%u VRS>300=%u max-stall=%u ms rounds=%u last=%u ms\n",scenario,grants,productive,partial,repeat,missed,chased,r.deadline_misses,max_stall/1000u,r.scan_rounds,r.scan_last_ms);
 assert(r.scan_rounds==rounds&&r.scan_last_ms<(scenario==5?185000u:scenario==3?240000u:stress?1000000u:500000u));
 if(stress&&scenario!=5)assert(missed);
 assert(!r.deadline_misses&&r.chase_grants==chased);
 if(long_run)assert(r.scan_rounds==10u&&r.scan_max_ms<=240000u&&!missed);
 if(fixed)assert(!r.scan_slots[qfixed^1u]);
 if(scenario==2)assert(chased); /* actual partial-round admission still exercised */

}
static bool mode2_tune(void*ctx,uint32_t hz){(void)ctx;assert(hz==161975000u||hz==162025000u);return true;}
static bool mode2_capture(void*ctx){(void)ctx;return true;}
static void mode2_pause(void*ctx){(void)ctx;}
/* Run the real tune/settle/capture state machine with synchronous successful
   mock I/O, not merely the ranking helper. */
static void info_due(RtAisRecord*a,unsigned q,unsigned due,unsigned type){
 *a=(RtAisRecord){.mmsi=123456789u+q,.info_at=due-360000u,
  .info_period=360000u,.info_tag=(uint8_t)(type|(q<<7)),.info_intervals=3u};
 if(type==56u)a->name[0]='N'; /* useful fields, weight 2 */
}
static __attribute__((unused)) void mode2_info_admission(void){
 static RtTmrAis a;static RtTimeSync ts;static RtRxUnified r;
 RtTmrAisIO io={.tune=mode2_tune,.capture=mode2_capture,.pause=mode2_pause};
 for(unsigned scenario=0;scenario<5u;scenario++){
  memset(&a,0,sizeof a);rt_time_init(&ts,0);rt_ais_smart_bind(&a.smart,&ts);rt_tmr_ais_enter(&a);
  TrAisSettings cfg=tr_ais_defaults();rt_tmr_ais_settings(&a,&cfg);
  rt_rx_unified_init(&r,0);assert(rt_rx_unified_set_mode(&r,RT_RX_MODE_AIS,0));
  RtAisPlanExec x={0};
  for(unsigned ms=0;ms<1000u;ms++){
   rt_time_update(&ts,ms*1000u);if(a.capture)a.last_block_ms=ms;
   rt_tmr_ais_smart_step_coverage(&a,&io,&x,ms,ms*1000u,&r);
  }
  assert(a.capture&&a.schedule.channel==0u&&!x.info_used&&!x.info_pending);
  x.info_check=992u; /* sample exactly at the controlled overlap */
  info_due(&a.store.records[0],1,1060u,scenario==1u?56u:5u);
  if(scenario<=1u)info_due(&a.store.records[1],0,1055u,5u);
  if(scenario==4u)a.config.settle_ms=40u; /* late physical readiness */
  for(unsigned ms=1000u;ms<=1500u;ms++){
   rt_time_update(&ts,ms*1000u);if(a.capture)a.last_block_ms=ms;
   /* Busy through the whole first forecast, then a different valid
      appointment at 1300ms must still get the unused quota. */
   if(scenario==2u){
    a.stream.lane[0].status=ms<1090u?RT_PS_ACTIVE:RT_PS_IDLE;
    if(ms==1090u)info_due(&a.store.records[0],1,1300u,5u);
   }
   if(scenario==3u)a.stream.lane[0].status=ms<1004u?RT_PS_ACTIVE:RT_PS_IDLE;
   rt_tmr_ais_smart_step_coverage(&a,&io,&x,ms,ms*1000u,&r);
   assert(!a.fault);
   if(ms==1000u&&scenario==0u){assert(x.info_pending&&!x.info_used&&!a.capture&&a.schedule.channel==1u);}
   if(scenario==1u)assert(!x.info_used&&!x.info_pending&&a.schedule.channel==0u); /* higher base weight */
   if(scenario==2u&&ms<1090u)assert(!x.info_used&&!x.info_pending&&a.schedule.channel==0u);
   if(scenario==2u&&ms==1300u)assert(x.info_used&&a.capture&&a.schedule.channel==1u);
   if((scenario==0u||scenario==3u)&&ms==1060u)assert(x.info_used&&a.capture&&a.schedule.channel==1u);
   if(scenario==4u&&ms>=1060u)assert(!x.info_used&&!x.info_pending); /* late tune cannot claim quota */
  }
  assert(a.capture&&a.schedule.channel==0u);
  assert(x.info_used==(scenario==0u||scenario==2u||scenario==3u));
 }
 puts("PASS AIS-only equal-weight opposite-band choice, higher base value, busy retry, real ADC admission and late readiness");
}
static __attribute__((unused)) void zone_mode2_model(unsigned scenario){
 bool priority=scenario==1u||scenario==2u,emergency=scenario==2u,gap=scenario==3u,long_run=scenario==4u,both=scenario==5u,busy=scenario==6u,info=scenario==7u;
 static RtTmrAis a;static RtTimeSync ts;static RtRxUnified r;RtAisPlanExec x={0};
 memset(&a,0,sizeof a);rt_time_init(&ts,0);rt_ais_smart_bind(&a.smart,&ts);rt_tmr_ais_enter(&a);
 TrAisSettings cfg=tr_ais_defaults();rt_tmr_ais_settings(&a,&cfg);
 rt_rx_unified_init(&r,0);assert(rt_rx_unified_set_mode(&r,RT_RX_MODE_AIS,0));
 RtTmrAisIO io={.tune=mode2_tune,.capture=mode2_capture,.pause=mode2_pause};
 if(info){RtAisRecord*b=&a.store.records[0];b->mmsi=100000001u;b->info_at=1000u-360000u;b->info_period=360000u;b->info_tag=128u|5u;b->info_intervals=3u;}
 uint64_t next=0,start=0;bool live=false,first=true;uint32_t epoch=0;unsigned tunes=0,rare[2]={0};
 for(uint32_t ms=0;ms<(long_run?1210000u:245000u)&&r.scan_rounds<(long_run?10u:(priority||gap||both||busy||info)?1u:2u);ms++){
  uint32_t us=ms*1000u;rt_time_update(&ts,us);
  if(priority){
   ts.locked=ts.phase_rate=true;ts.hits=8;ts.phase_last=ts.raw;ts.phase3=0;
   ts.phase_error_us=0;ts.uncertainty_ppm=45;
   if(ms==1000u||ms==61000u){
    a.store.records[0].mmsi=100000001u;
    rt_ais_monitor_set(&a.store.records[0],RT_MONITOR_DANGER);
    a.store.records[0].emergency=emergency&&ms==61000u;
    uint32_t slot=(uint32_t)rt_ais_smart_slot(&a.smart,ts.mono,0);
    rt_ais_smart_reserve(&a.smart,100000001u,1,slot,0,6u);
   }
  }else ts.epoch=ms/17000u; /* no packets, no phase, epoch changes */
  rt_rx_unified_scan_clock(&r,us,ts.mono,rt_time_scan_error(&ts));
  if(a.capture){a.last_block_ms=ms;if(busy)a.scan=a.head+1u;}
  rt_tmr_ais_smart_step_coverage(&a,&io,&x,ms,us,&r);assert(!a.fault);
  if(long_run&&ms%360000u==1000u){assert(a.capture);rare[a.schedule.channel]++;}
  if(info&&ms==1000u)assert(a.capture&&a.schedule.channel==1u);
  if(info&&ms==1500u)assert(a.capture&&a.schedule.channel==0u);
  if(priority&&ms==1150u)assert(a.capture&&a.schedule.channel==1u); /* appointment */
  if(priority&&ms==1500u)assert(a.capture&&a.schedule.channel==0u); /* back to A */
  if(priority&&ms==60050u)assert(r.scan_slots[0]<RT_RX_SCAN_SLOTS); /* hole not fabricated */
  if(priority&&ms==61150u)assert(a.capture&&a.schedule.channel==1u); /* danger/emergency outrank hole repair */
  if(gap&&ms==60500u)assert(a.capture&&a.schedule.channel==1u); /* B while A repair is not due */
  if((gap||both)&&ms>=20000u&&ms<20100u){live=false;continue;}
  if(both&&ms>=80000u&&ms<80100u){live=false;continue;}
  if((both||busy)&&ms==62000u)assert(a.capture&&a.schedule.channel==1u); /* delivered sample gap */
  if(!a.capture){live=false;continue;}
  if(!live||epoch!=a.schedule.epoch){live=true;epoch=a.schedule.epoch;start=ts.mono;first=true;tunes++;}
  if(first)next=rt_rx_scan_capture_first(&r,start);
  uint64_t end=rt_rx_scan_capture_end(&r,ts.mono);
  if(end>next){rt_rx_unified_scan_slots(&r,us,a.schedule.channel,next,(unsigned)(end-next));next=end;first=false;}
 }
 printf("AIS-only %s: rounds=%u last=%u ms tunes=%u\n",info?"learned static excursion":both?"both bands with gaps":busy?"persistent decoder backlog":gap?"sparse A gap chase":emergency?"emergency override":priority?"danger and hole repair":"no phase",r.scan_rounds,r.scan_last_ms,tunes);
 if(both||busy)assert(r.scan_rounds==1&&r.scan_last_ms>=120000u&&r.scan_last_ms<245000u&&tunes>=2u);
 else if(priority||gap||info)assert(r.scan_rounds==1&&r.scan_last_ms>=120000u&&r.scan_last_ms<190000u&&tunes>=4u);
 else if(long_run){assert(r.scan_rounds==10u&&r.scan_max_ms<120300u&&tunes==11u);assert(rare[0]==2u&&rare[1]==2u);puts("PASS alternating sweep order receives both bands at 360-second recurrence");}
 else assert(r.scan_rounds==2&&r.scan_last_ms>=120000u&&r.scan_last_ms<120300u&&tunes==3u);
}
static void zone_budget_test(void){
 RtRxUnified r;rt_rx_unified_init(&r,0);r.enabled=r.seen=r.served=7;
 uint32_t now=1000000u;r.last[0]=now-52600u;r.last[1]=now-26300u;r.last[2]=now;
 uint32_t normal=rt_rx_unified_zone_budget(&r,now,26300,8000,2,true,false);
 uint32_t priority=rt_rx_unified_zone_budget(&r,now,26300,8000,2,true,true);
 assert(normal==213100u&&priority==352000u);
 assert(rt_rx_unified_zone_budget(&r,now,26300,8000,2,false,false)==160500u);
 r.served=3;assert(!rt_rx_unified_zone_budget(&r,now,26300,8000,2,true,true));
 puts("PASS zone budget: full VRS round, ordered 300ms target, conservative SQL0, bounded priority exception");
}
static void hole_chase_test(void){
 RtRxUnified r;rt_rx_unified_init(&r,0);
 r.enabled=r.seen=7;r.served=1;r.scan_active=true;r.scan_clock_ms=200000;
 r.scan_slots[0]=r.scan_slots[1]=2100;
 uint32_t now=200000000u,per=26000u,lead=20000u,back=8000u;
 r.last[0]=now;r.last[1]=now-25000u;r.last[2]=now-50000u;
 rt_rx_unified_scan_clock(&r,now,now,4000);
 assert(!rt_rx_unified_zone_budget(&r,now,per,back,0,true,false));
 uint32_t budget=rt_rx_unified_chase_budget(&r,now,per,back,0,true);
 assert(budget>=60000u&&budget+back<=222000u);
 RtAisLease l={.due_us=70000,.hard_us=100000,.continuous=true,.has_hole=true};
 assert(rt_ais_zone_wait_voice(&r,&l,lead,per)); /* next VRS fits before hole */
 l.due_us=30000;
 assert(!rt_ais_zone_wait_voice(&r,&l,lead,per)&&rt_ais_zone_chase_due(&r,&l,lead,per));
 assert(!rt_rx_unified_start_zone(&r,now,l.hard_us,0,back,false));
 assert(rt_rx_unified_start_chase(&r,now,l.hard_us,0,back)&&r.chase_grants==1);
 rt_rx_unified_end(&r,false);assert(!rt_rx_unified_chase_budget(&r,now,per,back,0,true));
 r.served=1;r.last[2]=now-290000u;
 assert(!rt_rx_unified_chase_budget(&r,now,per,back,0,true)); /* voice deadline wins */
 puts("PASS impending hole, real voice work ahead, partial round, normal cap and overdue VRS protection");
}
static __attribute__((unused)) void zone_age_priority_test(void){
 static RtTmrAis a;static RtTimeSync ts;static RtRxUnified r;
 memset(&a,0,sizeof a);rt_time_init(&ts,0);rt_ais_smart_bind(&a.smart,&ts);rt_tmr_ais_enter(&a);
 TrAisSettings cfg=tr_ais_defaults();rt_tmr_ais_settings(&a,&cfg);
 uint32_t us=60139000u;rt_time_update(&ts,us);
 rt_rx_unified_init(&r,0);rt_rx_unified_scan_clock(&r,us,ts.mono,0);
 r.scan_rounds=1;r.age_tick=8;memset(r.scan_age,0x88,sizeof r.scan_age);
 memset(r.scan_map,255,sizeof r.scan_map);r.scan_slots[0]=r.scan_slots[1]=2250;
 RtAisLease l;
 assert(!rt_ais_zone_lease(&a,us/1000u,us,214000u,352000u,20000u,26300u,8000u,0,&r,&l)); /* no needless fresh repeat */
 r.scan_age[2]=0x08; /* old B zone even though current round covered it */
 r.scan_clock_ms=r.scan_at_ms+200000u;assert(rt_rx_scan_chasing(&r)); /* maintenance survives sparse stage */
 assert(rt_ais_zone_lease(&a,us/1000u,us,214000u,352000u,20000u,26300u,8000u,0,&r,&l));
 assert(l.channel==1&&l.age_full&&l.age_rank==4&&l.scan_end_slot>2256u);
 r.enabled=r.seen=7;r.served=1;
 assert(rt_ais_zone_chase_due(&r,&l,20000u,26300u));
 puts("PASS old zone outranks fresh even when covered this round, partial VRS chase");
}
static __attribute__((unused)) void zone_priority_test(void){
 static RtTmrAis a;static RtTimeSync ts;static RtRxUnified r;
 rt_time_init(&ts,0);rt_ais_smart_bind(&a.smart,&ts);rt_tmr_ais_enter(&a);
 TrAisSettings cfg=tr_ais_defaults();rt_tmr_ais_settings(&a,&cfg);
 rt_rx_unified_init(&r,0);r.grants=2;
 uint32_t us=60139000u;rt_time_update(&ts,us);ts.hits=8;ts.locked=ts.phase_rate=true;ts.phase_last=ts.raw;ts.uncertainty_ppm=10;
 unsigned cur=(unsigned)rt_ais_smart_slot(&a.smart,ts.mono,NULL);
 RtAisLease x,y;assert(rt_ais_zone_lease(&a,us/1000u,us,214000u,352000u,20000u,26300u,8000u,0,&r,&x));
 assert(x.zones==2&&x.channel==0&&!x.priority&&x.slot==2256u);
 memset(r.scan_map,255,sizeof r.scan_map);r.scan_slots[0]=r.scan_slots[1]=2250;
 assert(!rt_ais_zone_lease(&a,us/1000u,us,214000u,352000u,20000u,26300u,8000u,0,&r,&y)); /* no needless fresh repeat */
 memset(r.scan_map,0,sizeof r.scan_map);r.scan_slots[0]=r.scan_slots[1]=0;
 RtAisRecord*b=&a.store.records[0];b->mmsi=1234567;rt_ais_monitor_set(b,RT_MONITOR_DANGER);
 rt_ais_smart_reserve(&a.smart,b->mmsi,0,cur-10u,0,2256u-(cur-10u));
 memset(r.scan_map,255,sizeof r.scan_map);r.scan_slots[0]=r.scan_slots[1]=2250;
 assert(rt_ais_zone_lease(&a,us/1000u,us,214000u,352000u,20000u,26300u,8000u,0,&r,&y)&&y.priority==RT_MONITOR_DANGER); /* important visit on known map */
 memset(r.scan_map,0,sizeof r.scan_map);r.scan_slots[0]=r.scan_slots[1]=0;
 assert(rt_ais_zone_lease(&a,us/1000u,us,214000u,352000u,20000u,26300u,8000u,0,&r,&y));
 printf("merge base: slot=%llu zones=%u us=%u, merged slot=%llu zones=%u us=%u rank=%u\n",(unsigned long long)x.slot,x.zones,x.normal_us,(unsigned long long)y.slot,y.zones,y.normal_us,y.priority);
 assert(y.zones==2&&y.priority==RT_MONITOR_DANGER&&y.normal_us>=x.normal_us&&y.normal_us<=x.normal_us+2u); /* target already inside (rounding) */
 a.store.records[1].mmsi=2234567;rt_ais_monitor_set(&a.store.records[1],RT_MONITOR_DANGER);
 rt_ais_smart_reserve(&a.smart,2234567,0,cur-10u,0,2262u-(cur-10u));
 assert(rt_ais_zone_lease(&a,us/1000u,us,214000u,352000u,20000u,26300u,8000u,0,&r,&y));
 assert(y.zones==3&&y.channel==0&&y.normal_us>x.normal_us);
 a.store.records[2].mmsi=3234567;rt_ais_monitor_set(&a.store.records[2],RT_MONITOR_DANGER);
 rt_ais_smart_reserve(&a.smart,3234567,0,cur-10u,0,2265u-(cur-10u));
 assert(rt_ais_zone_lease(&a,us/1000u,us,214000u,352000u,20000u,26300u,8000u,0,&r,&y));
 assert(y.zones==4&&y.priority==RT_MONITOR_DANGER&&y.hard_us+8000u<=360000u);
 assert(!rt_rx_unified_start_zone(&r,us,y.hard_us,0,8000u,false)); /* no extension without priority */
 assert(rt_rx_unified_start_zone(&r,us,y.hard_us,0,8000u,true));
 assert(rt_rx_unified_stop_due(&r,us+1,true)); /* main PTT unconditionally preempts */
 puts("PASS zone priority merge: two, three, four zones; no extra if included, covered-map skip and hard PTT cap");
}
/* A hole before an existing MMSI must not create a duplicate. Rejected
 * position updates still identify the existing contact for RF metadata. */
static void ingest_index_test(void){
 static RtAisStore db;unsigned ix=0;
 db.records[RT_NAV_CAP-1u].mmsi=123456789u;
 db.records[RT_NAV_CAP-1u].fix=(RtFix){.valid=true,.ms=1000};
 RtAisMessage m={.mmsi=123456789u,.type=24,.named=true};strcpy(m.name,"INDEX");
 assert(rt_ais_ingest_index(&db,&m,1001,&ix)&&ix==RT_NAV_CAP-1u&&!db.records[0].mmsi);
 m.position=true;m.fix=(RtFix){.valid=true,.ms=999};
 assert(!rt_ais_ingest_index(&db,&m,1002,&ix)&&ix==RT_NAV_CAP-1u);
 m.mmsi=0;assert(!rt_ais_ingest_index(&db,&m,1003,&ix)&&ix==RT_AIS_NONE);
 m.mmsi=123456790u;m.position=false;
 assert(rt_ais_ingest_index(&db,&m,1004,&ix)&&ix==0u);
 puts("PASS ingestion index retains one MMSI, reports rejected positions and empty admission");
}
/* A fixed band must retain the shared forecast/coverage policy; exclusive
 * reception must never retune even for a dangerous opposite-band contact. */
static void single_band_test(void){
 static RtTmrAis a;static RtTimeSync ts;static RtRxUnified r;
 RtTmrAisIO io={.tune=mode2_tune,.capture=mode2_capture,.pause=mode2_pause};
 for(unsigned q=0;q<2;q++){
  memset(&a,0,sizeof a);rt_time_init(&ts,0);rt_ais_smart_bind(&a.smart,&ts);rt_tmr_ais_enter(&a);
  TrAisSettings cfg=tr_ais_defaults();cfg.rx_mode=(uint8_t)q;rt_tmr_ais_settings(&a,&cfg);
  uint32_t us=60139000u;rt_time_update(&ts,us);ts.hits=8;ts.locked=ts.phase_rate=true;ts.phase_last=ts.raw;ts.uncertainty_ppm=10;
  rt_rx_unified_init(&r,0);rt_rx_unified_scan_select(&r,q,us);rt_rx_unified_scan_clock(&r,us,ts.mono,0);
  RtAisLease l;
  assert(rt_ais_zone_lease(&a,us/1000u,us,214000u,352000u,20000u,26300u,8000u,q^1u,&r,&l)&&l.channel==q&&l.has_hole);
  unsigned cur=(unsigned)rt_ais_smart_slot(&a.smart,ts.mono,NULL);
  RtAisRecord*b=&a.store.records[0];b->mmsi=1234567;rt_ais_monitor_set(b,RT_MONITOR_DANGER);
  rt_ais_smart_reserve(&a.smart,b->mmsi,q^1u,cur-10u,0,2256u-(cur-10u));
  memset(r.scan_map,255,sizeof r.scan_map);r.scan_slots[q]=2250;
  memset(r.scan_age,r.age_tick|(r.age_tick<<4),sizeof r.scan_age);r.scan_rounds=1;
  assert(!rt_ais_zone_lease(&a,us/1000u,us,214000u,352000u,20000u,26300u,8000u,q^1u,&r,&l));
  rt_ais_smart_reserve(&a.smart,b->mmsi,q,cur-10u,0,2256u-(cur-10u));
  assert(rt_ais_zone_lease(&a,us/1000u,us,214000u,352000u,20000u,26300u,8000u,q^1u,&r,&l)&&l.channel==q&&l.priority==RT_MONITOR_DANGER);
  /* No phase lock: information forecast remains eligible on the selected band. */
  memset(&a.store.records[0],0,sizeof a.store.records[0]);ts.locked=false;ts.hits=0;
  info_due(&a.store.records[1],q^1u,us/1000u+50u,5u);
  assert(!rt_ais_zone_lease(&a,us/1000u,us,214000u,352000u,20000u,26300u,8000u,q^1u,&r,&l));
  info_due(&a.store.records[2],q,us/1000u+50u,5u);
  assert(rt_ais_zone_lease(&a,us/1000u,us,214000u,352000u,20000u,26300u,8000u,q^1u,&r,&l)&&l.channel==q&&!l.priority);
#ifdef RT_AIS_MONO
  assert(l.appointment);
  memset(r.scan_map,0,sizeof r.scan_map);r.scan_slots[q]=0;r.grants=2;
  assert(rt_ais_zone_lease(&a,us/1000u,us,214000u,352000u,20000u,26300u,8000u,q^1u,&r,&l)&&l.channel==q&&l.appointment);
  r.enabled=r.seen=r.served=7u;RtAisLease future=l;future.due_us=100000u;
  assert(rt_ais_zone_wait_voice(&r,&future,20000u,26300u));
  future.due_us=25000u;assert(!rt_ais_zone_wait_voice(&r,&future,20000u,26300u));
  r.served=3u;assert(rt_ais_zone_chase_due(&r,&future,20000u,26300u));
  rt_tmr_ais_mode(&a,RT_AIS_ALTERNATE);assert(a.config.mode==(q?RT_AIS_CH2:RT_AIS_CH1));
#endif
  assert(rt_rx_unified_set_mode(&r,RT_RX_MODE_AIS,us));RtAisPlanExec x={0};
  uint32_t epoch=0;uint64_t next=0;
  for(unsigned ms=us/1000u;ms<us/1000u+65000u;ms++){
   rt_time_update(&ts,ms*1000u);rt_rx_unified_scan_clock(&r,ms*1000u,ts.mono,0);
   if(a.capture){a.last_block_ms=ms;a.scan=a.head+(ms%1000u<400u);}
   rt_tmr_ais_smart_step_coverage(&a,&io,&x,ms,ms*1000u,&r);
   assert(!a.fault&&a.schedule.channel==q&&!x.info_pending);
   if(!a.capture)continue;
   if(!epoch){epoch=a.schedule.epoch;next=rt_rx_scan_capture_first(&r,ts.mono);}
   assert(a.schedule.epoch==epoch);
   uint64_t end=rt_rx_scan_capture_end(&r,ts.mono);
   if(end>next){rt_rx_unified_scan_slots(&r,ms*1000u,q,next,(unsigned)(end-next));next=end;}
  }
  assert(r.scan_rounds==1u&&r.scan_last_ms>=60000u&&r.scan_last_ms<60200u&&!r.scan_slots[q^1u]&&!a.gaps);
  rt_rx_unified_scan_select(&r,q^1u,us+65000000u);
  assert(!r.scan_rounds&&!r.scan_slots[0]&&!r.scan_slots[1]&&!r.age_valid);
  rt_rx_unified_scan_clock(&r,us+65000000u,ts.mono,0);
  rt_rx_unified_scan_slots(&r,us+65000000u,q,0,RT_RX_SCAN_SLOTS);
  assert(!r.scan_slots[q]&&!r.scan_rounds);
  rt_rx_unified_scan_slots(&r,us+65000000u,q^1u,0,2100u);
  assert(rt_rx_scan_known(&r,q^1u,0)&&!rt_rx_scan_known(&r,q,0));
  rt_rx_zone_stamp(&r,q^1u,0,r.age_tick);rt_rx_zone_stamp(&r,q^1u,1,(r.age_tick+8u)&15u);
  assert(rt_rx_zone_age(&r,q^1u,0)==0&&rt_rx_zone_age(&r,q^1u,3)==8);
  r.scan_clock_ms=r.scan_at_ms+60000u;
  assert(rt_rx_scan_chasing(&r)&&rt_rx_scan_permille(&r,2u)==933u);
 }
 puts("PASS fixed A/B: selected discovery, danger/static forecasts, one physical tune, real one-band round and fresh mode change");
}
#ifdef RT_AIS_MONO
int main(void){single_band_test();ingest_index_test();indexed_packet_equivalence();zone_budget_test();hole_chase_test();zone_model(7);zone_model(8);zone_model(9);zone_model(10);preventive_monitor();saturated_store();information_packet_path();information_missed_and_late();named_retention();prediction_misses();
#else
int main(void){single_band_test();ingest_index_test();indexed_packet_equivalence();zone_grid_test();zone_budget_test();hole_chase_test();zone_age_priority_test();zone_priority_test();zone_model(0);zone_model(1);zone_model(2);zone_model(3);zone_model(4);zone_model(5);zone_model(6);zone_model(7);zone_model(8);zone_mode2_model(0);zone_mode2_model(1);zone_mode2_model(2);zone_mode2_model(3);zone_mode2_model(4);zone_mode2_model(5);zone_mode2_model(6);zone_mode2_model(7);preventive_monitor();saturated_store();information_packet_path();information_test();information_missed_and_late();mode2_info_admission();named_retention();preventive_lease();priority_dp_test();prediction_misses();discovery_batch();directed_test();directed_full_scan();
#endif
 static RtAisStore store;RtAisSmart s={.store=&store};
 uint8_t owner[2][RT_AIS_WINDOW_SLOTS];
 store.records[0].mmsi=1234567;store.records[1].mmsi=9876543;
 rt_ais_smart_reserve(&s,1234567,0,100,2,0);
 rt_ais_smart_reserve(&s,1234567,0,120,1,0);
 rt_ais_smart_reserve(&s,1234567,1,130,3,0);
 rt_ais_smart_reserve(&s,9876543,1,131,1,0);
 rt_ais_smart_project(&s,2350,owner);
 assert(owner[0][0]==1&&owner[0][20]==1&&owner[1][30]==1&&owner[1][31]==2);
 rt_ais_smart_project(&s,4600,owner);
 assert(owner[0][0]==1&&!owner[0][20]&&owner[1][30]==1&&!owner[1][31]);
 rt_ais_smart_reserve(&s,1234567,0,4600,0,2300);
 rt_ais_smart_project(&s,4650,owner);assert(!owner[0][0]);
 rt_ais_smart_project(&s,6900,owner);assert(owner[0][0]==1);
 /* Natural record memset during eviction cannot leave a prediction for the new MMSI. */
 memset(&store.records[0],0,sizeof store.records[0]);store.records[0].mmsi=2222222;
 rt_ais_smart_project(&s,6901,owner);
 for(unsigned q=0;q<2;q++)for(unsigned k=0;k<RT_AIS_WINDOW_SLOTS;k++)assert(!owner[q][k]);
 rt_ais_smart_reserve(&s,2222222,0,7000,0,15);
 rt_ais_smart_project(&s,7010,owner);assert(owner[0][5]==1);
 rt_ais_smart_project(&s,7016,owner);assert(!owner[0][0]);
 rt_ais_smart_reset(&s);assert(s.store==&store&&!s.cursor_valid);
 puts("PASS individual SOTDMA occurrences, expiry, new slot, record eviction and reset");
 capacity_test();
#ifndef RT_AIS_MONO
 lease_test();
#endif
}


