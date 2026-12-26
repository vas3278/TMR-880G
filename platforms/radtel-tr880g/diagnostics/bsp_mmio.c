#include "bsp_mmio.h"
#define CRM 0x40023800u
static uint32_t rd(const bsp_mmio *m,uint32_t a){return m->read(m->ctx,a);}
static void wr(const bsp_mmio *m,uint32_t a,uint32_t v){m->write(m->ctx,a,v);}
static void change(const bsp_mmio *m,uint32_t a,uint32_t mask,uint32_t v){wr(m,a,(rd(m,a)&~mask)|(v&mask));}
static uint32_t port(unsigned p){return 0x40020000u+0x400u*p;}
static uint16_t allowed(unsigned p){switch(p){case 0:return 0x10;case 1:return 0x800;case 2:return 0x8030;case 5:return 0x100;default:return 0;}}
static uint32_t fields(uint16_t mask,unsigned v){uint32_t x=0;for(unsigned i=0;i<16;i++)if(mask&(1u<<i))x|=(uint32_t)v<<(2*i);return x;}
int bsp_mmio_check_low(const bsp_mmio *m,unsigned p,uint16_t mask){
 if(!mask||(mask&~allowed(p)))return -1;
 uint32_t a=port(p),f=fields(mask,3);
 if((rd(m,CRM+0x30)&(1u<<p))==0)return -1;
 return ((rd(m,a+0x14)&mask)||(rd(m,a+4)&mask)||(rd(m,a+12)&f)||((rd(m,a)&f)!=fields(mask,1))||((rd(m,a+8)&f)!=fields(mask,2)))?-1:0;
}
int bsp_mmio_low(const bsp_mmio *m,unsigned p,uint16_t mask){
 if(!mask||(mask&~allowed(p)))return -1;
 uint32_t a=port(p),f=fields(mask,3);
 if(rd(m,CRM+0x70)&1u)return -1;
 change(m,CRM+0x30,1u<<p,1u<<p);
 if(!(rd(m,CRM+0x30)&(1u<<p)))return -1;
 uint32_t lock=rd(m,a+0x1c);
 if((lock&0x10000u)&&(lock&mask))return -1;
 wr(m,a+0x28,mask);
 change(m,a+4,mask,0);
 change(m,a+12,f,0);
 change(m,a+8,f,fields(mask,2));
 change(m,a,f,fields(mask,1));
 return bsp_mmio_check_low(m,p,mask);
}
int bsp_mmio_stop_masters(const bsp_mmio *m){
 static const uint32_t off[]={0x30,0x34,0x40},rst[]={0x10,0x14,0x20},mask[]={0x01400000,0x80,0xc000};
 for(unsigned i=0;i<3;i++){change(m,CRM+off[i],mask[i],0);change(m,CRM+rst[i],mask[i],mask[i]);}
 for(unsigned i=0;i<3;i++)if((rd(m,CRM+off[i])&mask[i])||(rd(m,CRM+rst[i])&mask[i])!=mask[i])return -1;
 return 0;
}
