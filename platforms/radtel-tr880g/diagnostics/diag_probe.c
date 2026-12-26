#include "diag_probe.h"
#include <string.h>
void diag_probe_begin(diag_probe *p,probe_id id,uint32_t now,int allowed,probe_start_fn fn,void *ctx){
 memset(p,0,sizeof *p);p->start=now;
 if(!allowed||!fn){p->status=PROBE_SKIPPED;return;}
 p->status=fn(ctx,id)==0?PROBE_WAIT:PROBE_FAILED;
}
void diag_probe_tick(diag_probe *p,probe_id id,uint32_t now,uint32_t limit,probe_poll_fn poll,probe_validate_fn validate,void *ctx){
 if(p->status!=PROBE_WAIT)return;
 p->elapsed=now-p->start;
 if(p->elapsed>=limit){p->status=PROBE_TIMEOUT;return;}
 if(!poll){p->status=PROBE_FAILED;return;}
 size_t n=sizeof p->response;int ret=poll(ctx,id,p->response,&n);
 if(ret==0)return;
 if(ret<0||n>sizeof p->response){p->status=PROBE_FAILED;return;}
 p->length=(uint8_t)n;p->status=validate?validate(id,p->response,n):PROBE_UNKNOWN;
 if(p->status==PROBE_IDLE||p->status==PROBE_WAIT)p->status=PROBE_UNKNOWN;
}
probe_status diag_probe_validate(probe_id id,const uint8_t *r,size_t n){
 if(!n)return PROBE_FAILED;
 unsigned nonzero=0,nonff=0;for(size_t i=0;i<n;i++){nonzero|=r[i]!=0;nonff|=r[i]!=255;}
 if(!nonzero||!nonff)return PROBE_FAILED;
 if(id==PROBE_NOR){
  if(n!=3)return PROBE_FAILED;
  /* Plausible JEDEC ID is evidence of a reply, not full memory verification. */
  if(r[0]==0||r[0]==255||r[0]==127||r[2]<0x10||r[2]>0x20)return PROBE_UNKNOWN;
  return PROBE_PASSED;
 }
 if(id==PROBE_SI47){
  if(n!=9||!(r[0]&128)||(r[0]&64))return PROBE_FAILED;
  return r[1]==32||r[1]==33||r[1]==35?PROBE_PASSED:PROBE_UNKNOWN;
 }
 /* BK and C-BUS have no established unique ID in the map; do not fake PASS. */
 return PROBE_UNKNOWN;
}
