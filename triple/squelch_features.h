#ifndef TR_SQUELCH_FEATURES_H
#define TR_SQUELCH_FEATURES_H
#include "squelch_model.h"
#include "probe.h"
#include <math.h>
#include <string.h>
typedef struct {float r,n,g,v;} TrNormSample;
typedef struct {float r,n,k;bool valid;} TrModelBackground;
static inline TrNormSample tr_normalize(TrProbeSample p,const uint16_t gain[4],const int16_t offset[4]){
 float a[4]={p.rssi,p.noise,p.glitch,p.voice};
 for(unsigned i=0;i<4;i++)a[i]=a[i]*gain[i]/100.f+offset[i];
 return (TrNormSample){a[0],a[1],a[2],a[3]};
}
static inline float tr_percentile(float *a,unsigned n,float q){
 for(unsigned i=1;i<n;i++){float x=a[i];unsigned j=i;while(j&&a[j-1]>x){a[j]=a[j-1];j--;}a[j]=x;}
 float x=q*(n-1);unsigned j=(unsigned)x;return a[j]+(j+1<n?(x-j)*(a[j+1]-a[j]):0);
}
/* Scratch is caller-owned; n <= 101. Background supplied by quiet reference layer. */
static inline bool tr_model_features(const TrNormSample *p,unsigned n,const TrModelBackground *bg,float scratch[101],TrFastFeatures *f){
 if(!n||n>101||!bg->valid)return false;
 float m[4],c=0,d=0;
 for(unsigned j=0;j<4;j++){
  for(unsigned i=0;i<n;i++)scratch[i]=j==0?p[i].r:j==1?p[i].n:j==2?p[i].g:p[i].v;
  m[j]=tr_percentile(scratch,n,.5f);
  if(j==0||j==3){float lo=tr_percentile(scratch,n,.2f),hi=tr_percentile(scratch,n,.8f);if(j==0)d=hi-lo;else c=hi-lo;}
 }
 *f=(TrFastFeatures){m[0]-bg->r,10.f*log10f(fmaxf(bg->n,1.f)/fmaxf(m[1],1.f)),m[2],m[3],m[3]/fmaxf(m[1],100.f),c/fmaxf(m[3],100.f),d};
 return true;
}
#endif
