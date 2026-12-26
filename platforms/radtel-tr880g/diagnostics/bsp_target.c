/* ARM-only binding. Not invoked by the inert link-check reset vector. */
#include "bsp_target.h"
#if !defined(__arm__) && !defined(__thumb__)
#error ARM target required
#endif
static uint32_t read_reg(void *ctx,uint32_t addr){(void)ctx;return *(volatile uint32_t *)(uintptr_t)addr;}
static void write_reg(void *ctx,uint32_t addr,uint32_t v){(void)ctx;*(volatile uint32_t *)(uintptr_t)addr=v;__asm volatile("dsb" ::: "memory");}
const bsp_mmio bsp_target_mmio={0,read_reg,write_reg};
/* Requires initialized C RAM and privileged thread/MSP entry. */
bsp_result bsp_target_prepare(bsp_identity *id){
 uint32_t ipsr,control;
 __asm volatile("cpsid i\n mrs %0, ipsr\n mrs %1, control":"=r"(ipsr),"=r"(control)::"memory");
 if(ipsr||(control&3u))return BSP_CONTEXT;
 bsp_cpu_identity cpu={
 .pid=read_reg(0,0xe0042000u),.series=read_reg(0,0xe0042020u),
 .flash_kib=*(volatile uint16_t *)(uintptr_t)0x1ffff7e0u,.ipsr=ipsr,.control=control};
 bsp_result e=bsp_startup_prepare(&bsp_target_mmio,&cpu,id);
 __asm volatile("dsb\n isb" ::: "memory");
 return e;
}
