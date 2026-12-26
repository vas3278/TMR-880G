#include "diag_app.h"
#include <stdio.h>
#include <string.h>
#include <inttypes.h>
_Static_assert(sizeof(diag_app)<=16384,"diagnostic state exceeds 16 KiB budget");
static void emit(diag_app *a,const char *event,const char *fields){
 char buf[768];uint32_t seq=a->seq++;
 int n=snprintf(buf,sizeof buf,"{\"seq\":%" PRIu32 ",\"ms\":%" PRIu32 ",\"event\":\"%s\"%s}",seq,a->now,event,fields);
 if(n<0||(size_t)n>=sizeof buf){a->log.dropped++;return;}
 diag_log_push(&a->log,buf,(size_t)n);
}
static void hexstr(char *dst,const uint8_t *src,size_t n){
 static const char h[]="0123456789ABCDEF";
 for(size_t i=0;i<n;i++){dst[i*2]=h[src[i]>>4];dst[i*2+1]=h[src[i]&15];}dst[n*2]=0;
}
void diag_app_init(diag_app *a,uint32_t ms){
 memset(a,0,sizeof *a);a->now=ms;a->last_key=-1;
 emit(a,"boot",",\"mode\":\"host-diagnostic\",\"tx_enabled\":false");
}
static void sentence(void *ctx,const char *s,size_t n,uint32_t ms,int ok){
 diag_app *a=ctx;a->now=ms;
 if(ok>=0)diag_gsv_feed(&a->gsv,s,n,ms);
 char hex[DIAG_LINE_CAP*2+1],fields[DIAG_LINE_CAP*2+80];
 hexstr(hex,(const uint8_t *)s,n);
 snprintf(fields,sizeof fields,",\"checksum_ok\":%s,\"raw_hex\":\"%s\"",ok>=0?"true":"false",hex);
 emit(a,"nmea",fields);
}
void diag_app_gps(diag_app *a,uint8_t c,uint32_t ms){a->now=ms;diag_stream_byte(&a->stream,c,ms,sentence,a);}
static void edge(void *ctx,unsigned pin,unsigned level,uint32_t ms,uint32_t prev){
 diag_app *a=ctx;char f[128];a->now=ms;
 snprintf(f,sizeof f,",\"pin_id\":%u,\"level\":%u,\"previous_ms\":%" PRIu32,pin,level,prev);emit(a,"gpio",f);
}
void diag_app_inputs(diag_app *a,uint64_t valid,uint64_t level,uint32_t ms){
 diag_inputs_sample(&a->inputs,valid,level,ms,edge,a);
 if(a->learn.active){
  if((a->learn.eligible&valid)!=a->learn.eligible)a->learn.active=0;
  else diag_learn_sample(&a->learn,a->inputs.stable);
 }
 a->now=ms;
}
void diag_app_key(diag_app *a,uint16_t mask,uint32_t ms){
 if(mask==a->last_mask)return;
 a->now=ms;a->last_mask=mask;a->last_key=diag_key(mask);
 if(a->last_key>=0)a->keys_seen|=(uint16_t)(1u<<a->last_key);
 char f[96];snprintf(f,sizeof f,",\"mask\":%u,\"code\":%d",(unsigned)mask,a->last_key);emit(a,"key",f);
}
static void probe_event(diag_app *a,probe_id id){
 diag_probe *p=&a->probes[id];char hex[129],f[256];hexstr(hex,p->response,p->length);
 snprintf(f,sizeof f,",\"probe\":%u,\"status\":%u,\"elapsed_ms\":%" PRIu32 ",\"response_hex\":\"%s\"",(unsigned)id,(unsigned)p->status,p->elapsed,hex);emit(a,"probe",f);
}
void diag_app_probe_start(diag_app *a,probe_id id,uint32_t ms,int allowed,probe_start_fn fn,void *ctx){
 if((unsigned)id>=PROBE_COUNT)return;
 a->now=ms;
 diag_probe_begin(&a->probes[id],id,ms,allowed,fn,ctx);probe_event(a,id);
}
void diag_app_probe_tick(diag_app *a,probe_id id,uint32_t ms,uint32_t limit,probe_poll_fn fn,void *ctx){
 if((unsigned)id>=PROBE_COUNT)return;
 a->now=ms;probe_status before=a->probes[id].status;
 diag_probe_tick(&a->probes[id],id,ms,limit,fn,diag_probe_validate,ctx);
 if(before!=a->probes[id].status)probe_event(a,id);
}
void diag_app_report_losses(diag_app *a,uint32_t ms){
 if(a->lost_reported==a->log.dropped||DIAG_LOG_CAP-a->log.used<128)return;
 a->now=ms;char f[64];uint32_t old=a->log.dropped;
 snprintf(f,sizeof f,",\"total\":%" PRIu32,old);emit(a,"log_loss",f);
 if(old==a->log.dropped)a->lost_reported=old;
}
