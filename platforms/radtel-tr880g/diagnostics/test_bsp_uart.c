#include "bsp_uart.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef struct {uint32_t crm[64],pa[16],u[8];unsigned writes,n;uint8_t sent[16];} fixture;
static uint32_t *reg(fixture *f,uint32_t a){
 if(a>=0x40023800u&&a<0x40023900u)return &f->crm[(a-0x40023800u)/4];
 if(a>=0x40020000u&&a<0x40020040u)return &f->pa[(a-0x40020000u)/4];
 assert(a>=0x40011400u&&a<0x40011420u);return &f->u[(a-0x40011400u)/4];
}
static uint32_t read(void *c,uint32_t a){return *reg(c,a);}
static void write(void *c,uint32_t a,uint32_t v){fixture *f=c;f->writes++;*reg(f,a)=v;if(a==0x40011404u){assert(f->n<sizeof f->sent);f->sent[f->n++]=(uint8_t)v;}}
int main(void){
 fixture f={0};bsp_mmio m={&f,read,write};bsp_uart u={0};diag_log l={0};
 assert(bsp_uart6_init(&u,&m,8000000,0)<0&&!f.writes);
 f.crm[0x34/4]=0x80;assert(bsp_uart6_init(&u,&m,8000000,115200)<0&&!f.writes);f.crm[0x34/4]=0;
 f.pa[0x24/4]=0x12345678;f.pa[0]=0xaaaaaaaa;
 assert(!bsp_uart6_init(&u,&m,8000000,115200)&&u.ready&&f.u[2]==70);
 assert((f.pa[0x24/4]&~(15u<<12))==(0x12345678u&~(15u<<12)));
 assert((f.pa[0]&~(3u<<22))==(0xaaaaaaaau&~(3u<<22)));
 assert(diag_log_push(&l,"ABC",3));assert(!bsp_uart6_drain(&u,&l,128)&&l.used==4);
 f.u[0]=0x80;assert(bsp_uart6_drain(&u,&l,2)==2&&l.used==2);
 assert(bsp_uart6_drain(&u,&l,128)==2&&!l.used&&!memcmp(f.sent,"ABC\n",4));
 assert(!bsp_uart6_init(&u,&m,48000000u,115200u)&&f.u[2]==420);
 puts("PASS: USART6 TX-only mux, baud, OTG rejection, bounded drain, no loss when busy");
}
