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
