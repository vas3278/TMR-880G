#include "ais_dp.h"
#include <string.h>
int rt_ais_dp(RtAisPlan *p,uint64_t first,uint32_t epoch,uint32_t gen,unsigned channel,unsigned n,uint16_t cost,RtAisReward reward,void *ctx){
 if(!p)return -1;
 p->valid=0;
 if(!reward||channel>1||!n||n>RT_AIS_HORIZON||first>UINT64_MAX-(n-1u))return -1;
 memset(p->decisions,0,sizeof p->decisions);
 int32_t va=0,vb=0;
 for(unsigned i=n;i--;){
  int32_t ra=va+reward(ctx,0,first+i),rb=vb+reward(ctx,1,first+i);
  int32_t sa=vb-cost,sb=va-cost;
  unsigned bits=(sa>ra?1u:0u)|(sb>rb?2u:0u);
  p->decisions[i/4]|=(uint8_t)(bits<<((i%4)*2u));
  va=sa>ra?sa:ra;vb=sb>rb?sb:rb;
 }
 p->slot=first;p->epoch=epoch;p->generation=gen;p->channel=(uint8_t)channel;p->horizon=(uint16_t)n;
 p->value[0]=va;p->value[1]=vb;p->valid=1;return 0;
}
bool rt_ais_dp_switch(const RtAisPlan *p,uint64_t slot,uint32_t epoch,uint32_t gen,unsigned channel,bool synced,bool ready,bool busy){
 if(!p||!p->valid||!synced||!ready||busy||channel>1||p->channel!=channel||p->slot!=slot||p->epoch!=epoch||p->generation!=gen)return false;
 return (p->decisions[0]&(1u<<channel))!=0;
}

static unsigned dp_one(int32_t*v,unsigned a,unsigned b,unsigned cost){
 int32_t ra=v[0]+(int32_t)a,rb=v[1]+(int32_t)b,sa=v[1]-(int32_t)cost,sb=v[0]-(int32_t)cost;
 unsigned action=(sa>ra?1u:0u)|(sb>rb?2u:0u);v[0]=sa>ra?sa:ra;v[1]=sb>rb?sb:rb;return action;
}
bool rt_ais_dp_sparse(RtAisPlan*p,uint64_t slot,uint32_t epoch,uint32_t gen,unsigned channel,unsigned n,uint16_t cost,const RtAisRewardEvent*e,unsigned count){
 if(!p)return false;
 p->valid=0;
 if(!n||n>RT_AIS_HORIZON||channel>1||slot>UINT64_MAX-(n-1u)||(!e&&count))return false;
 for(unsigned i=0;i<count;i++)if(e[i].offset>=n||(i&&e[i].offset<=e[i-1].offset))return false;
 int32_t v[2]={0,0};unsigned end=n,action=0;bool first=false;
 for(unsigned i=count;i--;){
  unsigned at=e[i].offset;
  if(end>at+1u)dp_one(v,0,0,cost);
  action=dp_one(v,e[i].a,e[i].b,cost);end=at;
  if(!at)first=true;
 }
 if(!first){if(end>1u)dp_one(v,0,0,cost);action=dp_one(v,0,0,cost);}
 p->slot=slot;p->epoch=epoch;p->generation=gen;p->channel=(uint8_t)channel;p->horizon=1;
 p->decisions[0]=(uint8_t)action;p->value[0]=v[0];p->value[1]=v[1];p->valid=1;return true;
}

static int64_t priority_value(unsigned r){
 unsigned tier=r>>6,detail=r&63u;
 return tier?(INT64_C(1)<<(12u+6u*(tier-1u)))+detail:detail;
}
bool rt_ais_dp_priority(RtAisPlan*p,uint64_t slot,uint32_t epoch,uint32_t gen,unsigned channel,unsigned n,const RtAisRewardEvent*e,unsigned count){
 if(!p)return false;
 p->valid=0;
 if(!n||n>63u||channel>1||slot>UINT64_MAX-(n-1u)||(!e&&count))return false;
 for(unsigned i=0;i<count;i++)if(e[i].offset>=n||(i&&e[i].offset<=e[i-1].offset)||e[i].a>>6>6u||e[i].b>>6>6u)return false;
 int64_t va=0,vb=0;unsigned action=0;
 for(unsigned k=n;k--;){
  unsigned a=0,b=0;
  if(count&&e[count-1u].offset==k){--count;a=e[count].a;b=e[count].b;}
  int64_t ra=va+priority_value(a),rb=vb+priority_value(b),sa=vb-2,sb=va-2;
  action=(sa>ra?1u:0u)|(sb>rb?2u:0u);
  va=sa>ra?sa:ra;vb=sb>rb?sb:rb;
 }
 p->slot=slot;p->epoch=epoch;p->generation=gen;p->channel=(uint8_t)channel;p->horizon=1;
 p->decisions[0]=(uint8_t)action;
 /* Legacy diagnostic values are bounded; exact priority stays local. */
 p->value[0]=(int32_t)(va>INT32_MAX?INT32_MAX:va);
 p->value[1]=(int32_t)(vb>INT32_MAX?INT32_MAX:vb);
 p->valid=1;return true;
}
