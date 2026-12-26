#include "bsp_startup.h"
#include <assert.h>
#include <stdio.h>
typedef struct{uint32_t a[128],v[128];unsigned n,w;} fixture;
static unsigned slot(fixture *f,uint32_t a){for(unsigned i=0;i<f->n;i++)if(f->a[i]==a)return i;assert(f->n<128);f->a[f->n]=a;return f->n++;}
static uint32_t rd(void *c,uint32_t a){fixture *f=c;return f->v[slot(f,a)];}
static void wr(void *c,uint32_t a,uint32_t v){fixture *f=c;f->w++;f->v[slot(f,a)]=v;if(a==0x40020418u||a==0x40020018u)f->v[slot(f,a-4)]|=v;if(a==0x40023840u){assert(rd(f,0x40020414u)&0x1000u);assert(rd(f,0x40020014u)&0x8000u);}}
int main(void){
 fixture f={0};bsp_mmio m={&f,rd,wr};bsp_cpu_identity cpu={0x700a3246,0x1200,256,0,0};bsp_identity id;
 cpu.pid=0;assert(bsp_startup_prepare(&m,&cpu,&id)==BSP_IDENTITY&&!f.w);cpu.pid=0x700a3246;
 wr(&f,0xe000e004u,15);unsigned w=f.w;assert(bsp_startup_prepare(&m,&cpu,&id)==BSP_CONTEXT&&f.w==w);
 wr(&f,0xe000e004u,2);wr(&f,0x4002081cu,0x18000);
 assert(bsp_startup_prepare(&m,&cpu,&id)==BSP_LOCK);
 assert(rd(&f,0xe000e188u)==0xffffffffu&&rd(&f,0xe000e288u)==0xffffffffu);
 assert(rd(&f,0xe000ed08u)==0x08002800u);
 wr(&f,0x4002081cu,0x8000);assert(bsp_startup_prepare(&m,&cpu,&id)==BSP_OK&&!id.locks_c);
 assert(rd(&f,0x40020414u)&0x1000u);assert(rd(&f,0x40020014u)&0x8000u);
 wr(&f,0x4002041cu,0x11000u);assert(bsp_startup_prepare(&m,&cpu,&id)==BSP_IO);wr(&f,0x4002041cu,0);
 wr(&f,0x40023870u,1);assert(bsp_startup_prepare(&m,&cpu,&id)==BSP_LEXT);
 puts("PASS: CPU identity, NVIC bank bounds, vector origin, master stop, effective GPIO locks, LEXT");
}
