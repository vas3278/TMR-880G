#include "bsp_nv.h"
#include "bsp_mmio.h"
#include <stddef.h>
#define FLASH_REG 0x40023c00u
#define FREG(off) (*(volatile uint32_t *)(uintptr_t)(FLASH_REG+(off)))
#define REG(addr) (*(volatile uint32_t *)(uintptr_t)(addr))
#define COUNTER REG(0xe000e018u)
extern uint8_t _sdata[],_edata[],_nv_start[],_nv_end[];
static uint32_t nv_hz;
/* AT32F423 flash controller, SDK flash.h and RM chapter 5.
 * SRAM-only operation: no calls, no Flash reads until controller is idle.
 * SysTick already runs from HCLK; duration < one 24-bit wrap. On stuck
 * busy or unconfirmed relock stay in SRAM, leaving PA off and watchdog
 * recovery to the inherited watchdog (or manual power cycle). */
__attribute__((section(".data.ramfunc"),noipa,used))
static int nv_flash_op(uint32_t address,uint32_t value,unsigned mode,uint32_t budget){
 uint32_t irq;
 if(address<RT_NV_START||address>RT_NV_END-4u||(address&3u)||
    (mode!=1u&&mode!=2u)||(mode==2u&&(address&(RT_NV_PAGE-1u)))||!budget||budget>=0x1000000u)return -1;
 __asm volatile("mrs %0, primask\n cpsid i":"=r"(irq)::"memory");
 int result=-1;
 if(FREG(0x0c)&1u)goto stuck;
 uint32_t ctl=FREG(0x10);
 if(ctl!=0&&ctl!=0x80u)goto done;
 if(!(FREG(0x20)&(1u<<31)))goto done;
 if((FREG(0x74)&8u)&&((FREG(0x78)>>22)>=((RT_NV_START-0x08000000u)/RT_NV_PAGE)))goto done;
 FREG(0x10)=0x80u;
 if(FREG(0x10)!=0x80u)goto stuck;
 FREG(0x0c)=0x34u;
 if(FREG(0x0c)&0x35u)goto done;
 FREG(0x04)=0x45670123u;FREG(0x04)=0xcdef89abu;
 if(FREG(0x10)!=0u)goto relock;
 FREG(0x10)=mode;
 if(FREG(0x10)!=mode)goto relock;
 uint32_t start=COUNTER,limit=budget;
 if(mode==1u)REG(address)=value;
 else{FREG(0x14)=address;FREG(0x10)=0x42u;}
 __asm volatile("dsb sy":::"memory");
 while(FREG(0x0c)&1u){
  if(((start-COUNTER)&0xffffffu)>=budget||!--limit)goto stuck;
 }
 if((FREG(0x0c)&0x34u)==0x20u)result=0;
relock:
 FREG(0x10)=0x80u;
 if(FREG(0x10)!=0x80u)goto stuck;
 FREG(0x0c)=0x34u;
 if(FREG(0x0c)&0x35u)result=-1;
done:
 __asm volatile("dsb sy\n isb sy\n msr primask,%0"::"r"(irq):"memory");
 return result;
stuck:
 for(;;)__asm volatile("nop");
}
static int read_nv(void *ctx,uint32_t off,uint32_t *v){
 (void)ctx;
 if(!v||off>RT_NV_BYTES-4u||(off&3u))return -1;
 *v=REG(RT_NV_START+off);return 0;
}
static int write_nv(void *ctx,uint32_t off,uint32_t v){
 (void)ctx;
 if(off>RT_NV_BYTES-4u||(off&3u)||REG(RT_NV_START+off)!=UINT32_MAX)return -1;
 if((REG(0x40023800u)&3u)!=3u||(REG(0xe000e010u)&5u)!=5u)return -1;
 return nv_flash_op(RT_NV_START+off,v,1u,nv_hz/500u);
}
static int erase_nv(void *ctx,uint32_t off){
 (void)ctx;
 if(off>RT_NV_BYTES-RT_NV_PAGE||(off&(RT_NV_PAGE-1u)))return -1;
 if((REG(0x40023800u)&3u)!=3u||(REG(0xe000e010u)&5u)!=5u)return -1;
 return nv_flash_op(RT_NV_START+off,0,2u,nv_hz/20u);
}
bool bsp_nv_open(const bsp_identity *id,uint32_t core_hz,RtNvIO *io){
 uintptr_t op=(uintptr_t)nv_flash_op&~(uintptr_t)1;
 if(!id||!io||bsp_guard(id)!=BSP_OK||id->flash_kib!=256||
    (uintptr_t)_nv_start!=RT_NV_START||(uintptr_t)_nv_end!=RT_NV_END||
    op<(uintptr_t)_sdata||op>=(uintptr_t)_edata||
    core_hz<8000000u||core_hz>150000000u)return false;
 nv_hz=core_hz;*io=(RtNvIO){0,read_nv,write_nv,erase_nv};return true;
}
