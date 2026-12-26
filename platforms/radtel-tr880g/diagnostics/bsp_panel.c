/* RT880G physical panel: proven GPIO reset/init commands, followed by
 * asynchronous SPI3/DMA RGB565 zones. No RF, NOR or persistent write. */
#include "bsp_panel.h"
#include "bsp_target.h"
#include "lcd_queue.h"
#include "bsp_lcd_dma.h"
#include <string.h>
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
static uint32_t panel_cycles_ms=8000u;
int bsp_panel_set_clock(uint32_t hz){if(hz!=8000000u&&hz!=24000000u&&hz!=48000000u&&hz!=72000000u&&hz!=96000000u&&hz!=120000000u&&hz!=135000000u&&hz!=150000000u)return -1;panel_cycles_ms=hz/1000u;return 0;}
static int pause_ms(unsigned ms){while(ms--){for(unsigned n=0;n<panel_cycles_ms;n++)__asm volatile("nop");if(wd())return -1;}return 0;}
static void byte(uint8_t v){
 for(unsigned n=0;n<8;n++){pin(PB,3,0);pin(PB,5,(v&0x80)!=0);pin(PB,3,1);v<<=1;}
 pin(PB,3,0);
}
static int command(void *ctx,uint8_t c,const uint8_t *d,size_t n){
 (void)ctx;pin(PA,15,0);pin(PC,13,0);byte(c);pin(PC,13,1);
 for(size_t i=0;i<n;i++)byte(d[i]);
 pin(PA,15,1);return wd();
}
static int cmd(uint8_t c,const uint8_t *d,size_t n){return command(0,c,d,n);}
static lcdq display;
static bsp_lcd_dma transport;
static void render_row(void *,unsigned,const uint8_t *,lcdq_rect,unsigned,uint8_t *);
int bsp_panel_resume(unsigned spi_div){
 int e=bsp_lcd_dma_init(&transport,&bsp_target_mmio);if(e)return -100+e;
 e=bsp_lcd_dma_divider(&transport,spi_div);if(e)return -120+e;
 lcdq_init(&display,(lcdq_bus){&transport,bsp_lcd_dma_start,bsp_lcd_dma_poll},render_row,0);
 pin(PA,4,1);return 0;
}
int bsp_panel_suspend(void){
 if(lcdq_pending(&display))return -1;
 int e=bsp_lcd_dma_suspend(&transport);if(e)return e;
 pin(PA,4,0);return 0;
}
int bsp_panel_init(void){
 if((rd(CRM+0x40)&0xc000u)||(rd(CRM+0x20)&0xc000u)!=0xc000u)return -1;
 if(setup(PA,15,1,0,0,1)||setup(PB,3,1,0,0,0)||setup(PB,5,1,0,0,0)||
    setup(PC,13,1,0,0,1)||setup(PC,14,1,0,0,1)||setup(PA,4,1,0,0,0))return -1;
 if(pause_ms(5))return -1;
 pin(PC,14,0);if(pause_ms(20))return -1;pin(PC,14,1);if(pause_ms(120))return -1;
 if(cmd(0x11,0,0)||pause_ms(120))return -1;
 static const uint8_t seq[]={0x36,1,0x00,0x3a,1,0x05,0xb2,5,0x0c,0x0c,0,0x33,0x33,
  0xb7,1,0x35,0xbb,1,0x2b,0xc0,1,0x2c,0xc2,1,1,0xc3,1,0x23,0xc4,1,0x20,
  0xc6,1,0x0f,0xd0,2,0xa4,0xa1,0x29,0};
 for(unsigned i=0;i<sizeof seq;){uint8_t c=seq[i++],n=seq[i++];if(cmd(c,seq+i,n))return -1;i+=n;}
 /* No blocking pixel transfer. Hand off to SPI3/DMA with CS high. */
 return bsp_panel_resume(2);
}
static const unsigned cols[]={10,2,1,0};
int bsp_panel_keys_init(void){
 set_bits(CRM+0x30,14u);if((rd(CRM+0x30)&14)!=14)return -100;
 /* Distinct negative codes identify pin and rejection reason. */
 for(unsigned i=0;i<4;i++){int e=setup(PB,cols[i],1,0,1,1);if(e)return -200-(int)(10*cols[i])+e;}
 for(unsigned i=10;i<=12;i++){int e=setup(PC,i,0,1,0,1);if(e)return -400-(int)(10*i)+e;}
 int e=setup(PD,2,0,1,0,1);if(e)return -600-20+e;
 /* PA9 is the verified stock keyboard light, independent of TFT PA4. */
 if(unlocked(PA,9))(void)setup(PA,9,1,0,0,1);
 return 0;
}
/* Related stock RT880 1.16 PA13=green, PA14=red, active high.
 * Both channels of D500 are independent. Never touch RF/PA gates. */
int bsp_panel_ais_led_init(void){
 if(!unlocked(PA,13)||!unlocked(PA,14))return -1;
 wr(PA+0x28,(1u<<13)|(1u<<14));
 if(setup(PA,13,1,0,0,0)||setup(PA,14,1,0,0,0))return -1;
 return (rd(PA+0x14)&0x6000u)?-1:0;
}
int bsp_panel_ais_led(unsigned color){
 if(color>2||(rd(PA)&0x3c000000u)!=0x14000000u)return -1;
 unsigned want=color==1?0x2000u:color==2?0x6000u:0;
 if((rd(PA+0x14)&0x6000u)==want)return 0;
 wr(PA+0x28,0x6000u);
 if(rd(PA+0x14)&0x6000u)return -1;
 if(want)wr(PA+0x18,want);
 return (rd(PA+0x14)&0x6000u)!=want?-1:0;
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

/* Cooperative scanner: full forward sweep, then recheck only the
 * candidate column after the all-released check. A full reverse sweep
 * unnecessarily doubled key latency. Keep the 1 ms electrical settling
 * and reject multi-key/unstable observations. Return 0 pending, 1 valid,
 * <0 reject without changing the last qualified output. */
enum {KS_IDLE,KS_RELEASE,KS_SELECTED};
static struct {uint32_t due;uint16_t forward,pass;uint8_t state,col,confirm;} ks;
static void ks_release(uint32_t now){
 wr(PB+0x18,0x407u);ks.state=KS_RELEASE;ks.due=now+panel_cycles_ms;
}
static int ks_end(int result,uint16_t *matrix){
 wr(PB+0x18,0x407u);
 if(result>0)*matrix=ks.forward;
 ks.state=KS_IDLE;return result;
}
int bsp_panel_key_step(uint32_t now,uint16_t *matrix){
 if(ks.state==KS_IDLE){ks.col=0;ks.confirm=0;ks.forward=ks.pass=0;ks_release(now);return 0;}
 if((int32_t)(now-ks.due)<0)return 0;
 if(ks.state==KS_RELEASE){
  unsigned low=key_rows_low();if(low)return ks_end(-(int)(0x100u|low),matrix);
  if(ks.confirm==2)return ks_end(ks.pass==ks.forward?1:-512,matrix);
  if(ks.col==4){
   ks.forward=ks.pass;
   if(!ks.forward)return ks_end(1,matrix);
   if(ks.forward&(ks.forward-1u))return ks_end(-512,matrix);
   for(ks.col=0;ks.col<3u&&!(ks.forward&(15u<<(4*ks.col)));ks.col++){}
   ks.pass=0;ks.confirm=1;
  }
  pin(PB,cols[ks.col],0);ks.state=KS_SELECTED;ks.due=now+panel_cycles_ms;return 0;
 }
 ks.pass|=(uint16_t)(key_rows_low()<<(4*ks.col));
 if(ks.confirm)ks.confirm=2;else ks.col++;
 ks_release(now);
 return 0;
}
static bool expired(uint32_t (*clock_us)(void),uint32_t deadline){
 return clock_us&&(int32_t)(clock_us()-deadline)>=0;
}
static int wait_until(uint32_t a,unsigned mask,unsigned value,uint32_t (*clock_us)(void),uint32_t deadline){
 for(unsigned n=0;n<50000;n++){
  if(expired(clock_us,deadline))return -1;
  if((rd(a)&mask)==value)return 0;
 }
 return -1;
}
static int wait_mask(uint32_t a,unsigned mask,unsigned value){return wait_until(a,mask,value,0,0);}
static unsigned adc_active;
static uint32_t adc_started;
static bool ais_owned;
int bsp_panel_adc_init_until(uint32_t (*clock_us)(void),uint32_t deadline){
 adc_active=0;
 if(expired(clock_us,deadline))return -32;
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
 if(wait_until(ADC,0x40,0x40,clock_us,deadline)){wr(ADC+8,0);return -32;}
 wr(ADC+8,9);if(wait_until(ADC+8,8,0,clock_us,deadline)){wr(ADC+8,0);return -33;}
 wr(ADC+8,5);if(wait_until(ADC+8,4,0,clock_us,deadline)){wr(ADC+8,0);return -34;}
 return 0;
}
int bsp_panel_adc_init(void){return bsp_panel_adc_init_until(0,0);}
int bsp_panel_adc(unsigned *raw){
 if(rd(ADC+8)!=1||rd(ADC+0x34)!=12)return -1;
 wr(ADC,~0x3fu);wr(ADC+8,1u|(1u<<30));
 if(wait_mask(ADC,2,2)){wr(ADC+8,0);return -2;}
 if(rd(ADC)&32u){wr(ADC+8,0);return -3;}
 *raw=rd(ADC+0x4c);if(*raw>4095u||rd(ADC+8)!=1){wr(ADC+8,0);return -4;}return 0;
}

/* Cooperative single ADC conversion. 20 ms is a diagnostic fault bound,
 * not a busy loop. Keep last qualified sample until the next conversion. */
int bsp_panel_adc_step(uint32_t now,unsigned *raw){
 if(!adc_active){
  if(rd(ADC+8)!=1||rd(ADC+0x34)!=12)return -1;
  wr(ADC,~0x3fu);wr(ADC+8,1u|(1u<<30));adc_started=now;adc_active=1;return 0;
 }
 unsigned sts=rd(ADC);
 if(sts&32u){wr(ADC+8,0);adc_active=0;return -3;}
 if(!(sts&2u)){
  if(now-adc_started>=20u*panel_cycles_ms){wr(ADC+8,0);adc_active=0;return -2;}
  return 0;
 }
 unsigned value=rd(ADC+0x4c);adc_active=0;
 if(value>4095u||rd(ADC+8)!=1){wr(ADC+8,0);return -4;}
 *raw=value;return 1;
}
/* Recovery of an old sample following a long foreground RF operation.
 * Wait only for ADC, never for a debounce interval or display transfer. */
int bsp_panel_adc_fresh(uint32_t (*clock_us)(void),unsigned *raw){
 if(!clock_us||!raw)return -1;
 uint32_t start=clock_us();
 for(unsigned phase=0;phase<2;phase++){
  if(phase==0&&!adc_active)continue;
  if(!adc_active){
   if(rd(ADC+8)!=1||rd(ADC+0x34)!=12)return -1;
   wr(ADC,~0x3fu);wr(ADC+8,1u|(1u<<30));adc_active=1;
  }
  bool done=false;
  for(unsigned n=0;n<50000u;n++){
   uint32_t sts=rd(ADC);
   if(sts&32u)break;
   if(sts&2u){
    unsigned v=rd(ADC+0x4c);
    if(v>4095u||rd(ADC+8)!=1)break;
    adc_active=0;*raw=v;done=true;break;
   }
   if(clock_us()-start>=2000u)break;
  }
  if(!done){wr(ADC+8,0);adc_active=0;return -2;}
 }
 return 1;
}
/* RT880 V2 LOWBATTY-DET: PA7 / ADC1_IN7, 300k/47k divider.
 * PC2/IN12 remains the ordinary side-key channel. Never touch AIS ADC1. */
int bsp_panel_battery_init(void){
 if(ais_owned||adc_active||rd(ADC+8)!=1||rd(ADC+0x34)!=12)return -1;
 set_bits(CRM+0x30,1u);
 if(!(rd(CRM+0x30)&1u)||setup(PA,7,3,0,0,0))return -1;
 mod(ADC+0x10,7u<<21,7u<<21); /* 640.5 ADC clocks, same as PC2 */
 return (rd(ADC+0x10)&(7u<<21))==(7u<<21)?0:-1;
}
static int battery_conversion(uint32_t (*clock_us)(void),uint32_t start,unsigned budget,
                              unsigned channel,unsigned *raw){
 if(rd(ADC+0x34)!=channel||clock_us()-start>=budget)return -1;
 if(!adc_active){
  if(rd(ADC+8)!=1)return -1;
  wr(ADC,~0x3fu);wr(ADC+8,1u|(1u<<30));adc_active=1;
 }
 for(unsigned i=0;i<50000u;i++){
  unsigned sts=rd(ADC);
  if((sts&32u)||clock_us()-start>=budget)break;
  if(sts&2u){
   unsigned v=rd(ADC+0x4c);adc_active=0;
   if(v>4095u||rd(ADC+8)!=1||rd(ADC+0x34)!=channel)return -1;
   *raw=v;return 0;
  }
 }
 return -1;
}
int bsp_panel_battery_adc(uint32_t (*clock_us)(void),unsigned *battery,unsigned *side){
 if(!clock_us||!battery||!side||ais_owned||rd(ADC+0x34)!=12||
    (rd(PA)&(3u<<14))!=(3u<<14)||(rd(ADC+0x10)&(7u<<21))!=(7u<<21))return -1;
 /* One bounded RX-only transaction; at 150 MHz /16, five conversions
    nominally take <0.4 ms. HICK8 fallback needs a longer bound. */
 unsigned budget=panel_cycles_ms>=48000u?2000u:8000u;
 uint32_t start=clock_us();unsigned discard,b,s;
 if(adc_active&&battery_conversion(clock_us,start,budget,12,&discard))goto fault;
 if(rd(ADC+8)!=1)goto fault;
 wr(ADC+0x34,7);
 if(battery_conversion(clock_us,start,budget,7,&discard)||
    battery_conversion(clock_us,start,budget,7,&b))goto fault;
 wr(ADC+0x34,12);
 if(battery_conversion(clock_us,start,budget,12,&discard)||
    battery_conversion(clock_us,start,budget,12,&s))goto fault;
 /* Publish atomically only after the restored side-key sample is fresh. */
 *battery=b;*side=s;return 1;
fault:
 wr(ADC+8,0);adc_active=0;wr(ADC+0x34,12);return -2;
}
/* Exclusive ADC1 owner in AIS mode. AT32F423 SDK: ADC1 DMAMUX request 5,
 * TMR3 TRGO selector 3, rising edge; DMA1 channel1, independent of TFT CH3.
 * PA5 is experimental related-board AUDIO tap, never driven as DAC.
 * No interrupt, no DMA wait. Side PTT ADC is unavailable until release. */
#define AIS_TIM 0x40000400u
#define AIS_DMA 0x40026000u
#define AIS_CH (AIS_DMA+8u)
#define AIS_N (2u*BSP_AIS_BLOCK)
static volatile uint16_t ais_dma[AIS_N] __attribute__((aligned(4)));
#ifdef BSP_PANEL_HOST_TEST
void bsp_panel_test_ais_sample(unsigned i,uint16_t v){if(i<AIS_N)ais_dma[i]=v;}
#endif
static uint32_t ais_pa_mode,ais_pa_pull,ais_period;
static bool ais_running;
static void ais_barrier(void){
#if defined(__arm__) || defined(__thumb__)
 __asm volatile("dmb sy" ::: "memory");
#endif
}
void bsp_panel_ais_pause(void){
 if(!ais_owned)return;
 if(rd(CRM+0x40)&2u)wr(AIS_TIM,0);
 wr(ADC+8,0);wr(AIS_CH,0);wr(AIS_DMA+4,15u);ais_running=false;
}
int bsp_panel_ais_release_until(uint32_t (*clock_us)(void),uint32_t deadline){
 if(!ais_owned)return 0;
 bsp_panel_ais_pause();
 if(rd(AIS_CH)&1u)return -1;
 mod(PA+12,3u<<10,ais_pa_pull);mod(PA,3u<<10,ais_pa_mode);
 set_bits(CRM+0x20,2u);mod(CRM+0x40,2u,0);
 ais_owned=false;adc_active=0;
 return bsp_panel_adc_init_until(clock_us,deadline);
}
int bsp_panel_ais_release(void){return bsp_panel_ais_release_until(0,0);}
int bsp_panel_ais_acquire_until(uint32_t core,uint32_t timer,uint32_t (*clock_us)(void),uint32_t deadline){
 if(expired(clock_us,deadline)||ais_owned||core!=150000000u||timer!=75000000u||!unlocked(PA,5)||
    !(rd(CRM+0x30)&(1u<<22))||(rd(AIS_CH)&1u)||
    (rd(CRM+0x40)&(1u<<29)))return -1;
 ais_pa_mode=rd(PA)&(3u<<10);ais_pa_pull=rd(PA+12)&(3u<<10);
 ais_period=RT_ML_TIMER_DIV-1u;
 /* Claim ADC only after all preconditions. Force the old conversion off. */
 ais_owned=true;adc_active=0;wr(ADC+8,0);
 if(bsp_panel_adc_init_until(clock_us,deadline)||setup(PA,5,3,0,0,0)){(void)bsp_panel_ais_release_until(clock_us,deadline);return -1;}
 wr(ADC+8,0);
 set_bits(CRM+0x40,2u);set_bits(CRM+0x20,2u);mod(CRM+0x20,2u,0);
 if(!(rd(CRM+0x40)&2u)||(rd(CRM+0x20)&2u)){(void)bsp_panel_ais_release_until(clock_us,deadline);return -1;}
 wr(AIS_TIM,0);wr(AIS_TIM+4,0);wr(AIS_TIM+0x0c,0);
 wr(AIS_TIM+0x28,0);wr(AIS_TIM+0x2c,ais_period);wr(AIS_TIM+0x14,1);
 wr(AIS_TIM+0x10,0);wr(AIS_TIM+4,2u<<4);
 wr(ADC+4,0);wr(ADC+0x10,5u<<15);wr(ADC+0x2c,0);wr(ADC+0x30,0);wr(ADC+0x34,5);
 mod(AIS_DMA+0x100,1,1);wr(AIS_DMA+0x104,5u);
 if(expired(clock_us,deadline)||rd(AIS_DMA+0x104)!=5u||rd(ADC+0x34)!=5u){(void)bsp_panel_ais_release_until(clock_us,deadline);return -1;}
 return 0;
}
int bsp_panel_ais_acquire(uint32_t core,uint32_t timer){return bsp_panel_ais_acquire_until(core,timer,0,0);}
int bsp_panel_ais_prepare_until(uint32_t (*clock_us)(void),uint32_t deadline){
 if(expired(clock_us,deadline)||!ais_owned||ais_running)return -1;
 if(rd(AIS_CH)&1u)return rd(ADC+8)==0x13000301u?0:-1;
 wr(AIS_TIM,0);wr(ADC+8,1);
 if(wait_until(ADC,0x40,0x40,clock_us,deadline)){bsp_panel_ais_pause();return -1;}
 wr(ADC,~0x3fu);wr(AIS_DMA+4,15u);
 wr(AIS_CH+4,AIS_N);wr(AIS_CH+8,ADC+0x4c);
 wr(AIS_CH+12,(uint32_t)(uintptr_t)ais_dma);
 ais_barrier();wr(AIS_CH,0x25a1u); /* circular, halfwords, increment, high */
 wr(ADC+8,0x13000301u); /* TRGO3, rising, DMA enable/repeat, ADEN */
 if(expired(clock_us,deadline)||rd(ADC+8)!=0x13000301u||!(rd(AIS_CH)&1u)){bsp_panel_ais_pause();return -1;}
 return 0;
}
int bsp_panel_ais_prepare(void){return bsp_panel_ais_prepare_until(0,0);}
int bsp_panel_air_rate(unsigned sps,uint16_t *divider){
 if(!ais_owned||ais_running||!divider||sps<1u||sps>5u||(rd(AIS_CH)&1u))return -1;
 unsigned d=(75000000u+4800u*sps)/(9600u*sps);
 wr(AIS_TIM,0);wr(AIS_TIM+0x2c,d-1u);wr(AIS_TIM+0x14,1);wr(AIS_TIM+0x10,0);
 if(rd(AIS_TIM+0x2c)!=d-1u)return -1;
 ais_period=d-1u;*divider=(uint16_t)d;return 0;
}
int bsp_panel_ais_start(void){
 if(!ais_owned||ais_running||bsp_panel_ais_prepare())return -1;
 wr(AIS_TIM+0x24,0);wr(AIS_TIM,1);ais_running=true;return 0;
}
int bsp_panel_ais_position(uint32_t consumed,uint32_t *position){
 if(!ais_running||!position||consumed%BSP_AIS_BLOCK)return -1;
 uint32_t f=rd(AIS_DMA)&14u,count=rd(AIS_CH+4),after=rd(AIS_DMA)&14u;
 if(f!=after||(f&8u)||f==6u||(rd(ADC)&32u)||count>AIS_N||!count)return -1;
 uint32_t offset=AIS_N-count,delta=(offset+AIS_N-(consumed%AIS_N))%AIS_N;
 unsigned expected=(consumed%AIS_N)==0?4u:2u;
 /* A pending completed half must match the consumer and the cursor;
    reject rollover races/ambiguous producer position instead of guessing. */
 if((f==0&&delta>=BSP_AIS_BLOCK)||(f!=0&&(f!=expected||delta<BSP_AIS_BLOCK)))return -1;
 *position=consumed+delta;return 0;
}
int bsp_panel_ais_read(uint16_t out[BSP_AIS_BLOCK]){
 if(!ais_running||!out)return -1;
 uint32_t flags=rd(AIS_DMA)&14u;
 if(flags&8u){bsp_panel_ais_pause();return -1;}
 if(rd(ADC)&32u){bsp_panel_ais_pause();
#ifdef RT_AIS_LIVE
  return -2; /* OVR: discontinuity, not a transfer configuration failure. */
#else
  return -1;
#endif
 }
 if(!flags)return 0;
 if(flags==6u){wr(AIS_DMA+4,6u);return -2;}
 unsigned offset=flags&4u?0:BSP_AIS_BLOCK;
 wr(AIS_DMA+4,flags);
 ais_barrier();for(unsigned i=0;i<BSP_AIS_BLOCK;i++)out[i]=ais_dma[offset+i];ais_barrier();
 /* Opposite half completed during copy: reject rather than splice samples. */
 uint32_t after=rd(AIS_DMA)&14u;
 if(after&8u){bsp_panel_ais_pause();return -1;}
 if(rd(ADC)&32u){bsp_panel_ais_pause();
#ifdef RT_AIS_LIVE
  return -2; /* OVR: discontinuity, not a transfer configuration failure. */
#else
  return -1;
#endif
 }
 if(after&(flags&4u?2u:4u))return -2;
 return 1;
}
/* Compact 5x7 glyphs as rows; renderer streams rows, X first (portrait MADCTL 00). */
static unsigned glyph(char c,unsigned y){
 static const uint8_t dig[10][7]={{14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},{30,1,1,14,1,1,30},{2,6,10,18,31,2,2},{31,16,16,30,1,1,30},{14,16,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},{14,17,17,15,1,1,14}};
 static const char letters[]="ABCD EFGHIKLMNOPRSTUWXY";
 static const uint8_t alpha[][7]={{14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},{30,17,17,17,17,17,30},{0,0,0,0,0,0,0},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},{14,17,16,23,17,17,15},{17,17,17,31,17,17,17},{14,4,4,4,4,4,14},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},{17,27,21,21,17,17,17},{17,25,21,19,17,17,17},{14,17,17,17,17,17,14},{30,17,17,30,16,16,16},{30,17,17,30,20,18,17},{15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},{17,17,10,4,4,4,4}};
 if(c>='0'&&c<='9')return dig[c-'0'][y];
 if(c=='.')return y==6?4u:0u;
 if(c=='/')return y<2?1u:y<4?4u:16u;
 if(c=='-')return y==3?14u:0u;
 if(c=='*'){static const uint8_t a[]={0,21,14,31,14,21,0};return a[y];}
 if(c=='#'){static const uint8_t a[]={10,10,31,10,31,10,10};return a[y];}
 for(unsigned i=0;i<sizeof letters-1;i++)if(c==letters[i])return alpha[i][y];
 return 0;
}

/* UI model is a snapshot, not a framebuffer or a pointer to live state. */
typedef struct {uint32_t down,seen;uint16_t raw;uint8_t rf,keys,adc,reserved[3];} panel_model;
_Static_assert(sizeof(panel_model)<=LCDQ_MODEL,"panel model budget");
static const char *const labels[]={"0","1","2","3","4","5","6","7","8","9","MENU","UP","DOWN","EXIT","*","#","PTT","SIDE2","SIDE1","ALARM"};
static lcdq_rect cell_rect(unsigned k){return (lcdq_rect){(uint16_t)((k%4)*60+1),(uint16_t)(60+(k/4)*42),58,40};}
static uint16_t cell_bg(const panel_model *m,unsigned k){return m->down&(1u<<k)?0x07e0:m->seen&(1u<<k)?0x03e0:0x2104;}
/* RGB565 MSB first. Special case black/white and use packed two-pixel
 * stores for uniform backgrounds. Destination may be 2-byte aligned. */
static void fill565(uint8_t *out,unsigned pixels,uint16_t c){
 uint8_t hi=(uint8_t)(c>>8),lo=(uint8_t)c;
 if(hi==lo){memset(out,hi,2u*pixels);return;}
 uint8_t pair[4]={hi,lo,hi,lo};
 if(pixels&&((uintptr_t)out&2u)){out[0]=hi;out[1]=lo;out+=2;pixels--;}
 while(pixels>=2){memcpy(out,pair,4);out+=4;pixels-=2;}
 if(pixels){out[0]=hi;out[1]=lo;}
}
#ifdef BSP_PANEL_HOST_TEST
void bsp_panel_test_fill(uint8_t *out,unsigned pixels,uint16_t c){fill565(out,pixels,c);}
#endif
static void paint(uint8_t *out,lcdq_rect slice,unsigned y,lcdq_rect r,uint16_t bg,const char *label){
 if(y<r.y||y>=r.y+r.h)return;
 unsigned x0=slice.x>r.x?slice.x:r.x,x1=slice.x+slice.w<r.x+r.w?slice.x+slice.w:r.x+r.w;
 if(x0>=x1)return;
 unsigned len=0;while(label[len]&&len<18)len++;
 unsigned start=r.w>len*12?(r.w-len*12)/2:0,top=r.h>14?(r.h-14)/2:0;
 /* Fill once, then evaluate each glyph once per row, not per pixel. */
 fill565(out+2u*(x0-slice.x),x1-x0,bg);
 unsigned yy=y-r.y;if(yy<top||yy>=top+14)return;
 for(unsigned a=0;a<len;a++){
  unsigned bits=glyph(label[a],(yy-top)/2),gx=r.x+start+12*a;
  for(unsigned bit=0;bit<5;bit++)if(bits&(16u>>bit)){
   unsigned x=gx+bit*2;
   for(unsigned k=0;k<2;k++)if(x+k>=x0&&x+k<x1){unsigned j=2*(x+k-slice.x);out[j]=out[j+1]=0xff;}
  }
 }
}
static void paint_raw(uint8_t *out,lcdq_rect r,unsigned y,unsigned raw){
 char text[]="ADC ----";if(raw<=4095)for(unsigned i=8;i>4;){text[--i]=(char)('0'+raw%10);raw/=10;}
 paint(out,r,y,(lcdq_rect){0,296,240,24},0x0010,text);
}
static void render_row(void *ctx,unsigned id,const uint8_t *bytes,lcdq_rect r,unsigned y,uint8_t *out){
 (void)ctx;panel_model m;memcpy(&m,bytes,sizeof m);
 if(id==0&&m.reserved[0]==1){fill565(out,r.w,m.raw);return;}
 if(id>=1&&id<=20){unsigned k=id-1;paint(out,r,y,cell_rect(k),cell_bg(&m,k),labels[k]);return;}
 if(id==21){paint_raw(out,r,y,m.raw);return;}
 /* One initial full scene, composed row by row; no separate screen clear. */
 memset(out,0,2u*r.w);
 if(y<24){
  paint(out,r,y,(lcdq_rect){0,0,80,24},0xf800,"");
  paint(out,r,y,(lcdq_rect){80,0,80,24},0x07e0,"");
  paint(out,r,y,(lcdq_rect){160,0,80,24},0x001f,"");
 }else if(y>=26&&y<58){
  if(m.reserved[0]==2){
   char label[]="CPU 000 M";unsigned hz=m.raw;
   label[6]=(char)('0'+hz%10);hz/=10;label[5]=(char)('0'+hz%10);hz/=10;label[4]=(char)('0'+hz%10);
   paint(out,r,y,(lcdq_rect){0,26,240,32},0x0320,label);
  }else paint(out,r,y,(lcdq_rect){0,26,240,32},m.rf?0x0320:0x7800,m.rf?"RF READ OK TX OFF":"RF FAIL TX OFF");
 }else if(y>=60&&y<270){
  unsigned first=4*((y-60)/42);
  for(unsigned k=first;k<first+4;k++)paint(out,r,y,cell_rect(k),cell_bg(&m,k),labels[k]);
 }else if(y>=272&&y<294){
  paint(out,r,y,(lcdq_rect){0,272,240,22},0x0010,m.keys?(m.adc?"KEYS ADC OK":"KEYS ADC FAIL"):"KEYS FAIL");
 }else if(y>=296)paint_raw(out,r,y,m.raw);
}
int bsp_panel_status(unsigned rf,unsigned keys,unsigned adc){
 panel_model m={.raw=65535,.rf=(uint8_t)rf,.keys=(uint8_t)keys,.adc=(uint8_t)adc};
 return lcdq_submit(&display,0,(lcdq_rect){0,0,240,320},&m,sizeof m);
}
int bsp_panel_draw(unsigned cell,int down,int seen){
 if(cell>=20)return -1;
 panel_model m={.down=down?1u<<cell:0,.seen=seen?1u<<cell:0};
 return lcdq_submit(&display,cell+1,cell_rect(cell),&m,sizeof m);
}
int bsp_panel_raw(unsigned raw){
 panel_model m={.raw=(uint16_t)raw};return lcdq_submit(&display,21,(lcdq_rect){0,296,240,24},&m,sizeof m);
}
int bsp_panel_service(uint32_t now){return lcdq_service(&display,now);}
void bsp_panel_metrics(uint32_t *bytes,uint32_t *strips,unsigned *pending){
 if(bytes)*bytes=display.bytes;
 if(strips)*strips=display.strips;
 if(pending)*pending=lcdq_pending(&display);
}

int bsp_panel_bench(unsigned pattern,unsigned value){
 if(pattern!=1&&pattern!=2)return -1;
 panel_model m={.raw=(uint16_t)value,.rf=1,.keys=1,.adc=1,.reserved={(uint8_t)pattern,0,0}};
 return lcdq_submit(&display,0,(lcdq_rect){0,0,240,320},&m,sizeof m);
}

/* Switch renderer only at a completely idle queue. No DMA-owned bytes
 * are touched; scene geometry may then change safely. */
int bsp_panel_scene(lcdq_render render,void *ctx){
 if(display.fault)return display.fault;
 if(lcdq_pending(&display))return 1;
 lcdq_init(&display,(lcdq_bus){&transport,bsp_lcd_dma_start,bsp_lcd_dma_poll},render,ctx);
 return 0;
}
int bsp_panel_zone(unsigned id,lcdq_rect rect,const void *model,size_t n){return lcdq_submit(&display,id,rect,model,n);}
void bsp_panel_priority(unsigned id){lcdq_priority(&display,id);}
void bsp_panel_light(bool on){pin(PA,4,on);if((rd(PA)&(3u<<18))==(1u<<18))pin(PA,9,on);}
unsigned bsp_panel_glyph(char c,unsigned y){
 if(y>=7)return 0;
 if(c=='.')return y==6?4:0;
 if(c=='-')return y==3?14:0;
 if(c=='/')return 1u<<(y*4/7);
 if(c==':')return y==2||y==5?4:0;
 if(c=='+')return y==3?14:y==2||y==4?4:0;
 if(c=='V'){static const uint8_t a[]={17,17,17,17,17,10,4};return a[y];}
 if(c=='J'){static const uint8_t a[]={7,2,2,2,18,18,12};return a[y];}
 if(c=='Q'){static const uint8_t a[]={14,17,17,17,21,18,13};return a[y];}
 if(c=='Z'){static const uint8_t a[]={31,1,2,4,8,16,31};return a[y];}
 if(c>='a'&&c<='z')c=(char)(c-32);
 return glyph(c,y);
}

int bsp_panel_spi_div(unsigned div){if(lcdq_pending(&display))return -1;return bsp_lcd_dma_divider(&transport,div);}


