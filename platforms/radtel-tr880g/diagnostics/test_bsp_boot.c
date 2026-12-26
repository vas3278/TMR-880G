#include "bsp_boot.h"
#include <assert.h>
#include <stdio.h>
typedef struct {unsigned n,fail;} fixture;
static int step(fixture *f,unsigned n){assert(f->n++==n);return f->fail==n?42:0;}
static int cpu(void *c,bsp_identity *i){i->pid=0x700a3246;return step(c,0);}
static int low(void *c){return step(c,1);}
static int clock_init(void *c,bsp_clock_profile *p){p->core=48000000;p->apb2=48000000;return step(c,2);}
static int bus(void *c,bsp_rf *r){(void)r;return step(c,3);}
static int off(void *c,bsp_rf *r){(void)r;return step(c,4);}
static int uart(void *c,bsp_uart *u,const bsp_clock_profile *p){(void)u;assert(p->apb2==48000000);return step(c,5);}
int main(void){static bsp_boot b;fixture f={0};bsp_boot_ops o={&f,cpu,low,clock_init,bus,off,uart};
 for(unsigned i=0;i<6;i++){f=(fixture){0,i};assert(bsp_boot_run(&b,&o)<0&&!b.ready&&b.stage==i&&f.n==i+1&&b.result[i]==42);for(unsigned j=i+1;j<BOOT_STAGE_COUNT;j++)assert(b.result[j]==-999);}
 f=(fixture){0,99};assert(!bsp_boot_run(&b,&o)&&b.ready&&b.stage==BOOT_READY&&f.n==6&&b.app.log.used);
 puts("PASS: boot ordering, six injected stage failures, readiness and retained startup journal");
}
