#include "environment.h"
void tr_features(const TrWindow *w,uint32_t f[TR_FEATURES]){
 unsigned n=w->count?w->count:1;
 f[0]=w->voice_sum/n; f[1]=w->count>1?w->voice_delta/(n-1):0;
 f[2]=w->count?w->voice_max-w->voice_min:0; f[3]=w->noise_sum/n; f[4]=w->glitch_sum/n;
}
void tr_env_update(TrEnvironment *e,const uint32_t f[TR_FEATURES]){
 for(unsigned i=0;i<TR_FEATURES;i++){
 uint32_t x=f[i]*256u;
 if(!e->count){e->mean[i]=x;e->dev[i]=256;continue;}
 uint32_t d=x>e->mean[i]?x-e->mean[i]:e->mean[i]-x;
 e->mean[i]=(e->mean[i]*31u+x)/32u;
 e->dev[i]=(e->dev[i]*31u+d)/32u;
 }
 if(e->count<UINT32_MAX)e->count++;
}
unsigned tr_env_excess(const TrEnvironment *e,unsigned i,uint32_t v){
 if(!e->count||i>=TR_FEATURES)return 0;
 uint32_t x=v*256u,m=e->mean[i]; if(x<=m)return 0;
 uint32_t z=(x-m)*8u/(e->dev[i]+256u);return z>100?100:z;
}
