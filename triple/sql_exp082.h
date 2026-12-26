#ifndef TR_SQL_EXP082_H
#define TR_SQL_EXP082_H
#include <stdint.h>
#include <stdbool.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
typedef struct {
 int8_t evidence[16], score;
 uint8_t used,hits;
 bool valid,active,muted,bad,good,copied;
 int prev,pr;
 uint32_t last,until,bad_since,good_since,mute_since,peak_time;
 float peak;
} TrSql082;
static inline float tr082_limit(unsigned sql){return 72.f-30.f*((float)(sql?sql-1:0))/8.f;}
/* A positive margin qualifies the RF window at this VRS's own SQL.
 * Share it between admission and sustained reception. The configured
 * hang time provides temporal hysteresis, not a different SQL threshold. */
static inline float tr082_margin(unsigned sql,float r,float n,float g){
 return tr082_limit(sql)+fminf(15.f,fmaxf(0.f,(117.f-r)*1.25f))-n-.4f*(g-25.f);
}
static inline bool tr082_syl(TrSql082 *s,int af,int r,int range,uint32_t us){
 if(!s->valid||us-s->last>700000u||abs(r-s->pr)>4){s->hits=0;s->until=0;}
 else if(abs(af-s->prev)>=5||range>=5){
  if((int32_t)(us-s->until)>=0&&s->hits>=2)s->hits=0;
  if(s->hits<2)s->hits++;
  if(s->hits>=2)s->until=us+100000u;
 }
 s->valid=true;s->prev=af;s->pr=r;s->last=us;
 return s->hits>=2&&(int32_t)(s->until-us)>0;
}
/* One synthetic window per interruption; never refresh AF confirmation. */
static inline void tr082_copy_window(TrSql082 *s,unsigned depth){
 if(!s->used||s->copied)return;
 if(depth<4)depth=4;
 if(depth>16)depth=16;
 int8_t last=s->evidence[s->used-1];
 if(s->used>=depth){memmove(s->evidence,s->evidence+s->used-depth+1,depth-1);s->used=(uint8_t)(depth-1);}
 s->evidence[s->used++]=last;
 s->copied=true;
}
static inline bool tr082_open(TrSql082 *s,unsigned sql,unsigned depth,bool syl,float r,float n,float g,int af,int da,int dv,uint32_t us,int *acc_out,bool *activity){
 float d=tr082_margin(sql,r,n,g);
 int b=d< -4?-4:d<0?-2:d<2?1:d<5?2:4;
 *activity=false;
 if(syl){
  b+=(da>=5?3:da<=1?-4:0)+(dv>=3?1:0);
  if(d>=0&&r>=105){*activity=tr082_syl(s,af,(int)r,da,us);if(*activity)b++;}
  else {s->valid=false;s->hits=0;s->until=0;}
 }
 if(depth<4)depth=4;
 if(depth>16)depth=16;
 if(s->used>=depth){memmove(s->evidence,s->evidence+s->used-depth+1,depth-1);s->used=(uint8_t)(depth-1);}
 s->evidence[s->used++]=(int8_t)b;
 s->copied=false;
 int acc=0;for(unsigned j=0;j<s->used;j++){acc+=s->evidence[j];if(acc<0)acc=0;}
 *acc_out=acc;
 float floor=117.f-12.f*fminf(1.f,fmaxf(0.f,(acc-5)/8.f));
 return d>=0&&acc>=5&&r>=floor;
}
static inline void tr082_start(TrSql082 *s,float r,uint32_t us){
 s->active=true;s->score=8;s->peak=r;s->peak_time=us;s->bad=s->good=s->muted=false;
}
static inline bool tr082_hold_window(TrSql082 *s,bool syl,int da,int dv){
 if(!syl)return true;
 int score=s->score+(da>=5?3:da<=1?-4:0)+(dv>=3?1:0);
 s->score=score>12?12:score< -12?-12:score;
 return s->score> -12;
}
/* Returns false after a sustained loss. Muting is independent of channel release. */
static inline bool tr082_sample(TrSql082 *s,unsigned sql,unsigned r,unsigned n,unsigned g,uint32_t us){
 float dt=(us-s->peak_time)*.000025f;s->peak_time=us;
 s->peak=fmaxf(r,s->peak-dt);
 bool lost=r<103||r<s->peak-12;
 bool fail=lost||(n+.4f*((float)g-25)>tr082_limit(sql)+4&&g>85);
 if(fail){if(!s->bad)s->bad_since=us;s->bad=true;s->good=false;}
 else {if(!s->good)s->good_since=us;s->good=true;s->bad=false;}
 if(!s->muted&&s->bad&&us-s->bad_since>=(lost?1000u:11000u)){s->muted=true;s->mute_since=us;s->good=false;}
 if(s->muted&&s->good&&us-s->good_since>=2000u){s->muted=false;s->bad=false;}
 return !s->muted||us-s->mute_since<20000u;
}
#endif

