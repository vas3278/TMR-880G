#include "navigation.h"
#include <math.h>
#include <string.h>
#define PI 3.14159265358979323846f
#define RAD_E7 (PI/1800000000.f)
/* Range reduction split into exactly representable high part and small
 * remainder. Polynomial error on [-pi/4,pi/4] is below float rounding.
 * No general large-angle libm reduction; all callers have bounded angles. */
void __attribute__((noinline,noclone)) rt_nav_sincos(float rad,float*s,float*c){
 int q=(int)(rad*0.63661977236758134f+(rad<0?-0.5f:0.5f));
 float x=(rad-q*1.5703125f)-q*0.0004838267948966192f;
 float z=x*x;
 float sn=0,cs=0;unsigned odd=(unsigned)q&1u;
 if((s&&!odd)||(c&&odd))
  sn=x+x*z*(-0.1666666666666667f+z*(0.00833333333333333f+z*(-0.0001984126984126984f+z*0.00000275573192239859f)));
 if((s&&odd)||(c&&!odd))
  cs=1.f+z*(-0.5f+z*(0.04166666666666667f+z*(-0.001388888888888889f+z*(0.0000248015873015873f-z*0.000000275573192239859f))));
 if(s){float v=odd?cs:sn;*s=((unsigned)q&2u)?-v:v;}
 if(c){float v=odd?sn:cs;*c=((unsigned)(q+1)&2u)?-v:v;}
}
static bool fresh(const RtFix *f,uint32_t now,uint32_t limit){return rt_fix_valid(f)&&(uint32_t)(now-f->ms)<=limit;}
bool rt_fix_valid(const RtFix *f){return f&&f->valid&&f->lat_e7>=-900000000&&f->lat_e7<=900000000&&f->lon_e7>=-1800000000&&f->lon_e7<=1800000000;}
static bool moving(const RtFix *f){return f->motion_valid&&f->cog_cdeg<36000&&f->sog_ckn>=100&&f->sog_ckn<=10220;}
static bool emergency(RtTargetKind k){return k!=RT_TARGET_SHIP;}
static RtTargetKind kind_for(uint32_t id){unsigned p=id/1000000u;return p==970?RT_TARGET_SART:p==972?RT_TARGET_MOB:p==974?RT_TARGET_EPIRB:RT_TARGET_SHIP;}
static int find(const RtNav*n,uint32_t id){for(unsigned i=0;i<n->count;i++)if(n->targets[i].mmsi==id)return (int)i;return -1;}
void rt_nav_init(RtNav*n){memset(n,0,sizeof *n);}
bool rt_nav_own(RtNav*n,const RtFix*f){if(!f)return false;if(n->own.valid&&(int32_t)(f->ms-n->own.ms)<0)return false;n->own=*f;n->own.valid=rt_fix_valid(f);return n->own.valid;}
static bool selected_emergency(const RtNav*n){int i=find(n,n->selected);return n->search==RT_SEARCH_AIS&&i>=0&&emergency(n->targets[i].kind);}
bool rt_nav_ingest(RtNav*n,const RtTarget*t,uint32_t now){
 if(!t||!t->mmsi||t->mmsi>999999999u||!fresh(&t->fix,now,RT_TARGET_AGE_MS))return false;
 RtTarget v=*t;v.kind=kind_for(v.mmsi);v.name[20]=0;
 int i=find(n,v.mmsi);bool new_alarm=i<0||!fresh(&n->targets[i].fix,now,RT_TARGET_AGE_MS);
 if(i>=0&&(int32_t)(v.fix.ms-n->targets[i].fix.ms)<0)return false;
 if(i<0){
  if(n->count<RT_NAV_CAP)i=n->count++;
  else{uint32_t oldest=0;for(unsigned j=0;j<n->count;j++){
    RtTarget *a=&n->targets[j];if(n->search==RT_SEARCH_AIS&&a->mmsi==n->selected)continue;
    if(emergency(a->kind)&&fresh(&a->fix,now,RT_TARGET_AGE_MS))continue;
    uint32_t age=now-a->fix.ms;if(i<0||age>oldest){i=(int)j;oldest=age;}
   }if(i<0)return false;
  }
 }
 if(!v.name[0]&&n->targets[i].mmsi==v.mmsi)memcpy(v.name,n->targets[i].name,sizeof v.name);
 n->targets[i]=v;
 if(emergency(v.kind)&&new_alarm){n->alarm=true;n->alarm_mmsi=v.mmsi;if(!selected_emergency(n)){n->search=RT_SEARCH_AIS;n->selected=v.mmsi;}}
 return true;
}
bool rt_nav_mark(RtNav*n,uint32_t now){if(!fresh(&n->own,now,RT_FIX_AGE_MS)||selected_emergency(n))return false;n->point=n->own;n->search=RT_SEARCH_POINT;n->selected=0;return true;}
bool rt_nav_select(RtNav*n,uint32_t id,uint32_t now){int i=find(n,id);if(i<0||!fresh(&n->targets[i].fix,now,RT_TARGET_AGE_MS))return false;if(selected_emergency(n)&&!emergency(n->targets[i].kind))return false;n->search=RT_SEARCH_AIS;n->selected=id;return true;}
void rt_nav_ack(RtNav*n){n->alarm=false;}
bool rt_nav_clear_search(RtNav*n){if(n->alarm)return false;n->search=RT_SEARCH_NONE;n->selected=0;return true;}
/* Coordinates stay in E7 integers until differences and longitude wrapping
 * are complete. Fold sine arguments before conversion, including near poles.
 * The complementary haversine avoids cancellation near antipodal points. */
static float sin_e7(int32_t v){
 if(v>900000000)v=1800000000-v;
 else if(v<-900000000)v=-1800000000-v;
 return rt_nav_sin(v*RAD_E7);
}
void __attribute__((noinline)) rt_nav_geometry(const RtFix*a,const RtFix*b,float *distance,float *bearing){
 int32_t dp=b->lat_e7-a->lat_e7,sp=b->lat_e7+a->lat_e7;
 int64_t delta=(int64_t)b->lon_e7-a->lon_e7;
 if(delta>1800000000LL)delta-=3600000000LL;
 else if(delta<-1800000000LL)delta+=3600000000LL;
 int32_t dl=(int32_t)delta,ad=dl<0?-dl:dl;
 float ca=rt_nav_sin((900000000-(a->lat_e7<0?-a->lat_e7:a->lat_e7))*RAD_E7);
 float cb=rt_nav_sin((900000000-(b->lat_e7<0?-b->lat_e7:b->lat_e7))*RAD_E7);
 float sa=sin_e7(a->lat_e7),j=rt_nav_sin(ad*(RAD_E7*.5f)),jc=rt_nav_sin((1800000000-ad)*(RAD_E7*.5f));
 float h=rt_nav_sin(dp*(RAD_E7*.5f)),hc=rt_nav_sin(sp*(RAD_E7*.5f));
 h=h*h+ca*cb*j*j;hc=hc*hc+ca*cb*jc*jc;
 *distance=(2.f*6371008.8f/1852.f)*atan2f(sqrtf(h),sqrtf(hc));
 /* Equivalent bearing formula, without subtracting nearly equal products
    at short ranges or close to the antipode. */
 float y=2.f*j*jc*cb;if(dl<0)y=-y;
 float x=ad<=900000000?sin_e7(dp)+2.f*sa*cb*j*j:sin_e7(sp)-2.f*sa*cb*jc*jc;
 *bearing=atan2f(y,x);
}
static uint16_t angle(float rad){long a=lroundf(rad*18000.f/PI);return (uint16_t)((a%36000+36000)%36000);}
bool rt_nav_fix_solution(const RtFix*own,const RtFix*t,bool point,uint32_t now,RtSolution*out){
 memset(out,0,sizeof *out);
 if(!fresh(own,now,RT_FIX_AGE_MS)||!rt_fix_valid(t)||(!point&&!fresh(t,now,RT_TARGET_AGE_MS)))return false;
 float dist,brg;rt_nav_geometry(own,t,&dist,&brg);dist*=1852.f;out->distance_m=(uint32_t)lroundf(dist);out->bearing_cdeg=angle(brg);out->age_ms=now-t->ms;out->valid=true;
 if(dist>=1&&moving(own)){int a=(int)out->bearing_cdeg-own->cog_cdeg;out->relative_cdeg=(int16_t)((a+54000)%36000-18000);out->relative_valid=true;}
 if(dist>=1&&own->motion_valid&&own->cog_cdeg<36000&&own->sog_ckn<=10220&&(point||(t->motion_valid&&t->cog_cdeg<36000&&t->sog_ckn<=10220))){
  float own_speed=own->sog_ckn*0.514444f*rt_nav_cos(own->cog_cdeg*PI/18000-brg);
  float other=point?0:t->sog_ckn*0.514444f*rt_nav_cos(t->cog_cdeg*PI/18000-brg);
  out->closing_cms=(int16_t)lroundf(own_speed-other);out->radial_valid=true;
 }return true;
}
bool rt_nav_solution(const RtNav*n,uint32_t now,RtSolution*out){
 const RtFix*t=0;
 if(n->search==RT_SEARCH_POINT)t=&n->point;
 else if(n->search==RT_SEARCH_AIS){int i=find(n,n->selected);if(i>=0)t=&n->targets[i].fix;}
 return rt_nav_fix_solution(&n->own,t,n->search==RT_SEARCH_POINT,now,out);
}
unsigned rt_nav_rank(const RtNav*n,uint32_t now,uint8_t out[RT_NAV_CAP]){
 if(!fresh(&n->own,now,RT_FIX_AGE_MS))return 0;
 float dist[RT_NAV_CAP];unsigned count=0;
 for(unsigned i=0;i<n->count;i++)if(fresh(&n->targets[i].fix,now,RT_TARGET_AGE_MS)){
  float d,b;rt_nav_geometry(&n->own,&n->targets[i].fix,&d,&b);dist[i]=d;
  unsigned j=count;while(j&&dist[out[j-1]]>d){out[j]=out[j-1];j--;}out[j]=(uint8_t)i;count++;
 }return count;
}
