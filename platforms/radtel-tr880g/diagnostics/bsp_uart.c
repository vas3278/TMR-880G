#include "bsp_uart.h"
#define CRM 0x40023800u
#define PA 0x40020000u
#define U6 0x40011400u
static uint32_t rd(const bsp_mmio *m,uint32_t a){return m->read(m->ctx,a);}
static void wr(const bsp_mmio *m,uint32_t a,uint32_t v){m->write(m->ctx,a,v);}
static void mod(const bsp_mmio *m,uint32_t a,uint32_t mask,uint32_t v){wr(m,a,(rd(m,a)&~mask)|(v&mask));}
int bsp_uart6_init(bsp_uart *u,const bsp_mmio *m,uint32_t pclk,uint32_t baud){
 u->ready=0;u->io=m;
 if(!m||!m->read||!m->write||!baud||!pclk)return -1;
 uint64_t div=((uint64_t)pclk+baud/2u)/baud;
 /* HICK8 bench setting: 70 ticks at 115200 after high-bit errors.
  * Scale the same ratio for 2x and 4x, rounding only once. */
 if(baud==115200u||baud==230400u||baud==460800u){
  uint32_t base=8000000u*(baud/115200u);
  div=((uint64_t)pclk*70u+base/2u)/base;
 }
 if(div<16||div>65535)return -1;
 uint64_t ideal=div*baud,err=ideal>pclk?ideal-pclk:pclk-ideal;
 if(err*100u>ideal*2u)return -1;
 /* Caller has verified MCU, context, clock and inherited bus shutdown. */
 if(rd(m,CRM+0x34)&0x80u)return -1;
 mod(m,CRM+0x30,1,1);
 if(!(rd(m,CRM+0x30)&1))return -1;
 uint32_t lock=rd(m,PA+0x1c);
 if((lock&0x10000u)&&(lock&(1u<<11)))return -1;
 mod(m,CRM+0x44,1u<<5,1u<<5);
 if(!(rd(m,CRM+0x44)&(1u<<5)))return -1;
 mod(m,CRM+0x24,1u<<5,1u<<5);
 mod(m,CRM+0x24,1u<<5,0);
 if(rd(m,CRM+0x24)&(1u<<5))return -1;
 wr(m,U6+0x0c,0);wr(m,U6+0x10,0);wr(m,U6+0x14,0);
 wr(m,U6+8,(uint32_t)div);
 /* Enable TX before exposing alternate function, leave PA12 untouched. */
 wr(m,U6+0x0c,0x2008);
 mod(m,PA+4,1u<<11,0);
 mod(m,PA+0x0c,3u<<22,1u<<22);
 mod(m,PA+8,3u<<22,2u<<22);
 mod(m,PA+0x24,15u<<12,8u<<12);
 mod(m,PA,3u<<22,2u<<22);
 if(rd(m,U6+8)!=(uint32_t)div||rd(m,U6+0x0c)!=0x2008||
    (rd(m,PA+0x24)&(15u<<12))!=(8u<<12)||
    (rd(m,PA)&(3u<<22))!=(2u<<22))return -1;
 u->clock_hz=pclk;u->baud=baud;u->ready=1;return 0;
}
size_t bsp_uart6_drain(bsp_uart *u,diag_log *l,size_t budget){
 if(!u->ready)return 0;
 if(budget>128)budget=128;
 size_t sent=0;
 while(sent<budget){
  const uint8_t *p;
  if(!diag_log_peek(l,&p)||!(rd(u->io,U6)&0x80u))break;
  wr(u->io,U6+4,*p);diag_log_consume(l,1);sent++;
 }
 return sent;
}

size_t bsp_uart6_write(bsp_uart *u,const uint8_t *p,size_t n){
 if(!u->ready||!p)return 0;
 if(n>128)n=128;
 size_t sent=0;
 while(sent<n&&(rd(u->io,U6)&0x80u)){wr(u->io,U6+4,p[sent]);sent++;}
 return sent;
}
int bsp_uart6_idle(const bsp_uart *u){return !u->ready||(rd(u->io,U6)&0x40u)!=0;}
