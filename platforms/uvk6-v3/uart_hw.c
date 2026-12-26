#include "uart_hw.h"
#include "py32f071_ll_usart.h"
#include "py32f071_ll_rcc.h"
#include "py32f071_ll_dma.h"
#include "py32f071_ll_system.h"
#include "py32f071_ll_bus.h"
#include <string.h>
#define TX_CH LL_DMA_CHANNEL_3
/* Owned staging buffer: caller may reuse its ring immediately after acceptance. */
static uint8_t tx_stage[128];
static bool tx_busy;
volatile uint32_t tr_v3_uart_dma_errors,tr_v3_uart_dma_bytes,tr_v3_uart_dma_blocks;
static bool idle(void){
 if(!tx_busy)return true;
 if(LL_DMA_IsActiveFlag_TE3(DMA1)){
  ++tr_v3_uart_dma_errors;
 }else if(!LL_DMA_IsActiveFlag_TC3(DMA1))return false;
 LL_USART_DisableDMAReq_TX(USART1);
 LL_DMA_DisableChannel(DMA1,TX_CH);
 LL_DMA_ClearFlag_GI3(DMA1);
 tx_busy=false;
 return true;
}
/* USART1 initialized by board UART_Init; exclusive ownership required. */
static bool config(void *ctx,uint32_t baud){
 (void)ctx;
 if(baud<9600u||baud>921600u||!idle()||!LL_USART_IsActiveFlag_TC(USART1))return false;
 LL_RCC_ClocksTypeDef clocks;LL_RCC_GetSystemClocksFreq(&clocks);
 if(!clocks.PCLK1_Frequency)return false;
 LL_USART_Disable(USART1);
#if defined(USART_CR3_OVER8)
 LL_USART_SetBaudRate(USART1,clocks.PCLK1_Frequency,LL_USART_GetOverSampling(USART1),baud);
#else
 LL_USART_SetBaudRate(USART1,clocks.PCLK1_Frequency,baud);
#endif
 LL_USART_Enable(USART1);return true;
}
static size_t write_some(void *ctx,const uint8_t *p,size_t n){
 (void)ctx;
 if(!idle()||!n)return 0;
 if(n>sizeof tx_stage)n=sizeof tx_stage;
 memcpy(tx_stage,p,n);
 LL_DMA_ClearFlag_GI3(DMA1);
 LL_DMA_SetMemoryAddress(DMA1,TX_CH,(uint32_t)tx_stage);
 LL_DMA_SetDataLength(DMA1,TX_CH,(uint32_t)n);
 __DMB();
 tx_busy=true;
 LL_DMA_EnableChannel(DMA1,TX_CH);
 LL_USART_EnableDMAReq_TX(USART1);
 tr_v3_uart_dma_bytes+=(uint32_t)n;++tr_v3_uart_dma_blocks;
 return n;
}
void tr_v3_uart_bind(TrPlatformIO *p){
 LL_AHB1_GRP1_EnableClock(LL_AHB1_GRP1_PERIPH_DMA1);
 LL_APB1_GRP2_EnableClock(LL_APB1_GRP2_PERIPH_SYSCFG);
 LL_USART_DisableDMAReq_TX(USART1);
 LL_DMA_DisableChannel(DMA1,TX_CH);
 LL_DMA_ClearFlag_GI3(DMA1);
 LL_SYSCFG_SetDMARemap(DMA1,TX_CH,LL_SYSCFG_DMA_MAP_USART1_WR);
 LL_DMA_ConfigTransfer(DMA1,TX_CH,LL_DMA_DIRECTION_MEMORY_TO_PERIPH|
  LL_DMA_MODE_NORMAL|LL_DMA_PERIPH_NOINCREMENT|LL_DMA_MEMORY_INCREMENT|
  LL_DMA_PDATAALIGN_BYTE|LL_DMA_MDATAALIGN_BYTE|LL_DMA_PRIORITY_LOW);
 LL_DMA_SetPeriphAddress(DMA1,TX_CH,LL_USART_DMA_GetRegAddr(USART1));
 tx_busy=false;
 p->uart_config=config;p->uart_write=write_some;
}
