#include "detector.h"
#include <string.h>
void tr_detector_reset(TrDetector *d,uint32_t hz){memset(d,0,sizeof *d);tr_window_reset(&d->history,hz);}
static unsigned cap(unsigned x){return x>100?100:x;}
bool tr_detector_push(TrDetector *d,const TrWindow *w,bool quiet){
 if(!w->hz||w->count<2)return false;
 if(d->history.hz!=w->hz)tr_detector_reset(d,w->hz);
 if(d->valid&&(! (w->end-d->last) || w->end-d->last>UINT32_MAX/2))return false;
 if(!tr_window_push(&d->history,w))return false;
 uint32_t f[TR_FEATURES];tr_features(w,f);
 /* Provisional raw-register gates: not calibrated on hardware. */
 unsigned raw_delta=cap(f[1]),raw_span=cap(f[2]/2u);
 unsigned raw=(raw_delta+raw_span)/2u;
 bool candidate=f[1]<=2u && f[2]<=4u;
 if(d->valid && w->end-d->last>250000u)d->quiet_run=0;
 if(candidate){if(d->quiet_run<8)d->quiet_run++;}else d->quiet_run=0;
 bool learn=quiet || (d->quiet_run>=8 && raw<=2u);
 /* Evaluate against the previous background, not the current observation. */
 unsigned a=tr_env_excess(&d->env,0,f[0]),b=tr_env_excess(&d->env,1,f[1]),c=tr_env_excess(&d->env,2,f[2]);
 unsigned penalty=(tr_env_excess(&d->env,3,f[3])+tr_env_excess(&d->env,4,f[4]))/4;
 unsigned sum=0,weight=0,variation=0;uint32_t prev=f[0];
 for(unsigned i=0;i<d->history.count;i++){
 TrWindow item;tr_window_get(&d->history,(d->history.next+TR_WINDOW_DEPTH-1-i)%TR_WINDOW_DEPTH,&item);const TrWindow *p=&item;
 uint32_t age=w->end-p->end;if(age>TR_WINDOW_AGE_US)break;
 uint32_t g[TR_FEATURES];tr_features(p,g);unsigned wt=1+(TR_WINDOW_AGE_US-age)/250000u;
 unsigned evidence=(tr_env_excess(&d->env,1,g[1])+tr_env_excess(&d->env,2,g[2]))/2;
 sum+=wt*evidence;weight+=wt;
 if(i&&age<=500000u){uint32_t diff=prev>g[0]?prev-g[0]:g[0]-prev;unsigned v=cap(diff*8u/(1+d->env.dev[0]/256u));if(v>variation)variation=v;}prev=g[0];
 }
 unsigned hist=weight?sum/weight:0;
 unsigned x=(2*a+3*b+2*c+hist)/8, y=(a+2*b+2*c+2*hist+variation)/8;
 /* Current modulation is required; old evidence cannot open a silent channel. */
 if(!d->env.count){x=raw;y=(raw+raw_delta)/2u;}
 else if(raw>=15u){ /* retain an absolute modulation path even after adaptation */
  if(x<raw)x=raw;
  unsigned fallback=(raw+raw_delta)/2u;if(y<fallback)y=fallback;
 }
 if(quiet||candidate||(!raw&&!b&&!c))x=y=0;
 if(learn)tr_env_update(&d->env,f);
 d->auto_score=x>penalty?x-penalty:0;d->syl_score=y>penalty?y-penalty:0;d->last=w->end;d->valid=true;return true;
}
bool tr_detector_open(const TrDetector *d,bool syl,unsigned level,uint32_t now){
 if(!d->valid||now-d->last>250000u||level>9)return false;
 return (syl?d->syl_score:d->auto_score)>=20+8*level;
}
