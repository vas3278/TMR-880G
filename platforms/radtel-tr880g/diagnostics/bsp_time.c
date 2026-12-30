#include "bsp_time.h"
#include "bsp_clock.h"
#define CRM 0x40023800u
#define TMR 0x40000000u
#define TMR_CNTEN (1u<<0)
#define TMR_PMEN (1u<<10) /* AT32F423 TMR2_CTRL1: 32-bit plus mode */
#define WDT 0x40003000u
static uint32_t rd(const bsp_mmio*m,uint32_t a){return m->read(m->ctx,a);}
static void wr(const bsp_mmio*m,uint32_t a,uint32_t v){m->write(m->ctx,a,v);}
bool bsp_time_start(const bsp_mmio*m,uint32_t hz){
 if(hz<1000000u||hz%1000000u||hz/1000000u>65536u)return false;
 uint32_t en=rd(m,CRM+0x40),rst=rd(m,CRM+0x20);
 if((en&1u)&&!(rst&1u)&&(rd(m,TMR)&TMR_CNTEN))return false;
 wr(m,CRM+0x40,en|1u);wr(m,CRM+0x20,rst|1u);wr(m,CRM+0x20,rst&~1u);
 if(!(rd(m,CRM+0x40)&1u)||(rd(m,CRM+0x20)&1u))return false;
 /* TMR2 resets to 16-bit. Enable plus mode while stopped, before PR/CVAL. */
 wr(m,TMR,TMR_PMEN);
 if((rd(m,TMR)&(TMR_PMEN|TMR_CNTEN))!=TMR_PMEN)return false;
 wr(m,TMR+4,0);wr(m,TMR+0xc,0);
 wr(m,TMR+0x28,hz/1000000u-1);wr(m,TMR+0x2c,UINT32_MAX);
 wr(m,TMR+0x14,1);wr(m,TMR+0x10,0);wr(m,TMR+0x24,0);wr(m,TMR,TMR_PMEN|TMR_CNTEN);
 if(rd(m,TMR+0x28)!=hz/1000000u-1||rd(m,TMR+0x2c)!=UINT32_MAX||(rd(m,TMR)&(TMR_PMEN|TMR_CNTEN))!=(TMR_PMEN|TMR_CNTEN))return false;
 uint32_t first=rd(m,TMR+0x24);
 for(unsigned i=0;i<10000u;i++)if(rd(m,TMR+0x24)!=first)return true;
 return false;
}
uint32_t bsp_time_read(const bsp_mmio*m){return rd(m,TMR+0x24);}
bool bsp_time_watchdog(const bsp_mmio*m){
 /* Only non-windowed WDT, existing watchdog guard rejects active WWDT.
  * Configure after all startup work; no option-byte writes. /128, 4096
  * counts = 13.1 s nominal with 40kHz LICK. */
 if(bsp_watchdog_reload(m))return false;
 wr(m,WDT,0x5555u);wr(m,WDT+4,5u);wr(m,WDT+8,4095u);
 for(unsigned i=0;i<200000u;i++)if(!(rd(m,WDT+0xc)&7u)){
  if((rd(m,WDT+4)&7u)!=5u||(rd(m,WDT+8)&4095u)!=4095u||(rd(m,WDT+0x10)&4095u)!=4095u)return false;
  wr(m,WDT,0xaaaau);wr(m,WDT,0xccccu);wr(m,WDT,0xaaaau);return true;
 }
 return false;
}
