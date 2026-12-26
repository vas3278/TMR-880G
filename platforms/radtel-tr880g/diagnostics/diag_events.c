#include "diag_events.h"
#include <string.h>
int diag_log_push(diag_log *l,const char *s,size_t n){
    if(!n || n>=DIAG_LOG_CAP || n+1u>DIAG_LOG_CAP-l->used || memchr(s,'\n',n)){l->dropped++;return 0;}
    unsigned pos=(l->head+l->used)%DIAG_LOG_CAP;
    for(size_t i=0;i<n;i++){l->bytes[pos]=(uint8_t)s[i];pos=(pos+1u)%DIAG_LOG_CAP;}
    l->bytes[pos]='\n';l->used+=(uint16_t)(n+1u);return 1;
}
size_t diag_log_peek(const diag_log *l,const uint8_t **data){
    *data=l->bytes+l->head;
    size_t n=DIAG_LOG_CAP-l->head;return l->used<n?l->used:n;
}
void diag_log_consume(diag_log *l,size_t n){
    if(n>l->used)n=l->used;
    l->head=(uint16_t)((l->head+n)%DIAG_LOG_CAP);l->used-=(uint16_t)n;
}
void diag_inputs_sample(diag_inputs *s,uint64_t valid,uint64_t level,uint32_t ms,diag_edge_fn fn,void *ctx){
    uint64_t fresh=valid & ~s->valid;
    s->stable=(s->stable & ~fresh)|(level & fresh);
    s->pending=(s->pending & ~fresh)|(level & fresh);
    for(unsigned i=0;i<DIAG_INPUTS;i++){
        uint64_t bit=UINT64_C(1)<<i;
        if(!(valid&bit))continue;
        if(fresh&bit){s->changed[i]=s->down[i]=ms;continue;}
        if((s->pending^level)&bit){s->pending^=bit;s->changed[i]=ms;}
        if(((s->stable^s->pending)&bit) && (uint32_t)(ms-s->changed[i])>=DIAG_DEBOUNCE_MS){
            s->stable^=bit;
            uint32_t elapsed=s->changed[i]-s->down[i];
            s->down[i]=s->changed[i];
            if(fn)fn(ctx,i,(s->stable&bit)!=0,s->changed[i],elapsed);
        }
    }
    s->valid=valid;
}
