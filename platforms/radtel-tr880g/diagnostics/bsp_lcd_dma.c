/* AT32F423 SPI3 TX, DMA1 CH3, DMAMUX request 15. Exclusive ownership
 * of DMA1 from early reset. DMA2, SPI2/NOR and all RF pins untouched.
 * Mode 0, 8-bit, MSB first, half-duplex TX, software NSS and GPIO CS.
 * No interrupt, spin-wait or buffer reuse before confirmed completion. */
#include "bsp_lcd_dma.h"
#include <string.h>
#define CRM 0x40023800u
#define PA 0x40020000u
#define PB 0x40020400u
#define PC 0x40020800u
#define SPI 0x40003c00u
#define DMA 0x40026000u
#define CH (DMA+0x30u)
#define DMA_GATE (1u<<22)
#define SPI_GATE (1u<<15)
#define SPI_CFG 0xc344u
#define FLAGS 0xf00u
#define DONE 0x200u
#define ERROR 0x800u
enum {IDLE,HEADER,TRANSFER,DRAIN,FAILED};
static uint32_t rd(const bsp_lcd_dma *d,uint32_t a){return d->m->read(d->m->ctx,a);}
static void wr(const bsp_lcd_dma *d,uint32_t a,uint32_t v){d->m->write(d->m->ctx,a,v);}
static void mod(const bsp_lcd_dma *d,uint32_t a,uint32_t mask,uint32_t v){wr(d,a,(rd(d,a)&~mask)|(v&mask));}
static void barrier(void){
#if defined(__arm__) || defined(__thumb__)
 __asm volatile("dmb sy" ::: "memory");
#endif
}
static int fail(bsp_lcd_dma *d,int e){
 /* Fatal means static source buffers remain reserved until reboot. */
 wr(d,SPI+4,0);mod(d,CH,1,0);wr(d,PA+0x18,1u<<15);
 mod(d,SPI,1u<<6,0);d->state=FAILED;d->fault=e;return e;
}
int bsp_lcd_dma_init(bsp_lcd_dma *d,const bsp_mmio *m){
 memset(d,0,sizeof *d);d->m=m;
 if(!m||!m->read||!m->write)return -1;
 /* Both owned blocks must still be held in reset by verified startup. */
 if((rd(d,CRM+0x30)&DMA_GATE)||!(rd(d,CRM+0x10)&DMA_GATE)||
    (rd(d,CRM+0x40)&SPI_GATE)||!(rd(d,CRM+0x20)&SPI_GATE))return -2;
 if((rd(d,PB+0x1c)&0x10000u)&&(rd(d,PB+0x1c)&0x28u))return -3;
 wr(d,PA+0x18,1u<<15);
 mod(d,CRM+0x30,DMA_GATE,DMA_GATE);mod(d,CRM+0x10,DMA_GATE,0);
 mod(d,CRM+0x40,SPI_GATE,SPI_GATE);mod(d,CRM+0x20,SPI_GATE,0);
 if(!(rd(d,CRM+0x30)&DMA_GATE)||(rd(d,CRM+0x10)&DMA_GATE)||
    !(rd(d,CRM+0x40)&SPI_GATE)||(rd(d,CRM+0x20)&SPI_GATE))return -4;
 for(unsigned i=0;i<7;i++)if(rd(d,DMA+8+20*i)&1u)return -5;
 mod(d,DMA+0x100,1,1);wr(d,DMA+0x10c,15);wr(d,DMA+4,FLAGS);
 if(!(rd(d,DMA+0x100)&1)||rd(d,DMA+0x10c)!=15)return -6;
 wr(d,SPI+4,0);wr(d,SPI+0x1c,0);wr(d,SPI,SPI_CFG&~0x40u);
 /* PB3 SCK and PB5 MOSI AF6; expose mux while SPI disabled, CS high. */
 mod(d,PB+4,0x28,0);mod(d,PB+8,0xcc0,0x440);
 mod(d,PB+12,0xcc0,0);mod(d,PB+0x20,0xf0f000,0x606000);
 mod(d,PB,0xcc0,0x880);
 if((rd(d,PB)&0xcc0)!=0x880||(rd(d,PB+0x20)&0xf0f000)!=0x606000)return -7;
 wr(d,SPI,SPI_CFG);if(rd(d,SPI)!=SPI_CFG)return -8;
 d->state=IDLE;return 0;
}
int bsp_lcd_dma_start(void *ctx,lcdq_rect r,const uint8_t *src,size_t n,uint32_t now){
 bsp_lcd_dma *d=ctx;
 if(d->fault)return d->fault;
 if(d->state!=IDLE||!src||!r.w||!r.h||r.x>=240||r.y>=320||
    r.w>240-r.x||r.h>320-r.y||r.h>LCDQ_ROWS||n!=(size_t)r.w*r.h*2u||n>LCDQ_BYTES)return -9;
#if defined(__arm__) || defined(__thumb__)
 uintptr_t a=(uintptr_t)src;if(a<0x20000000u||a>0x2000c000u-n)return -10;
#endif
 if((rd(d,CH)&1)||(rd(d,SPI+4)&2))return fail(d,-11);
 unsigned xe=r.x+r.w-1,ye=r.y+r.h-1;
 uint8_t head[]={0x2a,(uint8_t)(r.x>>8),(uint8_t)r.x,(uint8_t)(xe>>8),(uint8_t)xe,
  0x2b,(uint8_t)(r.y>>8),(uint8_t)r.y,(uint8_t)(ye>>8),(uint8_t)ye,0x2c};
 memcpy(d->header,head,sizeof head);d->pos=0;d->source=src;d->bytes=(uint16_t)n;
 d->started=now;d->state=HEADER;wr(d,PC+0x28,1u<<13);wr(d,PA+0x28,1u<<15);
 return 0;
}
int bsp_lcd_dma_poll(void *ctx,uint32_t now){
 bsp_lcd_dma *d=ctx;
 if(d->fault)return d->fault;
 if(d->state==IDLE)return 1;
 if(now-d->started>=250u)return fail(d,-12);
 uint32_t sts=rd(d,SPI+8);
 if(sts&0x78u)return fail(d,-13);
 if(d->state==HEADER){
  if((sts&0x82u)!=2u)return 0;
  if(d->pos<sizeof d->header){
   unsigned i=d->pos++;
   wr(d,PC+((i==0||i==5||i==10)?0x28u:0x18u),1u<<13);
   wr(d,SPI+0x0c,d->header[i]);return 0;
  }
  wr(d,PC+0x18,1u<<13);
  wr(d,DMA+4,FLAGS);wr(d,CH+8,SPI+0x0c);
  wr(d,CH+12,(uint32_t)(uintptr_t)d->source);wr(d,CH+4,d->bytes);
  barrier();wr(d,CH,0x91u);wr(d,SPI+4,2u);
  d->state=TRANSFER;return 0;
 }
 if(d->state==TRANSFER){
  uint32_t f=rd(d,DMA);
  if(f&ERROR)return fail(d,-14);
  if(!(f&DONE))return 0;
  if(rd(d,CH+4)&0xffffu)return fail(d,-15);
  wr(d,SPI+4,0);mod(d,CH,1,0);d->state=DRAIN;return 0;
 }
 if(d->state==DRAIN){
  if((rd(d,CH)&1u)||(sts&0x82u)!=2u)return 0;
  wr(d,DMA+4,FLAGS);barrier();wr(d,PA+0x18,1u<<15);
  d->source=0;d->state=IDLE;return 1;
 }
 return fail(d,-16);
}

/* Only when queue empty, wire idle, and all owned DMA channels disabled. */
int bsp_lcd_dma_suspend(bsp_lcd_dma *d){
 if(!d->m||d->fault||d->state!=IDLE||(rd(d,SPI+8)&0x82u)!=2u||rd(d,SPI+4)&2u)return -1;
 for(unsigned i=0;i<7;i++)if(rd(d,DMA+8+20*i)&1u)return -2;
 wr(d,PA+0x18,1u<<15);wr(d,SPI,0);wr(d,SPI+4,0);
 mod(d,CRM+0x20,SPI_GATE,SPI_GATE);mod(d,CRM+0x40,SPI_GATE,0);
 mod(d,CRM+0x10,DMA_GATE,DMA_GATE);mod(d,CRM+0x30,DMA_GATE,0);
 return ((rd(d,CRM+0x20)&SPI_GATE)!=SPI_GATE||(rd(d,CRM+0x40)&SPI_GATE)||
         (rd(d,CRM+0x10)&DMA_GATE)!=DMA_GATE||(rd(d,CRM+0x30)&DMA_GATE))?-3:0;
}
int bsp_lcd_dma_divider(bsp_lcd_dma *d,unsigned div){
 if(d->fault||d->state!=IDLE||(rd(d,SPI+8)&0x82u)!=2u||(rd(d,CH)&1u)||(rd(d,SPI+4)&2u))return -1;
 if(div!=2&&div!=4)return -2;
 uint32_t cfg=SPI_CFG|(div==4?8u:0);
 wr(d,SPI,cfg&~0x40u);wr(d,SPI,cfg);
 return rd(d,SPI)==cfg?0:-3;
}
