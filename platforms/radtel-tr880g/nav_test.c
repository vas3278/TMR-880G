#include "navigation.h"
#include "survival.h"
#include <assert.h>
#include <string.h>
#include <math.h>
#include <stdio.h>
static RtFix fix(int32_t lat,int32_t lon,uint32_t ms){return (RtFix){.lat_e7=lat,.lon_e7=lon,.ms=ms,.valid=true,.motion_valid=true,.sog_ckn=200,.cog_cdeg=9000};}
/* Independent long-double spherical oracle: cross/dot, not haversine.
 * Compare local and global distances, dateline, poles, near antipodes. */
static double max_local_m,max_global_m,max_bearing_deg;
static void check_geometry(int32_t lat,int32_t lon,int32_t lat2,int32_t lon2){
 RtFix a=fix(lat,lon,1000),b=fix(lat2,lon2,1000);
 const long double k=acosl(-1.L)/1800000000.L;
 long double p=lat*k,q=lat2*k,l=remainderl(((long double)lon2-lon)*k,2*acosl(-1.L));
 long double y=sinl(l)*cosl(q),x=cosl(p)*sinl(q)-sinl(p)*cosl(q)*cosl(l);
 long double dot=sinl(p)*sinl(q)+cosl(p)*cosl(q)*cosl(l),cross=hypotl(x,y);
 long double ref=6371008.8L*atan2l(cross,dot);
 float nm,brg;rt_nav_geometry(&a,&b,&nm,&brg);
 double err=fabs((double)nm*1852.-(double)ref);
 assert(isfinite(nm)&&isfinite(brg));
 if(ref<=37040.L){assert(err<.05);if(err>max_local_m)max_local_m=err;}
 else{assert(err<8.);if(err>max_global_m)max_global_m=err;}
 /* At coincident/antipodal positions the bearing is undefined. */
 if(cross>1e-12L){
  double e=fabs((double)remainderl(brg-atan2l(y,x),2*acosl(-1.L)))*180./acos(-1.);
  assert(e<.001);if(e>max_bearing_deg)max_bearing_deg=e;
 }
}
static uint32_t rng=0x9e3779b9u;
static uint32_t rnd(void){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;}
static void geometry_precision(void){
 const int32_t pairs[][4]={{600000000,250000000,600000001,250000001},{600000000,1799999999,600000000,-1799999999},
 {899999999,1799999999,899999998,-1799999999},{-899999999,-1799999999,-899999998,1799999999},
 {600000000,250000000,-599999999,-1550000000},{0,0,0,1800000000},{900000000,0,-900000000,0},
 {0,0,0,0},{899999999,0,899999999,1800000000},{0,1799999999,0,-1799999999}};
 for(unsigned i=0;i<sizeof pairs/sizeof pairs[0];i++)check_geometry(pairs[i][0],pairs[i][1],pairs[i][2],pairs[i][3]);
 for(unsigned i=0;i<50000;i++){
  int32_t lat=(int32_t)(rnd()%1800000001u)-900000000,lon=(int32_t)((int64_t)(rnd()%3600000001u)-1800000000);
  int32_t lat2=(int32_t)(rnd()%1800000001u)-900000000,lon2=(int32_t)((int64_t)(rnd()%3600000001u)-1800000000);
  check_geometry(lat,lon,lat2,lon2);
  int32_t dlat=(int32_t)(rnd()%5000001u)-2500000,dlon=(int32_t)(rnd()%5000001u)-2500000;
  if((int64_t)lat+dlat>900000000||(int64_t)lat+dlat<-900000000)dlat=-dlat;
  int64_t l=(int64_t)lon+dlon;if(l>1800000000LL)l-=3600000000LL;if(l<-1800000000LL)l+=3600000000LL;
  check_geometry(lat,lon,lat+dlat,(int32_t)l);
 }
 printf("FPU geometry: local max %.6f m, global max %.6f m, bearing max %.7f deg (100010 pairs)\n",max_local_m,max_global_m,max_bearing_deg);
}
int main(void){
 geometry_precision();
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
