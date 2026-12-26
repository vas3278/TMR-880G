/* Host oracle: full tables intentionally not used by the target. */
#include "ais_mlse_packet.h"
#include "ais_mlse_model.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static RtMlWork work;
static uint16_t matrix[RT_ML_MAX][128];
static double prob[RT_ML_MAX+1][64];
static int16_t mean[RT_ML_MAX][5];
static uint16_t second[RT_ML_MAX][5];
static uint32_t rng=42;
static unsigned random16(void){rng=rng*1664525u+1013904223u;return (rng>>16)%2000u;}
static void metric(void*c,unsigned t,uint16_t out[128]){(void)c;memcpy(out,matrix[t],256);}
static void sink(void*c,unsigned t,const int16_t m[5],const uint16_t s[5]){(void)c;memcpy(mean[t],m,10);memcpy(second[t],s,10);}
static int req(unsigned i){return i<40?ml_known[i]:0;}
static bool allowed(unsigned b,int r){return !r||((b&1u)?r>0:r<0);}
static void ref(unsigned n,unsigned len,int8_t*out){
 unsigned groups=len?15:1,S=groups*64;double*a=malloc(S*sizeof(double)),*b=malloc(S*sizeof(double));unsigned*c=calloc(S,sizeof(unsigned)),*d=calloc(S,sizeof(unsigned));uint16_t*path=calloc((n+3)*S,2);assert(a&&b&&c&&d&&path);
 for(unsigned j=0;j<S;j++)a[j]=j<64?0:1e90;
 for(unsigned t=0;t<n;t++){
  unsigned i=t+3;for(unsigned j=0;j<S;j++)b[j]=1e90;
  for(unsigned j=0;j<S;j++){
   if(a[j]>=1e80)continue;
   unsigned state=j%64,group=j/64;
   for(unsigned bit=0;bit<2;bit++){
    if(!allowed(bit,req(i)))continue;
    unsigned g=group,remain=c[j],hd=bit==(state&1u);
    if(len){
     if(i==40){g=0;remain=len;}
     if(i>=40&&g!=14){
      if(g<6){if(g==5){if(hd)continue;g=0;}else if(!remain){if(hd)continue;g=7;}else{remain--;g=hd?g+1:0;}}
      else {if(hd!=(g<13))continue;g++;}
     }
    }
    unsigned st=((state<<1)|bit)&63,dest=g*64+st;double v=a[j]+matrix[t][(state>>5)*64+st];
    if(v<b[dest]){b[dest]=v;d[dest]=remain;path[i*S+dest]=(uint16_t)j;}
   }
  }
  double best=1e90;for(unsigned j=0;j<S;j++)if(b[j]<best)best=b[j];
  for(unsigned j=0;j<S;j++){a[j]=b[j]-best;c[j]=d[j];}
 }
 unsigned s=0;for(unsigned j=1;j<S;j++)if(a[j]<a[s])s=j;
 for(unsigned i=n+3;i-->0;){if(i<n)out[i]=(s&1u)?1:-1;s=path[i*S+s];}
 free(a);free(b);free(c);free(d);free(path);
}
static void soft_ref(unsigned n){
 memset(prob[0],0,sizeof prob[0]);double b[64]={0},nb[64],row[128];
 for(unsigned t=0;t<n;t++){
  double best=1e90;for(unsigned s=0;s<64;s++){double v=fmin(prob[t][s>>1]+matrix[t][s],prob[t][(s>>1)+32]+matrix[t][s+64]);if(!allowed(s,req(t+3)))v=1e90;prob[t+1][s]=v;if(v<best)best=v;}
  for(unsigned s=0;s<64;s++)prob[t+1][s]-=best;
 }
 for(unsigned t=n;t-->0;){
  double best=1e90;
  for(unsigned j=0;j<128;j++){double v=prob[t][j>>1]+matrix[t][j]+b[j&63];if(!allowed(j&63,req(t+3)))v=1e90;row[j]=v;if(v<best)best=v;}
  double norm=0,mu[5]={0},sq[5]={0};
  for(unsigned j=0;j<128;j++){double v=exp(fmax(-80.,-(row[j]-best)/384.));norm+=v;for(unsigned k=0;k<5;k++){double x=ml_t[j][k]/256.;mu[k]+=v*x;sq[k]+=v*x*x;}}
  for(unsigned k=0;k<5;k++){assert(fabs(mean[t][k]/256.-mu[k]/norm)<.085);assert(fabs(second[t][k]/16.-sq[k]/norm)<.7);}
  best=1e90;
  for(unsigned s=0;s<64;s++){unsigned j=2*s;double u=allowed(j&63,req(t+3))?matrix[t][j]+b[j&63]:1e90,v=allowed((j+1)&63,req(t+3))?matrix[t][j+1]+b[(j+1)&63]:1e90;nb[s]=fmin(u,v);if(nb[s]<best)best=nb[s];}
  for(unsigned s=0;s<64;s++)b[s]=nb[s]-best;
 }
}
static void metric_ref(const int16_t cur[5],const int16_t*prev,int16_t gain,unsigned alpha,uint16_t out[128]){
 int32_t y[5],z[5];
 for(unsigned i=0;i<5;i++){
  y[i]=cur[i];int32_t p=0;
  if(prev)for(unsigned j=0;j<5;j++)p+=(int32_t)prev[j]*ml_a[j][i];
  z[i]=y[i]*4096-p;
 }
 int32_t d[7],base=0;
 for(unsigned k=0;k<7;k++){
  int64_t a=0,b=0;for(unsigned i=0;i<5;i++){a+=(int64_t)y[i]*ml_h[k][i];b+=(int64_t)z[i]*ml_j[k][i];}
  /* Q16 dot -> Q7, including multiply by -2g and interpolation. */
  d[k]=(int32_t)(-2*(int64_t)gain*((256-alpha)*a*4096+alpha*b)/(INT64_C(1)<<39));
  base-=d[k];
 }
 int32_t row[128];row[0]=base;unsigned count=1;
 for(unsigned k=7;k-->0;){for(unsigned j=0;j<count;j++)row[count+j]=row[j]+2*d[k];count*=2;}
 int32_t best=INT32_MAX;
 for(unsigned j=0;j<128;j++){
  int64_t e=(int64_t)(256-alpha)*ml_e[j]+(int64_t)alpha*ml_f[j];
  row[j]+=(int32_t)(e*gain*gain/(INT64_C(1)<<33));if(row[j]<best)best=row[j];
 }
 for(unsigned j=0;j<128;j++){unsigned v=(unsigned)(row[j]-best);out[j]=(uint16_t)(v>65534u?65534u:v);}
}

static void cached_metric_test(void){
 for(unsigned k=0;k<7;k++){
  unsigned norm=0;for(unsigned i=0;i<5;i++)norm+=(unsigned)abs(ml_h[k][i]);
  assert((uint64_t)norm*32768u<=INT32_MAX);
 }
 for(unsigned i=0;i<5;i++)assert(ml_j[6][i]==0);
 for(unsigned j=0;j<96;j++)for(unsigned bit=0;bit<2;bit++){
  unsigned state=ml_state[j],g=ml_group[j];bool hd=bit==(state&1u);
  unsigned dest=(g==5&&hd)?255u:ml_slot[hd?g+1u:0u][(2u*state+bit)&63u];
  assert(ml_hd_payload[j][bit]==dest);assert((j>=94u)==(g==5));
 }
 for(unsigned k=0;k<128;k++){assert(ml_e[k]==ml_e[127-k]);assert(ml_f[k]==ml_f[127-k]);}
 for(unsigned j=0;j<1000;j++){
  int16_t cur[5],prev[5];for(unsigned k=0;k<5;k++){cur[k]=(int16_t)((int)random16()*4-4000);prev[k]=(int16_t)((int)random16()*4-4000);}
  int16_t gain=(int16_t)((int)(random16()*2u)-2000);unsigned alpha=random16()%257u;
  int32_t penalty[64];uint16_t a[128],b[128];const int16_t *p=j&1?prev:0;
  rt_ml_metric_penalty(gain,alpha,penalty);rt_ml_metric_cached(cur,p,gain,alpha,penalty,a);metric_ref(cur,p,gain,alpha,b);
  assert(!memcmp(a,b,sizeof a));
 }
 puts("PASS: cached metric matches original bit for bit");
}

static unsigned count;
static void stop_metric(void*c,unsigned t,uint16_t out[128]){
 metric(c,t,out);if(++count==40u)work.stop=true;
}
#ifdef RT_RS_TEST
void rt_rs_metric_selftest(void);
void rt_ml_fit_selftest(void);
#endif
int main(void){
#ifdef RT_RS_TEST
 rt_rs_metric_selftest();puts("PASS: RSSE relative branch metrics within Q4 rounding bound");
 rt_ml_fit_selftest();puts("PASS: streaming DC fit moments match two-pass integer oracle in 1000 cases");
#endif
 cached_metric_test();
 static const unsigned lens[]={41,64,127,240,496,600};int8_t a[RT_ML_MAX],b[RT_ML_MAX];
 for(unsigned j=0;j<sizeof lens/sizeof lens[0];j++){
  unsigned n=lens[j];for(unsigned t=0;t<n;t++)for(unsigned k=0;k<128;k++)matrix[t][k]=(uint16_t)random16();
  assert(rt_ml_hard(&work,n,metric,0,ml_known,a));ref(n,0,b);/* first two bits have no on-air meaning */assert(!memcmp(a+3,b+3,n-3));
  static const unsigned lengths[]={88,184,440};for(unsigned k=0;k<3;k++)if(n>40+lengths[k]+8){
   assert(rt_ml_hdlc(&work,n,metric,0,ml_known,lengths[k],a));ref(n,lengths[k],b);assert(!memcmp(a+3,b+3,n-3));
  }
  assert(rt_ml_soft(&work,n,metric,0,ml_known,sink,0));soft_ref(n);
 }
 count=0;assert(!rt_ml_hard(&work,600,stop_metric,0,ml_known,a)&&count==40);
 count=0;assert(!rt_ml_soft(&work,600,stop_metric,0,ml_known,sink,0)&&count==40);
 count=0;assert(!rt_ml_hdlc(&work,600,stop_metric,0,ml_known,440,a)&&count==40);
 puts("PASS: cooperative cancel in all three trellis paths");
 printf("PASS: fixed-point hard/HDLC match full trellis, soft expectations bounded; scratch %zu packet %zu bytes\n",sizeof(RtMlWork),sizeof(RtMlPacketWork));
}
