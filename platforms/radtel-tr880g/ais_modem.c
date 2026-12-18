#include "ais_modem.h"
#include <string.h>
#define SYMBOL_TICKS 1250u
#define TICKS_PER_US 12u
#define MAX_GAP_US 104u
void rt_ais_modem_reset(RtAisModem *d){memset(d,0,sizeof *d);}
static void seed(RtAisModem*d,uint32_t us,bool level){
 rt_ais_modem_reset(d);d->valid=true;d->last_us=us;d->level=level;
 for(unsigned i=0;i<RT_MODEM_PHASES;i++)d->due[i]=(uint16_t)(1u+i*SYMBOL_TICKS/RT_MODEM_PHASES);
}
int rt_ais_modem_poll(RtAisModem*d,uint32_t us,bool level,uint32_t now,RtAisMessage*m){
 if(!d->valid){seed(d,us,level);return 0;}
 uint32_t gap=us-d->last_us;
 if(gap>MAX_GAP_US){seed(d,us,level);return -1;}
 if(!gap)return 0;
 unsigned ticks=gap*TICKS_PER_US;
 bool good=false;
 for(unsigned i=0;i<RT_MODEM_PHASES;i++){
  unsigned due=d->due[i];
  if(due<=ticks){
   /* Nearest observed level, never extrapolate over a missed symbol.
      Independent phases cover unknown CMX clock phase and fixed latency. */
   bool bit=2u*due<ticks?d->level:level;
   if(!good&&rt_ais_symbol(&d->phase[i],bit,now,m)>0)good=true;
   due+=SYMBOL_TICKS;
  }
  d->due[i]=(uint16_t)(due-ticks);
 }
 d->last_us=us;d->level=level;
 if(good){memset(d->phase,0,sizeof d->phase);return 1;}
 return 0;
}
