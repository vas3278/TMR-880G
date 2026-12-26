#include "bsp_mmio.h"
#include <assert.h>
#include <stdio.h>
typedef struct{uint32_t gpio[6][12],crm[64];unsigned writes,preload;} fixture;
static uint32_t *reg(fixture *f,uint32_t a){
 if(a>=0x40023800u&&a<0x40023900u)return &f->crm[(a-0x40023800u)/4];
 unsigned p=(a-0x40020000u)/0x400u,o=(a-0x40020000u)%0x400u;assert(p<6&&o<48);return &f->gpio[p][o/4];
}
static uint32_t read(void *c,uint32_t a){return *reg(c,a);}
static void write(void *c,uint32_t a,uint32_t v){
 fixture *f=c;f->writes++;
 if(a==0x40020828u){f->gpio[2][5]&=~v;f->preload=1;}
 if(a==0x40020800u)assert(f->preload);
 *reg(f,a)=v;
}
int main(void){
 fixture f={0};bsp_mmio m={&f,read,write};f.gpio[2][5]=0xffff;f.gpio[2][0]=3;
 assert(!bsp_mmio_low(&m,2,0x8030));assert(f.gpio[2][5]==0x7fcf);assert((f.gpio[2][0]&3)==3);
 unsigned n=f.writes;assert(bsp_mmio_low(&m,2,0x40)<0&&f.writes==n);
 f.gpio[2][7]=0x18000;assert(bsp_mmio_low(&m,2,0x8000)<0);
 f.crm[0x70/4]=1;n=f.writes;assert(bsp_mmio_low(&m,2,0x30)<0&&f.writes==n);
 f.crm[0x30/4]=0xffffffff;f.crm[0x34/4]=0xffffffff;f.crm[0x40/4]=0xffffffff;
 assert(!bsp_mmio_stop_masters(&m));assert(f.crm[0x30/4]==(0xffffffffu&~0x01400000u));
 puts("PASS: MMIO preload-before-mode, preservation, pin allowlist, lock/LEXT and master reset");
}
