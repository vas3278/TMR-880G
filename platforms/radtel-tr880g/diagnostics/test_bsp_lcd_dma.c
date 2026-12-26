#include "bsp_lcd_dma.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define CRM 0x40023800u
#define PA 0x40020000u
#define PB 0x40020400u
#define PC 0x40020800u
#define SPI 0x40003c00u
#define DMA 0x40026000u
#define CH (DMA+0x30u)
static struct {uint32_t crm[64],gpio[3][16],spi[16],dma[96];uint8_t wire[16],dc[16];unsigned n,cs;} f;
static uint32_t *reg(uint32_t a){
 if(a>=CRM&&a<CRM+256)return &f.crm[(a-CRM)/4];
 if(a>=PA&&a<PC+64){unsigned i=(a-PA)/1024,o=(a-PA)%1024;assert(i<3&&o<64);return &f.gpio[i][o/4];}
 if(a>=SPI&&a<SPI+64)return &f.spi[(a-SPI)/4];
 if(a>=DMA&&a<DMA+384)return &f.dma[(a-DMA)/4];
 assert(0);return &f.crm[0];
}
static uint32_t read(void *ctx,uint32_t a){(void)ctx;return *reg(a);}
static void write(void *ctx,uint32_t a,uint32_t v){
 (void)ctx;
 if(a==DMA+4){f.dma[0]&=~v;return;}
 if(a==PA+0x18&&(v&(1u<<15)))f.cs=1;
 if(a==PA+0x28&&(v&(1u<<15)))f.cs=0;
 if(a==PC+0x18)f.gpio[2][5]|=v;
 if(a==PC+0x28)f.gpio[2][5]&=~v;
 if(a==SPI+0x0c){assert(!f.cs&&f.n<sizeof f.wire);f.wire[f.n]=(uint8_t)v;f.dc[f.n++]=(f.gpio[2][5]>>13)&1;}
 *reg(a)=v;
}
static const bsp_mmio io={0,read,write};
static bsp_lcd_dma d;static uint8_t pixels[16];
static void init(void){
 memset(&f,0,sizeof f);f.crm[0x10/4]=0x01400000;f.crm[0x20/4]=0xc000;
 f.crm[0x30/4]=0x2f;f.spi[2]=2;
 assert(!bsp_lcd_dma_init(&d,&io));
 assert(f.crm[0x10/4]==0x01000000&&f.crm[0x20/4]==0x4000);
 assert(f.crm[0x30/4]==0x0040002f&&f.crm[0x40/4]==0x8000);
 assert(f.dma[0x10c/4]==15&&f.spi[0]==0xc344&&f.cs);
}
static void launch(void){
 assert(!bsp_lcd_dma_start(&d,(lcdq_rect){5,7,4,2},pixels,sizeof pixels,0));
 f.spi[2]=0x82;assert(!bsp_lcd_dma_poll(&d,1)&&f.n==0);
 f.spi[2]=2;for(unsigned i=0;i<12;i++)assert(!bsp_lcd_dma_poll(&d,2+i));
 const uint8_t expected[]={0x2a,0,5,0,8,0x2b,0,7,0,8,0x2c};
 assert(f.n==11&&!memcmp(f.wire,expected,11));
 for(unsigned i=0;i<11;i++)assert(f.dc[i]==(i!=0&&i!=5&&i!=10));
 assert(!f.cs&&f.spi[1]==2&&f.dma[0x30/4]==0x91&&f.dma[0x34/4]==16&&f.dma[0x38/4]==SPI+0x0c);
}
int main(void){
 init();assert(!bsp_lcd_dma_divider(&d,4)&&f.spi[0]==0xc34c);assert(!bsp_lcd_dma_divider(&d,2));launch();
 assert(!bsp_lcd_dma_poll(&d,20)&&!f.cs);
 f.dma[0]=0x200;f.dma[0x34/4]=0;f.spi[2]=0x82;
 assert(!bsp_lcd_dma_poll(&d,21)&&!f.cs&&!(f.dma[0x30/4]&1)&&!f.spi[1]);
 assert(!bsp_lcd_dma_poll(&d,22)&&!f.cs);
 f.spi[2]=2;assert(bsp_lcd_dma_poll(&d,23)==1&&f.cs);
 assert(!bsp_lcd_dma_suspend(&d)&&f.crm[0x10/4]==0x01400000&&f.crm[0x20/4]==0xc000);
 assert(!bsp_lcd_dma_init(&d,&io));
 init();launch();f.dma[0]=0x800;
 assert(bsp_lcd_dma_poll(&d,25)==-14&&f.cs&&!f.spi[1]&&!(f.dma[0x30/4]&1));
 assert(bsp_lcd_dma_start(&d,(lcdq_rect){0,0,4,2},pixels,16,26)==-14);
 init();launch();assert(bsp_lcd_dma_poll(&d,250)==-12&&f.cs);
 puts("PASS: SPI3 mode0, DMA1 CH3 mux, DCS coordinates/DC, nonblocking busy, DMA TC then SPI idle, error/timeout");
}
