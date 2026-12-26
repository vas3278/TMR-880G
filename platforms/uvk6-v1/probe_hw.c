#include "triple/probe_hw.h"
#include "ARMCM0.h"
#include "driver/bk4819.h"
/* Read the interrupt epoch and downcounter coherently. IRQs must remain enabled. */
extern volatile uint32_t gGlobalSysTickCounter;
static uint32_t clock_us(void *ctx){
 (void)ctx; uint32_t a,b,v;
 do {a=gGlobalSysTickCounter;v=SysTick->VAL;b=gGlobalSysTickCounter;} while(a!=b);
 return a*10000u+(479999u-v)/48u;
}
static bool tune(void *ctx,uint32_t hz){
 if(hz<50000000u||hz>600000000u||hz%10u)return false;
 clock_us(ctx); BK4819_SetFrequency(hz/10u);
 BK4819_PickRXFilterPathBasedOnFrequency(hz/10u); BK4819_RX_TurnOn(); clock_us(ctx); return true;
}
static bool read_sample(void *ctx,TrProbeSample *s){
 clock_us(ctx); s->rssi=BK4819_GetRSSI(); s->voice=BK4819_GetVoiceAmplitudeOut();
 s->noise=BK4819_GetExNoiceIndicator(); s->glitch=BK4819_GetGlitchIndicator(); clock_us(ctx); return true;
}
void tr_probe_hw_init(TrProbeHw *hw,TrProbeIO *io){
 *hw=(TrProbeHw){.previous=SysTick->VAL}; *io=(TrProbeIO){hw,tune,read_sample,clock_us};
}
