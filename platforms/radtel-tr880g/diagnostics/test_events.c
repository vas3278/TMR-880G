#include "diag_events.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
static unsigned edges;
static void edge(void *ctx,unsigned pin,unsigned level,uint32_t ms,uint32_t prev){
    (void)ctx;assert(pin==10);if(!edges){assert(!level && ms==110 && prev==10);}else{assert(level && ms==200 && prev==90);}edges++;
}
int main(void){
    diag_log l={0};const uint8_t *p;
    assert(diag_log_push(&l,"abc",3));assert(diag_log_peek(&l,&p)==4 && !memcmp(p,"abc\n",4));
    diag_log_consume(&l,4);assert(!l.used);
    l.head=8190;assert(diag_log_push(&l,"abc",3));assert(diag_log_peek(&l,&p)==2&&!memcmp(p,"ab",2));diag_log_consume(&l,2);assert(diag_log_peek(&l,&p)==2&&!memcmp(p,"c\n",2));
    assert(!diag_log_push(&l,"a\nb",3)&&l.dropped==1);
    char large[8191]={0};assert(!diag_log_push(&l,large,sizeof large)&&l.dropped==2);
    diag_inputs s={0};uint64_t bit=UINT64_C(1)<<10;
    diag_inputs_sample(&s,bit,bit,100,edge,0);
    diag_inputs_sample(&s,bit,0,105,edge,0);
    diag_inputs_sample(&s,bit,bit,108,edge,0);
    diag_inputs_sample(&s,bit,0,110,edge,0);
    diag_inputs_sample(&s,bit,0,129,edge,0);assert(!edges);
    diag_inputs_sample(&s,bit,0,130,edge,0);assert(edges==1);
    diag_inputs_sample(&s,bit,bit,200,edge,0);
    diag_inputs_sample(&s,bit,bit,220,edge,0);assert(edges==2);
    puts("PASS: ring wrap, overflow, record boundaries, input debounce and edge timestamps");
}
