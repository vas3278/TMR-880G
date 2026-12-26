#include "tmr_telemetry.h"
void rt_tmr_telemetry(RtTmrTelemetry *t,bsp_uart *u,TrWindowDiag *d,bool enabled,uint32_t wanted,uint32_t pclk){
 if(!enabled){t->rejected_baud=0;return;}
 if(!u->ready||u->baud!=wanted){
  if(t->rejected_baud==wanted||!bsp_uart6_idle(u))return;
  const bsp_mmio *m=u->io;
  if(bsp_uart6_init(u,m,pclk,wanted)){t->rejected_baud=wanted;return;}
  t->rejected_baud=0;
 }
 if(d->tail==d->head)return;
 unsigned n=d->head>d->tail?(unsigned)d->head-d->tail:TR_WD_RING-d->tail;
 if(n>8u)n=8u;
 d->tail=(d->tail+bsp_uart6_write(u,d->ring+d->tail,n))&(TR_WD_RING-1u);
}
