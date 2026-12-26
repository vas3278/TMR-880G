#include "bsp_uart.h"
#include "../tmr_telemetry.h"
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
 RtTmrTelemetry t={0};TrWindowDiag wd={0};wd.tail=TR_WD_RING-2;wd.head=2;
 wd.ring[TR_WD_RING-2]=0x57;wd.ring[TR_WD_RING-1]=0x83;wd.ring[0]=0;wd.ring[1]=0xff;
 rt_tmr_telemetry(&t,&u,&wd,false,115200,48000000);assert(f.n==4);
 f.u[0]=0;rt_tmr_telemetry(&t,&u,&wd,true,115200,48000000);assert(wd.tail==TR_WD_RING-2);
 f.u[0]=0x80;rt_tmr_telemetry(&t,&u,&wd,true,115200,48000000);assert(wd.tail==0);
 rt_tmr_telemetry(&t,&u,&wd,true,115200,48000000);assert(wd.tail==2&&f.n==8&&!memcmp(f.sent+4,"\x57\x83\x00\xff",4));
 rt_tmr_telemetry(&t,&u,&wd,true,57600,48000000);assert(u.baud==115200);
 f.u[0]=0xc0;rt_tmr_telemetry(&t,&u,&wd,true,57600,48000000);assert(u.baud==57600);
 rt_tmr_telemetry(&t,&u,&wd,true,230400,150000000);assert(u.baud==230400&&f.u[2]==656);
 rt_tmr_telemetry(&t,&u,&wd,true,460800,150000000);assert(u.baud==460800&&f.u[2]==328);
 assert(!bsp_uart6_init(&u,&m,150000000,115200)&&f.u[2]==1313);
 assert(!bsp_uart6_init(&u,&m,150000000,57600)&&f.u[2]==2604);
 puts("PASS: V3 W83 binary wrap, OFF, busy and baud TC guard");
 puts("PASS: USART6 TX-only mux, baud, OTG rejection, bounded drain, no loss when busy");
}
