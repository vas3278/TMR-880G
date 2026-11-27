#ifndef TR_SQUELCH_SLOW7_H
#define TR_SQUELCH_SLOW7_H
#include "squelch_features.h"
typedef struct {float a,b,aa,bb,ab;} TrMoments;
typedef struct {bool valid;float u,r,n,g,du,short_u,long_u,abs_du,abs_dr,flip;TrMoments corr[3];TrSlowState decision;} TrSlow7;
static inline float tr_ema(float old,float x,float alpha){return old+alpha*(x-old);}
static inline float tr_corr(TrMoments *m,float a,float b,float k){
 m->a=tr_ema(m->a,a,k);m->b=tr_ema(m->b,b,k);m->aa=tr_ema(m->aa,a*a,k);m->bb=tr_ema(m->bb,b*b,k);m->ab=tr_ema(m->ab,a*b,k);
 return fabsf(m->ab-m->a*m->b)/sqrtf(fmaxf((m->aa-m->a*m->a)*(m->bb-m->b*m->b),1e-8f));
}
static inline void tr_slow7_reset(TrSlow7 *s){memset(s,0,sizeof *s);}
static inline void tr_slow7_features(TrSlow7 *s,TrFastFeatures f,float noise,float k,float dt,float out[15]){
 float u=log1pf(sqrtf(fmaxf(0,f.v*f.v-k*noise*noise))/100.f);
 if(!s->valid){s->valid=true;s->u=u;s->r=f.r;s->n=f.n;s->g=f.g;s->short_u=s->long_u=u;}
 float du=u-s->u,dr=f.r-s->r,dn=f.n-s->n,dg=f.g-s->g;
 float a=1-expf(-dt/.25f),b=1-expf(-dt/.3f);
 s->short_u=tr_ema(s->short_u,u,1-expf(-dt/.04f));s->long_u=tr_ema(s->long_u,u,1-expf(-dt/.2f));
 s->abs_du=tr_ema(s->abs_du,fabsf(du),a);s->abs_dr=tr_ema(s->abs_dr,fabsf(dr),a);s->flip=tr_ema(s->flip,du*s->du<0?1.f:0.f,a);
 float v[15]={f.r,f.n,f.g,log1pf(fmaxf(0,f.v)/100.f),log1pf(fmaxf(0,f.a)),f.c,f.d,u,fabsf(s->short_u-s->long_u),s->abs_du,s->abs_dr,tr_corr(&s->corr[0],du,dr,b),tr_corr(&s->corr[1],du,dn,b),tr_corr(&s->corr[2],du,dg,b),s->flip};
 memcpy(out,v,sizeof v);s->u=u;s->r=f.r;s->n=f.n;s->g=f.g;s->du=du;
}
#endif
