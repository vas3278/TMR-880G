#include "ais_model.h"
#include <math.h>
#include <string.h>
#define PI 3.14159265358979323846f
static bool alarm(uint32_t m){unsigned p=m/1000000;return p==970||p==972||p==974;}
static bool fresh(const RtFix*f,uint32_t now,uint32_t age){return rt_fix_valid(f)&&now-f->ms<=age;}
/* Reduce the centidegree course before converting to float: exact zero
 * components for cardinal courses and no precision loss near 360 degrees. */
static float course_sin(unsigned course){
 int32_t d=(int32_t)(course%36000u);
 if(d>18000)d-=36000;
 if(d>9000)d=18000-d;
 else if(d<-9000)d=-18000-d;
 return rt_nav_sin(d*(PI/18000.f));
}
static bool velocity(const RtFix*f,bool sv,bool cv,float*x,float*y){
 *x=*y=0;if(!sv||f->sog_ckn>10220)return false;
 if(!f->sog_ckn)return true;
 if(!cv||f->cog_cdeg>=36000)return false;
 float v=f->sog_ckn/6000.f;*x=course_sin(f->cog_cdeg)*v;*y=course_sin(f->cog_cdeg+9000u)*v;return true;
}
static void pos(const RtFix*,const RtFix*,float*,float*);
#ifdef RT_AIS_UNIFIED
static unsigned monitor_level(const RtFix*,const RtFix*,bool,bool,bool,uint32_t);
#endif
#ifdef RT_AIS_UNIFIED
/* Static fields are useful even when there is no free position record.
 * Bounded, lazy expiry: no periodic cache work, no extra navigation target. */
static RtAisStatic* static_find(RtAisStore*s,uint32_t mmsi,uint32_t now,bool allocate){
 RtAisStatic*victim=NULL;uint32_t oldest=0;
 for(unsigned i=0;i<RT_AIS_STATIC_CACHE;i++){
  RtAisStatic*c=&s->static_cache[i];uint32_t age=now-c->at;
  if(c->mmsi==mmsi&&age<=RT_AIS_STATIC_TTL_MS)return c;
  if(!c->mmsi||age>RT_AIS_STATIC_TTL_MS){victim=c;oldest=UINT32_MAX;}
  else if(oldest!=UINT32_MAX&&(!victim||age>oldest)){victim=c;oldest=age;}
 }
 if(!allocate||!victim)return NULL;
 memset(victim,0,sizeof *victim);victim->mmsi=mmsi;victim->at=now;return victim;
}
static uint8_t static_seen(const RtAisMessage*m){
 if(m->type==5u||m->type==19u||m->type==21u)return 3u;
 if(m->type==24u)return m->named?1u:2u;
 return 0u;
}
static void static_save(RtAisStore*s,uint32_t mmsi,uint32_t now,const char*name,
 uint8_t type,uint16_t length,uint8_t beam,uint8_t seen){
 if(!name[0]&&!type&&!length&&!beam)return;
 RtAisStatic*c=static_find(s,mmsi,now,true);if(!c)return;
 c->at=now;c->seen|=seen;
 if(name[0])memcpy(c->name,name,sizeof c->name);
 if(type)c->ship_type=type;
 if(length)c->length_m=length;
 if(beam)c->beam_m=beam;
}
static void static_restore(RtAisStore*s,RtAisRecord*a,uint32_t now){
 RtAisStatic*c=static_find(s,a->mmsi,now,false);if(!c)return;
 memcpy(a->name,c->name,sizeof a->name);a->ship_type=c->ship_type;
 a->length_m=c->length_m;a->beam_m=c->beam_m;a->static_seen=c->seen;c->mmsi=0;
}
#endif
bool rt_ais_ingest(RtAisStore*s,const RtAisMessage*m,uint32_t now){
 if(!m||!m->mmsi||m->mmsi>999999999u)return false;
 int k=-1;for(unsigned i=0;i<RT_NAV_CAP;i++)if(s->records[i].mmsi==m->mmsi){k=(int)i;break;}
 if(k<0){for(unsigned i=0;i<RT_NAV_CAP;i++)if(!s->records[i].mmsi){k=(int)i;break;}}
 bool usable=m->position&&fresh(&m->fix,now,RT_TARGET_AGE_MS);
 if(k<0){
  uint32_t oldest=0;unsigned victim=4u,victim_info=0u;
  unsigned incoming=alarm(m->mmsi)?3u:0u;
#ifdef RT_AIS_UNIFIED
  if(incoming==RT_MONITOR_NORMAL&&usable&&fresh(&s->own,now,RT_FIX_AGE_MS))
   incoming=monitor_level(&s->own,&m->fix,m->sog_valid,m->cog_valid,m->type==21||m->type==4,now);
#endif
  for(unsigned i=0;i<RT_NAV_CAP;i++){
   RtAisRecord*a=&s->records[i];if(a->emergency)continue;
   bool live=fresh(&a->fix,now,RT_TARGET_AGE_MS);
   if(!alarm(m->mmsi)&&!usable&&live)continue;
   unsigned level=0u;
#ifdef RT_AIS_UNIFIED
   if(live)level=rt_ais_monitor_class(a);
#endif
   if(level>incoming)continue;
   /* Prefer stale or positionless contacts, then lower risk, then oldest.
      Do not run geometry 48 times in the decoder's protected path. */
   unsigned rank=live?level+1u:0u;
   uint32_t age=now-a->last_rx_ms;
   /* Age precedes completeness, otherwise every newcomer evicts the sole
      unnamed contact. Completeness is only a tie-breaker. */
   unsigned info=(a->name[0]?4u:0u)+(a->ship_type!=0u)+(a->length_m!=0u)+(a->beam_m!=0u);
   if(k<0||rank<victim||(rank==victim&&(age>oldest||(age==oldest&&info<victim_info)))){
    k=(int)i;oldest=age;victim=rank;victim_info=info;
   }
  }
 }
 if(k<0){
#ifdef RT_AIS_UNIFIED
  if(!usable&&(m->type==5u||m->type==19u||m->type==24u)){
   static_save(s,m->mmsi,now,m->name,m->ship_type,m->length_m,m->beam_m,static_seen(m));
   return m->name[0]||m->ship_type||m->length_m||m->beam_m;
  }
#endif
  return false;
 }
 RtAisRecord*a=&s->records[k];bool inserted=a->mmsi!=m->mmsi;
 if(inserted){
#ifdef RT_AIS_UNIFIED
  if(a->mmsi&&!a->stationary&&!a->emergency&&now-a->last_rx_ms<=RT_AIS_STATIC_TTL_MS)
   static_save(s,a->mmsi,now,a->name,a->ship_type,a->length_m,a->beam_m,a->static_seen);
#endif
  memset(a,0,sizeof *a);a->mmsi=m->mmsi;a->emergency=alarm(m->mmsi);a->first_ms=now;
#ifdef RT_AIS_UNIFIED
  if(m->type!=21u&&m->type!=4u)static_restore(s,a,now);
#endif
 }
#ifdef RT_AIS_UNIFIED
 a->static_seen|=static_seen(m);
#endif
 /* A new radio contact does not refresh its last geographical fix. */
 a->last_rx_ms=now;
 /* Message 11 is also used by mobile stations; it is not evidence that
    an ordinary vessel is fixed. Limited base stations retain the 00 prefix. */
 if(m->type==21){
  if(!a->aton){a->length_m=0;a->beam_m=0;a->aton_type=0;}
  a->aton=a->stationary=true;a->base=false;a->virtual_aid=m->virtual_aid;
  if(m->aton_type)a->aton_type=m->aton_type;
  if(a->virtual_aid){a->length_m=0;a->beam_m=0;}
 }else if(m->type==4||(m->type==11&&m->mmsi<10000000u)){
  if(!a->aton){a->base=a->stationary=true;a->ship_type=0;a->length_m=0;a->beam_m=0;}
 }
 if(m->named&&m->name[0]){memcpy(a->name,m->name,20);a->name[20]=0;}
 /* Static parts may arrive in either order. Never refresh the fix or
    erase previously supplied data on an absent/zero field. */
 if(!a->stationary&&m->ship_type)a->ship_type=m->ship_type;
 if((!a->stationary||m->type==21)&&!a->virtual_aid){
  if(m->length_m)a->length_m=m->length_m;
  if(m->beam_m)a->beam_m=m->beam_m;
 }
 if(!m->position||!rt_fix_valid(&m->fix))return m->named||m->ship_type||m->length_m||m->beam_m||a->emergency||a->base||a->aton;
 if(!fresh(&m->fix,now,RT_TARGET_AGE_MS)||(a->fix.valid&&(int32_t)(m->fix.ms-a->fix.ms)<0))return false;
 /* CRC protects the message, not the transmitting GNSS. Reject extreme
    jumps against a recent fix, including a temporarily stale display fix.
    120 kn plus 0.1 NM tolerance is deliberately conservative; emergency
    beacons are never suppressed. A long observation gap permits reacquisition. */
 if(!a->emergency&&rt_fix_valid(&a->fix)){
  uint32_t dt=m->fix.ms-a->fix.ms;
  if(dt<=1200000u){float x,y;pos(&a->fix,&m->fix,&x,&y);float limit=.1f+dt/30000.f;
   if(x*x+y*y>limit*limit)return false;}
 }
 a->fix=m->fix;a->sog_valid=m->sog_valid;a->cog_valid=m->cog_valid;
#ifdef RT_AIS_UNIFIED
 if(inserted&&fresh(&s->own,now,RT_FIX_AGE_MS))rt_ais_monitor_refresh(s,(unsigned)k,now);
#endif
 return true;
}
static void pos(const RtFix*a,const RtFix*b,float*x,float*y){
 float d,b0;rt_nav_geometry(a,b,&d,&b0);
 float sn,cs;rt_nav_sincos(b0,&sn,&cs);*x=d*sn;*y=d*cs;
}
#ifdef RT_AIS_UNIFIED
/* RF priority is independent of page, zoom and list sorting. Project
 * both fixes to now, then test forward CPA. Distances are NM internally. */
static unsigned monitor_level(const RtFix*own,const RtFix*fix,bool sv,bool cv,bool stationary,uint32_t now){
 float x,y,ovx,ovy,tvx,tvy;pos(own,fix,&x,&y);
 bool ov=velocity(own,own->motion_valid,own->motion_valid,&ovx,&ovy);
 bool tv=velocity(fix,sv,cv,&tvx,&tvy);
 if(stationary){tv=true;tvx=tvy=0;}
 if(ov){float age=(now-own->ms)/60000.f;x-=ovx*age;y-=ovy*age;}
 if(tv){float age=(now-fix->ms)/60000.f;x+=tvx*age;y+=tvy*age;}
 const float danger2=(500.f/1852.f)*(500.f/1852.f);
 float d2=x*x+y*y;
 unsigned level=d2<=danger2?RT_MONITOR_DANGER:d2<=4.f?RT_MONITOR_NEAR:RT_MONITOR_NORMAL;
 if(ov&&tv&&level!=RT_MONITOR_DANGER){
  float vx=tvx-ovx,vy=tvy-ovy,v2=vx*vx+vy*vy;
  if(v2>1e-12f){float t=-(x*vx+y*vy)/v2;
   if(t>0.f&&t<=30.f){float cx=x+vx*t,cy=y+vy*t;if(cx*cx+cy*cy<=danger2)level=RT_MONITOR_DANGER;}
  }
 }
 return level;
}
void rt_ais_monitor_refresh(RtAisStore*s,unsigned i,uint32_t now){
 if(i>=RT_NAV_CAP)return;
 RtAisRecord*a=&s->records[i];
 if(!a->mmsi||!fresh(&a->fix,now,RT_TARGET_AGE_MS)){rt_ais_monitor_set(a,RT_MONITOR_NORMAL);return;}
 if(!fresh(&s->own,now,RT_FIX_AGE_MS))return;
 rt_ais_monitor_set(a,monitor_level(&s->own,&a->fix,a->sog_valid,a->cog_valid,a->stationary,now));
}
void rt_ais_monitor_tick(RtAisStore*s,uint32_t now){
 if(now-s->monitor_at<20u)return;
 s->monitor_at=now;
 /* At most one geometry calculation per service step; skip empty records.
    48 active records are refreshed in ~960 ms of uninterrupted service. */
 for(unsigned n=0;n<RT_NAV_CAP;n++){
  unsigned i=s->monitor_cursor;if(i>=RT_NAV_CAP)i=0;
  s->monitor_cursor=(uint8_t)((i+1u)%RT_NAV_CAP);
  if(s->records[i].mmsi){rt_ais_monitor_refresh(s,i,now);break;}
 }
}
#endif
static int rank(const RtAisRow*r){return r->flags&1?0:r->flags&2?1:r->flags&4?2:r->flags&8?3:4;}
static bool before(const RtAisRow*a,const RtAisRow*b,const RtAisStore*s,uint32_t now){
 int x=rank(a),y=rank(b);if(x!=y)return x<y;
 if(x==0&&a->first_age_ms!=b->first_age_ms)return a->first_age_ms>b->first_age_ms;
 if(x==1&&a->xing_min!=b->xing_min)return a->xing_min<b->xing_min;
 if(x==2&&a->cpa_m!=b->cpa_m)return a->cpa_m<b->cpa_m;
 if(a->distance_m!=b->distance_m)return a->distance_m<b->distance_m;
 if(a->stale!=b->stale)return !a->stale;
 if(a->stale&&x==4){
  uint32_t age=now-s->records[a->slot].last_rx_ms,other=now-s->records[b->slot].last_rx_ms;
  if(age!=other)return age<other;
 }
 return a->mmsi<b->mmsi;
}
void rt_ais_analyze_service(const RtAisStore*s,uint32_t now,RtAisPolicy policy,RtAisView*out,void (*service)(void)){
 memset(out,0,sizeof *out);memset(out->top,255,2);memset(out->leaders,255,4);
 const RtFix*own=&s->own;out->own_fix=fresh(own,now,RT_FIX_AGE_MS);
 out->own_motion=out->own_fix&&velocity(own,own->motion_valid,own->motion_valid,&out->own_vx,&out->own_vy);
 for(unsigned i=0;i<RT_NAV_CAP;i++){
  if(service)service();
  const RtAisRecord*a=&s->records[i];if(!a->mmsi)continue;
  const RtFix*t=&a->fix;bool live=fresh(t,now,RT_TARGET_AGE_MS);
  if(!live&&!a->emergency&&now-a->last_rx_ms>RT_TARGET_AGE_MS)continue;
  RtAisRow*r=&out->rows[out->count++];r->mmsi=a->mmsi;r->slot=(uint8_t)i;r->first_age_ms=now-a->first_ms;r->stale=!live;r->distance_m=UINT32_MAX;r->cpa_m=INFINITY;r->tcpa_min=INFINITY;r->xing_min=INFINITY;
  if(a->emergency)r->flags|=RT_AIS_ALARM;
  if(out->own_fix&&(live||a->emergency)&&rt_fix_valid(t)){
   r->position=true;pos(own,t,&r->x,&r->y);if(service)service();float dist=sqrtf(r->x*r->x+r->y*r->y);r->distance_m=(uint32_t)lroundf(dist*1852);
   if(dist>=1.f/1852){r->bearing_valid=true;r->bearing_cdeg=(uint16_t)((lroundf(atan2f(r->x,r->y)*18000/PI)+36000)%36000);}
  }
  if(live){r->sog_valid=a->sog_valid;r->sog_ckn=t->sog_ckn;r->motion=velocity(t,a->sog_valid,a->cog_valid,&r->vx,&r->vy);}
  if(!r->position||!live||!out->own_motion||!r->motion||policy.horizon_min<=0)continue;
  float age=(now-t->ms)/60000.f,oa=(now-own->ms)/60000.f;
  float x=r->x+r->vx*age-out->own_vx*oa,y=r->y+r->vy*age-out->own_vy*oa;
  float vx=r->vx-out->own_vx,vy=r->vy-out->own_vy,q=vx*vx+vy*vy;
  if(q>1e-12f){float tm=-(x*vx+y*vy)/q;if(tm>0&&tm<=policy.horizon_min){r->tcpa_min=tm;float cx=x+vx*tm,cy=y+vy*tm;r->cpa_m=1852*sqrtf(cx*cx+cy*cy);r->flags|=RT_AIS_CPA;}}
  float det=out->own_vx*r->vy-out->own_vy*r->vx;
  if(fabsf(det)>1e-9f){float t1=(x*r->vy-y*r->vx)/det,t2=(x*out->own_vy-y*out->own_vx)/det;
   if(t1>0&&t2>0&&t1<=policy.horizon_min&&t2<=policy.horizon_min&&fabsf(t1-t2)<=policy.cross_delta_min&&r->cpa_m<=policy.cross_cpa_m){r->xing_min=t1;r->flags|=RT_AIS_XING;}}
 }
 for(unsigned i=0;i<out->count;i++){RtAisRow*r=&out->rows[i];uint8_t*l=out->leaders;
  if((r->flags&1)&&(l[0]==255||before(r,&out->rows[l[0]],s,now)))l[0]=(uint8_t)i;
  if((r->flags&2)&&(l[1]==255||r->xing_min<out->rows[l[1]].xing_min))l[1]=(uint8_t)i;
  if((r->flags&4)&&(l[2]==255||r->cpa_m<out->rows[l[2]].cpa_m))l[2]=(uint8_t)i;
  if(!r->stale&&r->position&&!(r->flags&1)&&(l[3]==255||r->distance_m<out->rows[l[3]].distance_m))l[3]=(uint8_t)i;
 }
 for(unsigned i=0;i<out->count;i++){if(service&&!(i&7u))service();RtAisRow*r=&out->rows[i];if(i==out->leaders[3])r->flags|=RT_AIS_NEAR;
  unsigned j=i;while(j&&before(r,&out->rows[out->order[j-1]],s,now)){out->order[j]=out->order[j-1];j--;}out->order[j]=(uint8_t)i;
 }
 for(unsigned i=0;i<2&&i<out->count;i++)out->top[i]=out->order[i];
}
void rt_ais_analyze(const RtAisStore*s,uint32_t now,RtAisPolicy policy,RtAisView*out){
 rt_ais_analyze_service(s,now,policy,out,0);
}
float rt_ais_exit(float x,float y,float vx,float vy,float r){
 float a=vx*vx+vy*vy,b=x*vx+y*vy,c=r*r-x*x-y*y;
 if(!isfinite(a)||!isfinite(b)||!isfinite(c)||r<=0||a<=0||c<0)return INFINITY;
 return fmaxf(0,(sqrtf(fmaxf(0,b*b+a*c))-b)/a);
}
float rt_ais_horizon(const RtAisView*v,float r){
 if(!v->own_fix||r<=0)return NAN;
 float t=v->own_motion?rt_ais_exit(0,0,v->own_vx,v->own_vy,r):INFINITY;
 for(unsigned i=0;i<v->count;i++){const RtAisRow*a=&v->rows[i];if(!a->position||!a->motion||a->stale)continue;
  bool limit=i==v->leaders[0]||i==v->leaders[1]||i==v->leaders[2]||((a->flags&(RT_AIS_ALARM|RT_AIS_XING|RT_AIS_CPA))&&(i==v->top[0]||i==v->top[1]));
  if(limit)t=fminf(t,rt_ais_exit(a->x,a->y,a->vx,a->vy,r));
 }
 if(!isfinite(t))return NAN;
 return t>=5?floorf(t/5)*5:t>=1?floorf(t):floorf(t*60)/60;
}
/* Shared speed scale, independent of the positions/CPA and AUTO choice.
 * Maximum vector = 18 pixels (two 9-pixel target markers). */
float rt_ais_vector_time(const RtAisView*v,float r,unsigned pixels){
 if(!v->own_fix||r<=0||!pixels)return NAN;
 float vmax=v->own_motion?sqrtf(v->own_vx*v->own_vx+v->own_vy*v->own_vy):0;
 for(unsigned i=0;i<v->count;i++){
  const RtAisRow*a=&v->rows[i];
  if(a->position&&!a->stale&&a->motion&&a->x*a->x+a->y*a->y<=r*r)
   vmax=fmaxf(vmax,sqrtf(a->vx*a->vx+a->vy*a->vy));
 }
 if(vmax<=0)return NAN;
 float t=fminf(995.f,18.f*r/(pixels*vmax));
 return t>=5?floorf(t/5)*5:t>=1?floorf(t):floorf(t*60)/60;
}
bool rt_ais_clip(float r,float*x,float*y,float*ex,float*ey){
 float dx=*ex-*x,dy=*ey-*y,a=dx*dx+dy*dy,b=*x*dx+*y*dy,c=(*x)*(*x)+(*y)*(*y)-r*r;
 if(r<=0)return false;
 if(a==0)return c<=0;
 float d=b*b-a*c;if(d<0)return false;
 float lo=fmaxf(0,(-b-sqrtf(d))/a),hi=fminf(1,(-b+sqrtf(d))/a);
 if(lo>hi)return false;
 *ex=*x+hi*dx;*ey=*y+hi*dy;*x+=lo*dx;*y+=lo*dy;return true;
}


/* The display range does not filter the analyzer or its CPA/TCPA results.
 * Use squared physical distances for the 94% zoom-out and 84% zoom-in
 * thresholds; the latter avoids jitter near a scale boundary. */
float rt_ais_range_nm(unsigned i){
 static const float nm[RT_AIS_RANGE_COUNT]={.25f,.5f,1,2,3,4,5,10,20};
 return i>=10&&i<=19?40.f*(1u<<(i-10)):nm[i<RT_AIS_RANGE_COUNT?i:RT_AIS_RANGE_DEFAULT];
}
unsigned rt_ais_range_update(RtAisRange*r,unsigned selected,const RtAisView*v,uint32_t now,bool*outside){
 if(r->effective==RT_AIS_RANGE_AUTO||r->effective>19)r->effective=RT_AIS_RANGE_DEFAULT;
 float far2=0;bool have=false;
 if(v->own_fix)for(unsigned i=0;i<v->count;i++){
  const RtAisRow*a=&v->rows[i];
  if(a->stale||!a->position)continue;
  float d=a->x*a->x+a->y*a->y;
  if(isfinite(d)){have=true;if(d>far2)far2=d;}
 }
 if(selected<RT_AIS_RANGE_COUNT){r->effective=(uint8_t)selected;r->down_to=RT_AIS_RANGE_AUTO;}
 else if(!have)r->down_to=RT_AIS_RANGE_AUTO;
 else{
  unsigned up=0,down=0;
  while(up<19){float b=rt_ais_range_nm(up)*.90f;if(far2<=b*b)break;up=up==8?10:up+1;}
  while(down<19){float b=rt_ais_range_nm(down)*.84f;if(far2<=b*b)break;down=down==8?10:down+1;}
  if(up>r->effective){r->effective=(uint8_t)up;r->down_to=RT_AIS_RANGE_AUTO;}
  else if(down<r->effective){
   if(r->down_to!=down){r->down_to=(uint8_t)down;r->down_since=now;}
   else if(now-r->down_since>=10000u){r->effective=(uint8_t)down;r->down_to=RT_AIS_RANGE_AUTO;}
  }else r->down_to=RT_AIS_RANGE_AUTO;
 }
 float radius=rt_ais_range_nm(r->effective);
 if(outside)*outside=have&&far2>radius*radius;
 return r->effective;
}


/* Returns count when an existing selection disappeared, never a different MMSI. */
unsigned rt_ais_find_selection(const RtAisView *v,uint32_t mmsi,unsigned fallback){
 if(mmsi){for(unsigned i=0;i<v->count;i++)if(v->rows[v->order[i]].mmsi==mmsi)return i;return v->count;}
 return fallback<v->count?fallback:v->count?v->count-1u:0;
}
