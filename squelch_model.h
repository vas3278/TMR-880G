#ifndef TR_SQUELCH_MODEL_H
#define TR_SQUELCH_MODEL_H
#include <stdbool.h>
#include <stdint.h>
/* Inputs must be calibrated model-domain features, not BK4819 register codes.
 * Pure decision core; caller owns per-slot state and feature extraction. */
typedef struct {float r,n,g,v,a,c,d;} TrFastFeatures;
typedef struct {float mean[15],scale[15],coef[15],intercept;} TrSlowModel;
typedef struct {float accumulator;} TrSlowState;
static inline unsigned tr_model_k(unsigned sql){return sql<=9?3u*sql:0u;}
static inline bool tr_fast_model(TrFastFeatures f,unsigned sql){
 if(!sql||sql>9)return false;
 unsigned k=tr_model_k(sql);
 return f.r>=.5f&&f.n>=.2f&&f.g>=0&&f.g<=.10f&&
 f.r+2*f.n-20*f.g>=2+1.2f*k&&f.v>=250&&f.a>=.25f&&
 f.c>=.35f&&f.d>=0&&f.d<=2&&f.c>=(.25f+f.d)*(.45f+.035f*k);
}
/* decay = exp(-elapsed_seconds/0.15), supplied by timestamped feature layer. */
static inline bool tr_slow_model(TrSlowState *s,const TrSlowModel *m,
 const float f[15],TrFastFeatures rf,unsigned sql,bool fast,float decay){
 if(fast||!sql||sql>9||!(decay>=0&&decay<=1)){s->accumulator=0;return false;}
 float z=m->intercept;
 for(unsigned i=0;i<15;i++){if(!(m->scale[i]>0)){s->accumulator=0;return false;}z+=m->coef[i]*(f[i]-m->mean[i])/m->scale[i];}
 if(z>4)z=4;
 if(z< -4)z=-4;
 unsigned k=tr_model_k(sql);
 float e=(rf.r>=.3f&&rf.g>=0&&rf.g<=.12f)?z-.08f*k:-4;
 float a=decay*s->accumulator+e;
 s->accumulator=a>0?a:0;
 return e>0&&s->accumulator>=2+.15f*k;
}
#endif
