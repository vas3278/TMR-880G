#include "bsp_guard.h"
#include <assert.h>
#include <stdio.h>
typedef struct {unsigned step,writes;uint16_t r[2][128];int fault;} fixture;
static int stop(void *c){fixture *f=c;assert(f->step==0);f->step++;return 0;}
static int low(void *c,unsigned p,uint16_t m){fixture *f=c;(void)p;(void)m;assert(f->step>=1&&f->step<=4);f->step++;return 0;}
static int check(void *c,unsigned p,uint16_t m){fixture *f=c;(void)p;(void)m;assert(f->step>=5&&f->step<=8);f->step++;return f->fault==1;}
static int rd(void *c,unsigned b,uint8_t r,uint16_t *v){fixture *f=c;assert(f->step==9);*v=f->r[b][r];return 0;}
static int wr(void *c,unsigned b,uint8_t r,uint16_t v){fixture *f=c;assert(f->step==9);f->writes++;if(f->fault!=2)f->r[b][r]=v;return 0;}
int main(void){
 fixture f={0};bsp_identity i={.pid=0x700a3246,.series=0x1200,.flash_kib=256};
 bsp_io io={&f,stop,low,check,rd,wr};i.pid=0;assert(bsp_quiesce(&i,&io)==BSP_IDENTITY&&!f.step);
 i.pid=0x700a3246;i.locks_c=0x8000;assert(bsp_quiesce(&i,&io)==BSP_LOCK&&!f.step);i.locks_c=0;
 f.r[0][0x33]=0x7fff;f.r[1][0x33]=0x7fff;assert(bsp_quiesce(&i,&io)==BSP_OK&&f.writes==8);
 assert(f.r[0][0x33]==0x7fc0&&f.r[1][0x33]==0x7fe0);
 f=(fixture){.fault=1};assert(bsp_quiesce(&i,&io)==BSP_IO&&!f.writes);
 f=(fixture){.fault=2};assert(bsp_quiesce(&i,&io)==BSP_RF);
 f=(fixture){0};f.r[0][0x33]=0xffff;assert(bsp_quiesce(&i,&io)==BSP_RF&&!f.writes);
 puts("PASS: startup identity/lock gates, external-low order, RF shutdown/readback, injected failures");
}
