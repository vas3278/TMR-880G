#include "probe_hw.h"
#include "py32f0xx.h"
#include "driver/bk4819.h"
/* The reference scheduler exports its 10 ms epoch through a small CI patch.
 * Call from foreground with SysTick running, never from an interrupt. */
extern uint32_t SCHEDULER_GetTick10ms(void);
uint32_t tr_v3_clock_us(void *ctx){
 (void)ctx;
 uint32_t a,b,v,pending;
 do {
  a=SCHEDULER_GetTick10ms();
  v=SysTick->VAL;
  pending=SCB->ICSR & SCB_ICSR_PENDSTSET_Msk;
  b=SCHEDULER_GetTick10ms();
 } while(a!=b || pending);
 return a*10000u+(SysTick->LOAD-v)/(SystemCoreClock/1000000u);
}
static bool sample(void *ctx,TrProbeSample *s){
 (void)ctx;if(!s)return false;
 s->rssi=BK4819_GetRSSI();
 s->voice=BK4819_GetVoiceAmplitudeOut();
 s->noise=BK4819_GetExNoiceIndicator();
 s->glitch=BK4819_GetGlitchIndicator();
 return true;
}
void tr_v3_probe_bind(TrProbeIO *io){
 *io=(TrProbeIO){.read=sample,.clock_us=tr_v3_clock_us};
}
