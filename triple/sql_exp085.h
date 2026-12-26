#ifndef TR_SQL_EXP085_H
#define TR_SQL_EXP085_H
#include "sql_exp082.h"
#include "sql_cal.h"
/* Costs in tenths of a register unit; RSSI and VOICE are not inputs. */
static inline unsigned tr085_limit(unsigned level){
 static const uint8_t limits[]={64,48,36,30,25,21,17,13,10};
 return 10u*limits[level<1?0:level>9?8:level-1];
}
static inline unsigned tr085_fast(unsigned level){
 static const uint8_t limits[]={48,36,24,22,18,15,12,9,7};
 return 10u*limits[level<1?0:level>9?8:level-1];
}
static inline unsigned tr085_raw(unsigned n,unsigned g){return 10u*n+4u*g;}
static inline unsigned tr085_hold(unsigned level){return tr085_limit(level)*5u/4u+40u;}
static inline unsigned tr085_limit_cal(unsigned level,const TrSqlCal *c){return (tr085_limit(level)*c->base+18u)/36u;}
static inline unsigned tr085_fast_cal(unsigned level,const TrSqlCal *c){unsigned v=(tr085_fast(level)*c->fast+12u)/24u,l=tr085_limit_cal(level,c);return v>l?l:v;}
static inline unsigned tr085_hold_cal(unsigned level,const TrSqlCal *c){return tr085_limit_cal(level,c)*c->hold_pct/100u+10u*c->hold_add;}
static inline unsigned tr085_raw_cal(unsigned n,unsigned g,const TrSqlCal *c){return 10u*n+(g*c->gain_g+1u)/2u;}
static inline unsigned tr085_quantile(uint8_t *a,unsigned n,unsigned p){
 for(unsigned i=1;i<n;i++){uint8_t v=a[i];unsigned j=i;while(j&&a[j-1]>v){a[j]=a[j-1];j--;}a[j]=v;}
 unsigned k=(n-1u)*p;return (a[k/100u]*(100u-k%100u)+a[(k+99u)/100u]*(k%100u)+50u)/100u;
}
typedef struct {uint8_t n[8],g[8],af[8],count,af_count,next,af_next;} Tr085Window;
static inline void tr085_add(Tr085Window *w,unsigned n,unsigned g,bool af_valid,unsigned af){
 w->n[w->next]=n;w->g[w->next]=g;w->next=(w->next+1u)%8u;if(w->count<8)w->count++;
 if(af_valid){w->af[w->af_next]=af;w->af_next=(w->af_next+1u)%8u;if(w->af_count<8)w->af_count++;}
}
static inline unsigned tr085_cost_cal(const Tr085Window *w,const TrSqlCal *c){
 uint8_t n[8],g[8];unsigned k=w->count;if(!k)return 65535;
 memcpy(n,w->n,k);memcpy(g,w->g,k);
 unsigned nm=tr085_quantile(n,k,50),gm=tr085_quantile(g,k,50);
 return 10u*nm+(gm*c->gain_g+c->stab_n*(tr085_quantile(n,k,90)-tr085_quantile(n,k,10))+c->stab_g*(tr085_quantile(g,k,90)-tr085_quantile(g,k,10))+1u)/2u;
}
typedef struct {uint32_t time[10];uint8_t af[10],used,next;} Tr085AF;
static inline unsigned tr085_bonus_cal(const Tr085AF *a,uint32_t us,const TrSqlCal *c){
 uint8_t v[10];unsigned n=0;
 for(unsigned i=0;i<a->used;i++)if(us-a->time[i]<=(uint32_t)c->af_time_50ms*50000u)v[n++]=a->af[i];
 if(n<3)return 0;
 unsigned d=tr085_quantile(v,n,90)-tr085_quantile(v,n,10);
 return d<=c->af_min?0:d>=c->af_min+30u?10u*c->af_bonus:(10u*c->af_bonus*(d-c->af_min))/30u;
}
static inline void tr085_af_add(Tr085AF *a,const Tr085Window *w,uint32_t us){
 if(!w->af_count)return;
 uint8_t v[8];memcpy(v,w->af,w->af_count);
 a->af[a->next]=tr085_quantile(v,w->af_count,50);a->time[a->next]=us;
 a->next=(a->next+1u)%10u;if(a->used<10)a->used++;
}
static inline bool tr085_sample_cal(TrSql082 *s,unsigned level,unsigned n,unsigned g,uint32_t us,const TrSqlCal *c){
 s->peak_time=us;
 bool fail=tr085_raw_cal(n,g,c)>tr085_hold_cal(level,c);
 bool severe=tr085_raw_cal(n,g,c)>tr085_hold_cal(level,c)+200u;
 if(fail){if(!s->bad)s->bad_since=us;s->bad=true;s->good=false;}
 else{if(!s->good)s->good_since=us;s->good=true;s->bad=false;}
 if(!s->muted&&s->bad&&us-s->bad_since>=(severe?1000u:1000u*c->mute_ms)){s->muted=true;s->mute_since=us;s->good=false;}
 if(s->muted&&s->good&&us-s->good_since>=1000u*c->unmute_ms){s->muted=false;s->bad=false;}
 return !s->muted;
}
static inline unsigned tr085_cost(const Tr085Window *w){const TrSqlCal c=TR_SQL_CAL_DEFAULT;return tr085_cost_cal(w,&c);}
static inline unsigned tr085_bonus(const Tr085AF *a,uint32_t us){const TrSqlCal c=TR_SQL_CAL_DEFAULT;return tr085_bonus_cal(a,us,&c);}
static inline bool tr085_sample(TrSql082 *s,unsigned level,unsigned n,unsigned g,uint32_t us){const TrSqlCal c=TR_SQL_CAL_DEFAULT;return tr085_sample_cal(s,level,n,g,us,&c);}
#endif
