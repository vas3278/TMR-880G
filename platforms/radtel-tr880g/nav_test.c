#include "navigation.h"
#include "survival.h"
#include <assert.h>
#include <string.h>
static RtFix fix(int32_t lat,int32_t lon,uint32_t ms){return (RtFix){.lat_e7=lat,.lon_e7=lon,.ms=ms,.valid=true,.motion_valid=true,.sog_ckn=200,.cog_cdeg=9000};}
int main(void){
 RtNav n;RtSolution s;uint8_t rank[RT_NAV_CAP];rt_nav_init(&n);
 assert(!rt_nav_mark(&n,1000));RtFix own=fix(0,0,1000);assert(rt_nav_own(&n,&own));assert(rt_nav_mark(&n,1000));
 own=fix(0,10000,2000);assert(rt_nav_own(&n,&own));assert(rt_nav_solution(&n,2000,&s)&&s.distance_m==111&&s.bearing_cdeg==27000&&s.relative_valid);
 RtTarget t={.mmsi=123456789,.fix=fix(0,30000,2000)};strcpy(t.name,"SHIP");assert(rt_nav_ingest(&n,&t,2000));
 assert(rt_nav_select(&n,t.mmsi,2000));assert(rt_nav_solution(&n,2000,&s)&&s.distance_m==222);
 t.mmsi=970123456;t.fix=fix(0,20000,2000);assert(rt_nav_ingest(&n,&t,2000));assert(n.alarm&&n.selected==t.mmsi);
 assert(!rt_nav_select(&n,123456789,2000));assert(!rt_nav_clear_search(&n));assert(rt_nav_rank(&n,2000,rank)==2&&n.targets[rank[0]].mmsi==t.mmsi);
 t.mmsi=972123456;assert(rt_nav_ingest(&n,&t,2000)&&n.selected==970123456);rt_nav_ack(&n);assert(rt_nav_select(&n,t.mmsi,2000));
 assert(!rt_nav_solution(&n,18001,&s));rt_nav_ack(&n);assert(rt_nav_clear_search(&n));
 own=fix(0,1799990000,20000);assert(rt_nav_own(&n,&own));t.mmsi=123456788;t.fix=fix(0,-1799990000,20000);assert(rt_nav_ingest(&n,&t,20000));assert(rt_nav_select(&n,t.mmsi,20000));assert(rt_nav_solution(&n,20000,&s)&&s.distance_m==222&&s.bearing_cdeg==9000);
 own.sog_ckn=0;own.ms=21000;assert(rt_nav_own(&n,&own));assert(rt_nav_solution(&n,21000,&s)&&!s.relative_valid);
 RtFix point=fix(0,0,1000);own=fix(0,10000,500000);
 assert(rt_nav_fix_solution(&own,&point,true,500000,&s)&&s.distance_m==111&&s.age_ms==499000);
 assert(!rt_nav_fix_solution(&own,&point,false,500000,&s));
 assert(!rt_nav_fix_solution(&own,&point,true,515001,&s));
 RtSurvival surv={0};rt_survival_enter(&surv,1000);RtSurvPolicy p=rt_survival_policy(&surv,16000,false,false,false);assert(p.display_sleep&&p.gps_request&&p.voice_watch&&p.ais_watch&&!p.tx_allowed);
 p=rt_survival_policy(&surv,16001,false,true,true);assert(!p.display_sleep&&!p.tx_allowed);rt_survival_leave(&surv);assert(!rt_survival_policy(&surv,17000,false,false,false).ais_watch);
 return 0;
}
