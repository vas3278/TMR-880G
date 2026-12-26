#include "ais_dp.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint16_t a[2][RT_AIS_HORIZON];
static uint64_t origin;
static uint16_t reward(void *ctx,unsigned q,uint64_t s){(void)ctx;assert(s>=origin&&s-origin<RT_AIS_HORIZON);return a[q][s-origin];}
static int32_t brute(unsigned q,unsigned s,unsigned n,unsigned cost){
 if(s==n)return 0;
 int32_t x=a[q][s]+brute(q,s+1,n,cost),y=brute(q^1u,s+1,n,cost)-(int32_t)cost;
 return x>=y?x:y;
}
static RtAisPlan p;
static void check(unsigned n,int32_t expected){
 assert(!rt_ais_dp(&p,origin,3,7,0,n,0,reward,0));assert(p.value[0]==expected);
}
int main(void){
 memset(a,0,sizeof a);for(unsigned i=0;i<2250;i++)a[0][i]=1000;
 check(2250,2250000);assert(!rt_ais_dp_switch(&p,0,3,7,0,true,true,false));
 memset(a,0,sizeof a);a[0][0]=1000;a[1][2]=1000;check(3,2000);
 a[1][2]=0;a[1][1]=1000;check(2,1000);
 a[1][0]=1000;check(1,1000);
 memset(a,0,sizeof a);a[0][0]=a[0][2]=a[1][2]=a[1][3]=a[1][4]=1000;check(5,4000);
 memset(a,0,sizeof a);a[1][1]=1000;origin=2249;check(2,1000);
 assert(rt_ais_dp_switch(&p,origin,3,7,0,true,true,false));
 assert(!rt_ais_dp_switch(&p,origin,3,7,0,true,true,true));
 assert(!rt_ais_dp_switch(&p,origin,3,7,0,false,true,false));
 assert(!rt_ais_dp_switch(&p,origin,3,7,0,true,false,false));
 assert(!rt_ais_dp_switch(&p,origin+1,3,7,0,true,true,false));
 assert(!rt_ais_dp_switch(&p,origin,4,7,0,true,true,false));
 assert(!rt_ais_dp_switch(&p,origin,3,8,0,true,true,false));
 assert(!rt_ais_dp_switch(&p,origin,3,7,1,true,true,false));
 uint32_t rng=123;
 for(unsigned j=0;j<1000;j++){
  unsigned n=1+j%10,cost=j%3;
  for(unsigned q=0;q<2;q++)for(unsigned i=0;i<n;i++){rng=rng*1664525u+1013904223u;a[q][i]=(uint16_t)((rng>>16)%5);}
  assert(!rt_ais_dp(&p,origin,3,7,0,n,(uint16_t)cost,reward,0));
  for(unsigned q=0;q<2;q++)assert(p.value[q]==brute(q,0,n,cost));
 }
 assert(rt_ais_dp(&p,UINT64_MAX,0,0,0,2,0,reward,0)<0&&!p.valid);
 printf("AIS DP: T01-T05, T20, stale/busy/ready gates; 1000 exhaustive cases; plan=%zu decision=%u bytes\n",sizeof p,(unsigned)sizeof p.decisions);
}
