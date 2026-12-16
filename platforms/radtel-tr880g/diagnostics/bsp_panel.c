/* Experimental RT880G physical panel. Only mapped LCD and input pins.
 * SPI3 remains reset; bitbang the stock 4-wire DCS bus with manual CS.
 * No RF enable, NOR command, or persistent write. */
#include "bsp_panel.h"
#include "bsp_target.h"
#include "diag_tft.h"
#include <stdio.h>
#define PA 0x40020000u
#define PB 0x40020400u
#define PC 0x40020800u
#define PD 0x40020c00u
#define CRM 0x40023800u
#define ADC 0x40012000u
#ifdef BSP_PANEL_HOST_TEST
static uint32_t rd(uint32_t a){return bsp_target_mmio.read(bsp_target_mmio.ctx,a);}
static void wr(uint32_t a,uint32_t v){bsp_target_mmio.write(bsp_target_mmio.ctx,a,v);}
#else
static uint32_t rd(uint32_t a){return *(volatile uint32_t *)(uintptr_t)a;}
static void wr(uint32_t a,uint32_t v){*(volatile uint32_t *)(uintptr_t)a=v;}
#endif
/* Replace only bits owned by mask. Use set_bits for clock/reset requests. */
static void mod(uint32_t a,uint32_t mask,uint32_t v){wr(a,(rd(a)&~mask)|(v&mask));}
static void set_bits(uint32_t a,uint32_t bits){mod(a,bits,bits);}
static int unlocked(uint32_t p,unsigned n){uint32_t l=rd(p+0x1c);return !(l&0x10000u)||!(l&(1u<<n));}
static void pin(uint32_t p,unsigned n,int high){wr(p+(high?0x18u:0x28u),1u<<n);}
static int setup(uint32_t p,unsigned n,unsigned mode,unsigned pull,unsigned od,int high){
 if(!unlocked(p,n))return -1;
 unsigned f=3u<<(2*n),mask=1u<<n;
 /* Input and analog modes do not need output-type/drive verification.
    Release a column to input before changing its drive configuration. */
 if(mode==1){mod(p,f,0);pin(p,n,high);mod(p+4,mask,od?mask:0);mod(p+8,f,2u<<(2*n));}
 mod(p+12,f,pull<<(2*n));mod(p,f,mode<<(2*n));
 if((rd(p)&f)!=(mode<<(2*n)))return -2;
 if((rd(p+12)&f)!=(pull<<(2*n)))return -3;
 if(mode==1&&(rd(p+4)&mask)!=(od?mask:0))return -4;
 return 0;
}
static int wd(void){return bsp_watchdog_reload(&bsp_target_mmio);}
static int pause_ms(unsigned ms){while(ms--){for(unsigned n=0;n<8000;n++)__asm volatile("nop");if(wd())return -1;}return 0;}
static void byte(uint8_t v){
 for(unsigned n=0;n<8;n++){pin(PB,3,0);pin(PB,5,(v&0x80)!=0);pin(PB,3,1);v<<=1;}
 pin(PB,3,0);
}
static int command(void *ctx,uint8_t c,const uint8_t *d,size_t n){
 (void)ctx;pin(PA,15,0);pin(PC,13,0);byte(c);pin(PC,13,1);
 for(size_t i=0;i<n;i++)byte(d[i]);
 pin(PA,15,1);return wd();
}
static int pixels(void *ctx,const uint8_t *d,size_t n){
 (void)ctx;pin(PC,13,1);pin(PA,15,0);
 for(size_t i=0;i<n;i++)byte(d[i]);
 pin(PA,15,1);return wd();
}
static int solid(unsigned x,unsigned y,unsigned w,unsigned h,uint16_t c){return diag_tft_solid(command,pixels,0,x,y,w,h,c);}
static int cmd(uint8_t c,const uint8_t *d,size_t n){return command(0,c,d,n);}
int bsp_panel_init(void){
 if((rd(CRM+0x40)&0xc000u)||(rd(CRM+0x20)&0xc000u)!=0xc000u)return -1;
 if(setup(PA,15,1,0,0,1)||setup(PB,3,1,0,0,0)||setup(PB,5,1,0,0,0)||
    setup(PC,13,1,0,0,1)||setup(PC,14,1,0,0,1)||setup(PA,4,1,0,0,0))return -1;
 if(pause_ms(5))return -1;
 pin(PC,14,0);if(pause_ms(20))return -1;pin(PC,14,1);if(pause_ms(120))return -1;
 if(cmd(0x11,0,0)||pause_ms(120))return -1;
 static const uint8_t seq[]={0x36,1,0x08,0x3a,1,0x05,0xb2,5,0x0c,0x0c,0,0x33,0x33,
  0xb7,1,0x35,0xbb,1,0x2b,0xc0,1,0x2c,0xc2,1,1,0xc3,1,0x23,0xc4,1,0x20,
  0xc6,1,0x0f,0xd0,2,0xa4,0xa1,0x29,0};
 for(unsigned i=0;i<sizeof seq;){uint8_t c=seq[i++],n=seq[i++];if(cmd(c,seq+i,n))return -1;i+=n;}
 /* Visible RGB stripes immediately, then dark test area. */
 pin(PA,4,1);
 if(solid(0,0,80,24,0xf800)||solid(80,0,80,24,0x07e0)||solid(160,0,80,24,0x001f))return -1;
 return solid(0,24,240,296,0x0000);
}
static const unsigned cols[]={10,2,1,0};
int bsp_panel_keys_init(void){
 set_bits(CRM+0x30,14u);if((rd(CRM+0x30)&14)!=14)return -100;
 /* Distinct negative codes identify pin and rejection reason. */
 for(unsigned i=0;i<4;i++){int e=setup(PB,cols[i],1,0,1,1);if(e)return -200-(int)(10*cols[i])+e;}
 for(unsigned i=10;i<=12;i++){int e=setup(PC,i,0,1,0,1);if(e)return -400-(int)(10*i)+e;}
 int e=setup(PD,2,0,1,0,1);return e?-600-20+e:0;
}
int bsp_panel_ptt_init(void){return setup(PB,6,0,1,0,1);}
unsigned bsp_panel_ptt(void){return (~rd(PB+0x10)>>6)&1u;}
/* HICK8 bench: at least 1600 core cycles (nominal 200 us) for each
 * release/select phase. Loop overhead only lengthens the interval.
 * All columns remain open drain; never drive a high level against a key. */
#define KEY_SETTLE_CYCLES 1600u
#ifdef BSP_PANEL_HOST_TEST
extern void bsp_panel_test_settle(unsigned cycles);
#endif
static void key_settle(void){
#ifdef BSP_PANEL_HOST_TEST
 bsp_panel_test_settle(KEY_SETTLE_CYCLES);
#else
 for(unsigned n=0;n<KEY_SETTLE_CYCLES;n++)__asm volatile("nop");
#endif
}
static unsigned key_rows_low(void){
 unsigned rows=(~rd(PC+0x10)>>10)&7u;
 return rows|(((~rd(PD+0x10)>>2)&1u)<<3);
}
static int key_release(void){
 wr(PB+0x18,0x407u);key_settle();
 /* A low row with all columns released is not a valid key observation. */
 unsigned low=key_rows_low();return low?-(int)(0x100u|low):0;
}
static int key_pass(unsigned reverse,uint16_t *value){
 uint16_t m=0;
 for(unsigned i=0;i<4;i++){
  unsigned c=reverse?3-i:i;
  pin(PB,cols[c],0);key_settle();
  m|=(uint16_t)(key_rows_low()<<(4*c));
  int e=key_release();if(e)return e;
 }
 *value=m;return 0;
}
int bsp_panel_scan(uint16_t *matrix,unsigned *ptt){
 uint16_t a=0,b=0;
 int e=key_release();
 if(!e)e=key_pass(0,&a);
 if(!e&&a)e=key_pass(1,&b);
 if(!e&&a!=b)e=-512;
 /* On error leave output matrix unchanged; caller must not fake release. */
 wr(PB+0x18,0x407u);
 *ptt=bsp_panel_ptt();
 if(!e)*matrix=a;
 return e;
}
static int wait_mask(uint32_t a,unsigned mask,unsigned value){
 for(unsigned n=0;n<50000;n++)if((rd(a)&mask)==value)return 0;
 return -1;
}
int bsp_panel_adc_init(void){
 int e=setup(PC,2,3,0,0,0);if(e)return -20+e;
 set_bits(CRM+0x44,1u<<8);if(!(rd(CRM+0x44)&(1u<<8)))return -30;
 mod(CRM+0xa0,1u<<15,0); /* ADC source HCLK */
 set_bits(CRM+0x24,1u<<8);
 if(!(rd(CRM+0x24)&(1u<<8)))return -35;
 mod(CRM+0x24,1u<<8,0);
 if(rd(CRM+0x24)&(1u<<8))return -36;
 mod(0x40012304u,(15u<<16)|(1u<<23),14u<<16); /* HCLK/16 */
 wr(ADC+8,0);wr(ADC+4,0);wr(ADC+0x0c,7u<<6);wr(ADC+0x2c,0);
 wr(ADC+0x30,0);wr(ADC+0x34,12);wr(ADC+0x80,0);
 wr(ADC+0xd0,9); /* Mandatory SDK adc_base_config MISC=9 */
 if(rd(ADC+0xd0)!=9)return -31;
 wr(ADC,~0x3fu);wr(ADC+8,1);
 if(wait_mask(ADC,0x40,0x40)){wr(ADC+8,0);return -32;}
 wr(ADC+8,9);if(wait_mask(ADC+8,8,0)){wr(ADC+8,0);return -33;}
 wr(ADC+8,5);if(wait_mask(ADC+8,4,0)){wr(ADC+8,0);return -34;}
 return 0;
}
int bsp_panel_adc(unsigned *raw){
 if(rd(ADC+8)!=1||rd(ADC+0x34)!=12)return -1;
 wr(ADC,~0x3fu);wr(ADC+8,1u|(1u<<30));
 if(wait_mask(ADC,2,2)){wr(ADC+8,0);return -2;}
 if(rd(ADC)&32u){wr(ADC+8,0);return -3;}
 *raw=rd(ADC+0x4c);if(*raw>4095u||rd(ADC+8)!=1){wr(ADC+8,0);return -4;}return 0;
}
/* Compact 5x7 glyphs as rows; renderer streams rows, X first (portrait MADCTL 08). */
static unsigned glyph(char c,unsigned y){
 static const uint8_t dig[10][7]={{14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},{30,1,1,14,1,1,30},{2,6,10,18,31,2,2},{31,16,16,30,1,1,30},{14,16,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},{14,17,17,15,1,1,14}};
 static const char letters[]="ABCD EFGHIKLMNOPRSTUWXY";
 static const uint8_t alpha[][7]={{14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},{30,17,17,17,17,17,30},{0,0,0,0,0,0,0},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},{14,17,16,23,17,17,15},{17,17,17,31,17,17,17},{14,4,4,4,4,4,14},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},{17,27,21,21,17,17,17},{17,25,21,19,17,17,17},{14,17,17,17,17,17,14},{30,17,17,30,16,16,16},{30,17,17,30,20,18,17},{15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},{17,17,10,4,4,4,4}};
 if(c>='0'&&c<='9')return dig[c-'0'][y];
 if(c=='*'){static const uint8_t a[]={0,21,14,31,14,21,0};return a[y];}
 if(c=='#'){static const uint8_t a[]={10,10,31,10,31,10,10};return a[y];}
 for(unsigned i=0;i<sizeof letters-1;i++)if(c==letters[i])return alpha[i][y];
 return 0;
}
static int tile(unsigned x,unsigned y,unsigned w,unsigned h,uint16_t bg,const char *label){
 unsigned len=0;while(label[len]&&len<18)len++;
 unsigned start=w>len*12?(w-len*12)/2:0,top=h>14?(h-14)/2:0;
 if(diag_tft_window(command,0,x,y,w,h))return -1;
 uint8_t buf[128];unsigned used=0;
 for(unsigned yy=0;yy<h;yy++)for(unsigned xx=0;xx<w;xx++){
  uint16_t color=bg;
  if(xx>=start&&yy>=top&&yy<top+14){unsigned a=(xx-start)/12,b=(xx-start)%12;
   if(a<len&&b<10&&(glyph(label[a],(yy-top)/2)&(16u>>(b/2))))color=0xffff;}
  buf[used++]=(uint8_t)(color>>8);buf[used++]=(uint8_t)color;
  if(used==sizeof buf){if(pixels(0,buf,used))return -1;used=0;}
 }
 return used?pixels(0,buf,used):0;
}
int bsp_panel_draw(unsigned cell,int down,int seen){
 static const char *const labels[]={"0","1","2","3","4","5","6","7","8","9","MENU","UP","DOWN","EXIT","*","#","PTT","SIDE2","SIDE1","ALARM"};
 if(cell>=20)return -1;
 return tile((cell%4)*60+1,60+(cell/4)*42,58,40,down?0x07e0:seen?0x03e0:0x2104,labels[cell]);
}
int bsp_panel_status(unsigned rf_ok,unsigned keys_ok,unsigned adc_ok){
 if(tile(0,26,240,32,rf_ok?0x0320:0x7800,rf_ok?"RF READ OK TX OFF":"RF FAIL TX OFF"))return -1;
 return tile(0,272,240,22,0x0010,keys_ok?(adc_ok?"KEYS ADC OK":"KEYS ADC FAIL"):"KEYS FAIL");
}
int bsp_panel_raw(unsigned raw){
 char s[20];snprintf(s,sizeof s,"ADC %04u",raw);
 return tile(0,296,240,24,0x0010,s);
}
