#include "probe.h"
#include <string.h>
bool tr_probe_start(TrProbe *p,const TrProbeIO *io,uint32_t hz,uint32_t period,unsigned count){
 memset(p,0,sizeof *p);
 if(!period||period>1000000u||!count||count>TR_PROBE_MAX||!hz||!io||!io->tune_rx||!io->read||!io->clock_us)return false;
 p->hz=hz;p->period=period;p->target=count;
 uint32_t before=io->clock_us(io->ctx);
 if(!io->tune_rx(io->ctx,hz)){p->failed=true;return false;}
 p->start=io->clock_us(io->ctx);p->tune_us=p->start-before;p->running=true;return true;
}
void tr_probe_tick(TrProbe *p,const TrProbeIO *io){
 if(!p->running)return;
 uint32_t elapsed=io->clock_us(io->ctx)-p->start;
 if(elapsed<p->next)return;
 TrProbeSample s;
 if(!io->read(io->ctx,&s)){p->failed=true;p->running=false;return;}
 p->rows[p->count++]=(TrProbeRow){p->hz,elapsed,s};
 p->next=elapsed+p->period;
 if(p->count==p->target)p->running=false;
}
