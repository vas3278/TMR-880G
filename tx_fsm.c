#include "tx_fsm.h"
void tr_tx_init(TrTx *t){*t=(TrTx){.phase=TX_RX,.owner=-1,.tot_s=60};}
void tr_tx_tick(TrTx *t,const TrTxIO *io,int request,TrPower power,bool inhibit,uint32_t now){
 if(inhibit||request>=TR_COUNT||request< -1||power>TR_HIGH){
  io->stop(io->ctx);t->phase=TX_FAULT;t->owner=-1;return;
 }
 switch(t->phase){
 case TX_RX:
  /* Never trust a stale hardware TX state on entry to receive. */
  if(io->active(io->ctx)){
   io->stop(io->ctx);t->phase=TX_FAULT;t->owner=-1;break;
  }
  if(request>=0){
   t->owner=request;t->since=now;t->phase=TX_REQUEST;
   if(!io->start(io->ctx,(unsigned)request,power)){
    io->stop(io->ctx);t->phase=TX_FAULT;t->owner=-1;
   }
  }
  break;
 case TX_REQUEST: case TX_ACTIVE:
  /* Bench safety timeout: measured from initial TX request. */
  if((uint32_t)(now-t->since)>=(uint32_t)(t->tot_s>=15&&t->tot_s<=180?t->tot_s:60)*1000u){io->stop(io->ctx);t->phase=TX_FAULT;t->owner=-1;break;}
  if(request!=t->owner){
   if(request==-1&&t->phase==TX_ACTIVE&&t->roger_mode&&t->tone&&io->active(io->ctx)){t->roger_since=now;t->roger_step=0;t->phase=TX_ROGER;t->tone(io->ctx,t->roger_mode==1?1540:1000);break;}
   io->stop(io->ctx);t->phase=TX_RETURN;t->owner=-1;break;
  }
  if(io->active(io->ctx)){
   t->phase=TX_ACTIVE;
  }else if(t->phase==TX_ACTIVE||(uint32_t)(now-t->since)>=100u){
   io->stop(io->ctx);t->phase=TX_FAULT;t->owner=-1;
  }
  break;
 case TX_ROGER:
  if(request!=-1||!io->active(io->ctx)||(uint32_t)(now-t->since)>=(uint32_t)t->tot_s*1000u){io->stop(io->ctx);t->phase=TX_FAULT;t->owner=-1;break;}
  if(now-t->roger_since>=160u){io->stop(io->ctx);t->phase=TX_RETURN;t->owner=-1;break;}
  if(!t->roger_step&&now-t->roger_since>=80u){t->roger_step=1;t->tone(io->ctx,t->roger_mode==1?1310:1500);}
  break;
 case TX_RETURN: case TX_FAULT:
  io->stop(io->ctx);
  if(request==-1&&!io->active(io->ctx))t->phase=TX_RX;
  break;
 }
}
