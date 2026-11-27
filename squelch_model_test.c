#include "squelch_slow7.h"
#include <assert.h>
int main(void){
 uint16_t gain[4]={100,200,100,100};int16_t offset[4]={-10,0,-3,0};
 TrNormSample p=tr_normalize((TrProbeSample){100,300,20,3},gain,offset);
 assert(p.r==90&&p.n==40&&p.g==0&&p.v==300);
 TrNormSample samples[3]={{90,40,0,100},{91,40,0,300},{92,40,0,500}};
 TrModelBackground bg={80,100,1,true};float scratch[101];TrFastFeatures f;
 assert(tr_model_features(samples,3,&bg,scratch,&f));
 assert(f.r==11&&f.v==300&&f.g==0&&f.n>3&&f.n<5);
 assert(tr_model_k(9)==27&&tr_model_k(1)==3);
 assert(tr_fast_model(f,1));assert(!tr_fast_model(f,9));
 TrSlow7 s={0};float out[15];tr_slow7_features(&s,f,40,1,.075f,out);
 assert(s.valid&&out[0]==f.r&&out[8]==0);
 f.v=500;tr_slow7_features(&s,f,40,1,.075f,out);assert(out[8]>0&&out[9]>0);
 for(unsigned i=0;i<15;i++)assert(isfinite(out[i]));
 tr_slow7_reset(&s);assert(!s.valid&&s.decision.accumulator==0);
 return 0;
}
