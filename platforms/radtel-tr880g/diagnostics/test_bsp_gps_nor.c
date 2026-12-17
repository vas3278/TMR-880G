#include "bsp_gps.h"
#include "bsp_nor_id.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define CRM 0x40023800u
#define PA 0x40020000u
#define PB 0x40020400u
#define U 0x40004400u
static struct {
 uint32_t crm[64],pa[16],pb[16],uart[8];
 uint8_t input[256];unsigned head,tail;
 unsigned errors,cs,sck,mosi,edges,command,delays,address;
} f;
static uint32_t *reg(uint32_t a){
 if(a>=CRM&&a<CRM+256)return &f.crm[(a-CRM)/4];
 if(a>=PA&&a<PA+64)return &f.pa[(a-PA)/4];
 if(a>=PB&&a<PB+64)return &f.pb[(a-PB)/4];
 assert(a>=U&&a<U+32);return &f.uart[(a-U)/4];
}
static uint32_t rd(void *ctx,uint32_t a){
 (void)ctx;
 if(a==U)return f.head!=f.tail?0x20u:0;
 if(a==U+4)return f.head!=f.tail?f.input[f.tail++]:0;
 if(a==PB+0x10){
  static const uint8_t id[]={0xef,0x40,0x16};
  assert(!f.cs);
  if(f.command==0x9f){assert(f.edges>=9&&f.edges<=32);unsigned i=f.edges-9;return ((id[i/8]>>(7-i%8))&1u)<<14;}
  assert(f.command==3&&f.edges>=33&&f.edges<=48&&f.address==0x1020u);
  unsigned i=f.edges-33;const uint8_t bytes[]={0x9a,0x5c};return ((bytes[i/8]>>(7-i%8))&1u)<<14;
 }
 return *reg(a);
}
static void wr(void *ctx,uint32_t a,uint32_t v){
 (void)ctx;
 if(a==U+0xc)assert(!(v&8u)); /* no UART TX enable */
 assert(a!=U+4);
 if(a==PB+0x18||a==PB+0x28){
  unsigned hi=a==PB+0x18;
  if(v&(1u<<12)){f.cs=hi;if(!hi){f.edges=0;f.command=0;f.address=0;}}
  if(v&(1u<<15))f.mosi=hi;
  if(v&(1u<<13)){
   if(hi&&!f.sck&&!f.cs){f.edges++;if(f.edges<=8)f.command=(f.command<<1)|f.mosi;else if(f.command==3&&f.edges<=32)f.address=(f.address<<1)|f.mosi;}
   f.sck=hi;
  }
 }
 *reg(a)=v;
}
static void delay(void *ctx,unsigned us){(void)ctx;assert(us==2);f.delays++;}
static const bsp_mmio io={0,rd,wr};
static diag_stream stream;static diag_log logbuf;static bsp_gps g;
static void reset(void){
 memset(&f,0,sizeof f);memset(&stream,0,sizeof stream);memset(&logbuf,0,sizeof logbuf);
 f.crm[0x30/4]=0x27;f.crm[0x20/4]=0x4000;f.cs=1;
 f.pa[0]=0x12345678;f.pa[0x20/4]=0x12345678;f.crm[0x68/4]=0xffff;
}
static void feed(void){
 const char *body="GPRMC,123456,A";
 unsigned sum=0;for(const char *p=body;*p;p++)sum^=(unsigned char)*p;
 char s[64];int n=snprintf(s,sizeof s,"$%s*%02X\r\n",body,sum);
 assert(n>0&&n<64);
 for(unsigned i=0;i<3;i++){memcpy(f.input+f.head,s,(size_t)n);f.head+=(unsigned)n;}
}
int main(void){
 reset();uint32_t pa2=f.pa[0]&0x30u,mux2=f.pa[0x20/4]&0xf00u;
 assert(!bsp_gps_init(&g,&io,&stream,&logbuf,37500000u,0));
 assert(f.uart[3]==0x2004&&g.baud==9600&&f.uart[2]==3906);
 assert((f.pa[0]&0x30u)==pa2&&(f.pa[0x20/4]&0xf00u)==mux2);
 assert((f.crm[0x68/4]&12u)==0);
 feed();for(unsigned i=0;i<32;i++)assert(!bsp_gps_poll(&g,i*10));
 assert(g.locked&&stream.gps.valid==3&&g.bytes==f.head&&g.raw_lost==0);
 assert(!bsp_gps_poll(&g,10000)&&g.baud==9600);
 reset();assert(!bsp_gps_init(&g,&io,&stream,&logbuf,4000000u,0));
 assert(!bsp_gps_poll(&g,6000)&&g.baud==4800&&!g.locked);
 reset();assert(!bsp_gps_init(&g,&io,&stream,0,4000000u,0));
 feed();for(unsigned i=0;i<32;i++)assert(!bsp_gps_poll(&g,i*10));
 assert(g.locked&&stream.gps.valid==3&&!g.raw_n&&!logbuf.used);
 assert(!bsp_gps_poll(&g,10000)&&!logbuf.used);
 reset();f.pa[0x1c/4]=0x10008;assert(bsp_gps_init(&g,&io,&stream,&logbuf,4000000,0)==-3);
 reset();uint8_t id[3]={0};assert(!bsp_nor_id(&io,delay,id));
 assert(f.cs&&f.edges==32&&f.command==0x9f&&id[0]==0xef&&id[1]==0x40&&id[2]==0x16);
 assert(f.crm[0x20/4]==0x4000&&!(f.crm[0x40/4]&0x4000));
 uint8_t data[2];assert(!bsp_nor_read_cal(&io,delay,0x1020,data,2)&&f.cs&&f.edges==48&&f.command==3&&f.address==0x1020&&data[0]==0x9a&&data[1]==0x5c);
 assert(bsp_nor_read_cal(&io,delay,0x1fff,data,2)<0&&f.cs);
 assert(bsp_nor_read_cal(&io,delay,0x1000,data,33)<0&&f.cs);
 reset();f.pb[0x1c/4]=0x11000;assert(bsp_nor_id(&io,delay,id)==-3&&f.edges==0);
 puts("PASS: GPS RX-only, baud detection, raw byte accounting, PA2 untouched; NOR JEDEC read only, lock rejection");
}
