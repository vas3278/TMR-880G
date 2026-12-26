/* Read-only JEDEC 0x9F on known W25Q32 pins, SPI2 remains reset.
 * No WREN, erase, write, wake-up or configuration commands. */
#include "bsp_nor_id.h"
#define CRM 0x40023800u
#define PB 0x40020400u
static uint32_t rd(const bsp_mmio *m,uint32_t a){return m->read(m->ctx,a);}
static void wr(const bsp_mmio *m,uint32_t a,uint32_t v){m->write(m->ctx,a,v);}
static void mod(const bsp_mmio *m,uint32_t a,uint32_t mask,uint32_t v){wr(m,a,(rd(m,a)&~mask)|(v&mask));}
static void pin(const bsp_mmio *m,unsigned n,int high){wr(m,PB+(high?0x18u:0x28u),1u<<n);}
int bsp_nor_id(const bsp_mmio *m,void (*delay)(void *,unsigned),uint8_t id[3]){
 if(!m||!m->read||!m->write||!delay||!id)return -1;
 if((rd(m,CRM+0x40)&0x4000u)||!(rd(m,CRM+0x20)&0x4000u)||!(rd(m,CRM+0x30)&2u))return -2;
 uint32_t l=rd(m,PB+0x1c);if((l&0x10000u)&&(l&0xf000u))return -3;
 pin(m,12,1);pin(m,13,0);pin(m,15,0);
 mod(m,PB+4,0xf000u,0);mod(m,PB+12,0xff000000u,0);
 mod(m,PB+8,0xff000000u,0x8a000000u);
 mod(m,PB,0xff000000u,0x45000000u); /* CS12, SCK13, MOSI15 outputs; MISO14 input */
 if((rd(m,PB)&0xff000000u)!=0x45000000u)return -4;
 delay(m->ctx,2);pin(m,12,0);
 for(unsigned i=0;i<8;i++){pin(m,15,(0x9fu&(0x80u>>i))!=0);delay(m->ctx,2);pin(m,13,1);delay(m->ctx,2);pin(m,13,0);}
 pin(m,15,0);
 for(unsigned j=0;j<3;j++){unsigned v=0;for(unsigned i=0;i<8;i++){
  delay(m->ctx,2);pin(m,13,1);delay(m->ctx,2);v=(v<<1)|((rd(m,PB+0x10)>>14)&1u);pin(m,13,0);
 }id[j]=(uint8_t)v;}
 delay(m->ctx,2);pin(m,12,1);
 return (id[0]==0&&id[1]==0&&id[2]==0)||(id[0]==255&&id[1]==255&&id[2]==255)?-5:0;
}

/* Only the two stock tuning copies at 0/0x1000. No program/erase opcode. */
int bsp_nor_read_cal(const bsp_mmio *m,void (*delay)(void *,unsigned),uint32_t addr,uint8_t *out,size_t n){
 if(!m||!m->read||!m->write||!delay||!out||!n||n>32u||addr>=0x2000u||n>0x2000u-addr)return -1;
 if((rd(m,CRM+0x40)&0x4000u)||!(rd(m,CRM+0x20)&0x4000u)||!(rd(m,CRM+0x30)&2u))return -2;
 uint32_t l=rd(m,PB+0x1c);if((l&0x10000u)&&(l&0xf000u))return -3;
 if((rd(m,PB)&0xff000000u)!=0x45000000u)return -4; /* JEDEC init required */
 pin(m,12,1);pin(m,13,0);delay(m->ctx,2);pin(m,12,0);
 uint32_t cmd=0x03000000u|addr;
 for(unsigned i=0;i<32;i++){pin(m,15,(cmd&(0x80000000u>>i))!=0);delay(m->ctx,2);pin(m,13,1);delay(m->ctx,2);pin(m,13,0);}
 pin(m,15,0);
 for(size_t j=0;j<n;j++){unsigned v=0;for(unsigned i=0;i<8;i++){
  delay(m->ctx,2);pin(m,13,1);delay(m->ctx,2);v=(v<<1)|((rd(m,PB+0x10)>>14)&1u);pin(m,13,0);
 }out[j]=(uint8_t)v;}
 delay(m->ctx,2);pin(m,12,1);return 0;
}
