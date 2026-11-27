#include "probe.h"
#include <assert.h>
#include <stdio.h>
typedef struct {uint32_t now;bool fail;} Fake;
static bool tune(void *v,uint32_t hz){(void)v;return hz==156800000;}
static bool read_sample(void *v,TrProbeSample *s){Fake *f=v;*s=(TrProbeSample){123,456,7,8};return !f->fail;}
static uint32_t clock_us(void *v){return ((Fake*)v)->now;}
int main(void){Fake f={UINT32_MAX-500,false};TrProbeIO io={&f,tune,read_sample,clock_us};TrProbe p;
assert(!tr_probe_start(&p,&io,156800000,0,3));assert(!tr_probe_start(&p,&io,1,1000,3));
assert(tr_probe_start(&p,&io,156800000,1000,3));tr_probe_tick(&p,&io);assert(p.count==1);f.now+=500;tr_probe_tick(&p,&io);assert(p.count==1);f.now+=500;tr_probe_tick(&p,&io);assert(p.rows[1].elapsed_us==1000);f.now+=3500;tr_probe_tick(&p,&io);assert(!p.running&&p.count==3&&p.rows[2].elapsed_us==4500&&p.rows[2].sample.voice==456);
assert(tr_probe_start(&p,&io,156800000,1000,3));f.fail=true;tr_probe_tick(&p,&io);assert(p.failed&&!p.running&&p.count==0);puts("probe tests passed");}
