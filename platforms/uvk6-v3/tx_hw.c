#include "tx_hw.h"
#include "power.h"
#include "rx_hw.h"
#include "driver/bk4819.h"
#include "driver/py25q16.h"
#include "driver/gpio.h"
#include "audio.h"
#include "dcs.h"
#include "settings.h"
#include "frequencies.h"
#include "helper/battery.h"
#include "misc.h"
#include "driver/system.h"
#include <string.h>
static bool tx_on,pa_safe;
static uint8_t led_state=255;
void tr_v3_led(void *ctx,uint8_t state){
 (void)ctx;if(state==led_state)return;led_state=state;BK4819_ToggleGpioOut(BK4819_GPIO6_PIN2_GREEN,(state&1u)!=0);
 BK4819_ToggleGpioOut(BK4819_GPIO5_PIN1_RED,(state&2u)!=0);
}
bool tr_v3_tx_inhibit(void *ctx){
 (void)ctx;
#ifndef TR_V3_ENABLE_TX
 return true;
#else
 return gBatteryDisplayLevel==0 || gBatteryDisplayLevel>6;
#endif
}
static bool tx_start(void *ctx,unsigned owner,TrPower power){
 const TrState *s=ctx;
 if(owner>=TR_COUNT || tx_on || tr_v3_tx_inhibit(0))return false;
 const TrSlot *v=&s->slot[owner];
 if(v->mode>TR_MEMORY||tr_mod(v)==TR_AM)return false;
 const TrProfile *p=&v->profile[v->mode];
 if(p->tx_hz%10u || !p->tx_allowed || !tr_rx_frequency_valid(p->tx_hz) || TX_freq_check(p->tx_hz/10)!=0)return false;
 if(power>TR_HIGH)return false;
 /* V3 output levels are not assumed to equal V1 watts. */
 unsigned type=v->mode==TR_MEMORY?v->user.tx_type:0,code=v->mode==TR_MEMORY?v->user.tx_code:0;
 if(type>3||(type&&code>=(type==1?50u:104u)))return false;
 uint32_t f=p->tx_hz/10;
 FREQUENCY_Band_t band=FREQUENCY_GetBand(f);
 if(band<0||band>=BAND_N_ELEM)return false;
 unsigned op=power==TR_HIGH?2u:power==TR_MID?1u:0u;
 unsigned pa=0;
 uint8_t cal[3];
 if(band==BAND3_137MHz){
  unsigned ref[3];
  for(unsigned j=0;j<3;j++){
   PY25Q16_ReadBufferSafe(0x100D0u+16u*(unsigned)band+3u*j,cal,3);
   for(unsigned k=0;k<3;k++){
    if(cal[k]==0||cal[k]==255)return false;
    cal[k]=tr_v3_power_reference(cal[k],j);
   }
   unsigned max=cal[0];for(unsigned k=1;k<3;k++)if(cal[k]>max)max=cal[k];
   ref[j]=FREQUENCY_CalculateOutputPower(cal[0],cal[1],cal[2],
    frequencyBandTable[band].lower,(frequencyBandTable[band].lower+frequencyBandTable[band].upper)/2,
    frequencyBandTable[band].upper,f);
   if(ref[j]>max)ref[j]=max;
  }
  if(!ref[0]||ref[0]>ref[1]||ref[1]>ref[2])return false;
  pa=tr_v3_power_target(p->tx_hz,op,ref);
 }else{
  /* No increased PA drive outside the measured VHF band. */
  PY25Q16_ReadBufferSafe(0x100D0u+16u*(unsigned)band+3u*op,cal,3);
  unsigned max=0;for(unsigned i=0;i<3;i++){if(cal[i]==0||cal[i]==255)return false;if(cal[i]>max)max=cal[i];}
  pa=FREQUENCY_CalculateOutputPower(cal[0],cal[1],cal[2],
   frequencyBandTable[band].lower,(frequencyBandTable[band].lower+frequencyBandTable[band].upper)/2,
   frequencyBandTable[band].upper,f);
  if(pa>max)pa=max;
 }
 if(!pa)return false;
 tr_v3_rx_invalidate();
 BK4819_DisableDTMF();BK4819_DisableScramble();BK4819_WriteRegister(BK4819_REG_70,0);
 BK4819_WriteRegister(BK4819_REG_7D,tr_mic_register(s->mic_level,true));
 tr_v3_led(0,0);
 pa_safe=false;
 /* Reference TX hardware sequence, without reference VFOs or application state. */
 BK4819_SetAF(BK4819_AF_FM);
 BK4819_WriteRegister(0x31,BK4819_ReadRegister(0x31)&0xfffeu);
 BK4819_WriteRegister(0x42,0x6b5a);BK4819_WriteRegister(0x2a,0x7400);
 BK4819_WriteRegister(0x2b,0);BK4819_WriteRegister(0x2f,0x9890);
 BK4819_WriteRegister(0x54,0x9009);BK4819_WriteRegister(0x55,0x31a9);
 BK4819_SetRegValue(afDacGainRegSpec,0xF);
 BK4819_WriteRegister(BK4819_REG_3D,0x2AAB);
 BK4819_SetRegValue(afcDisableRegSpec,false);
 BK4819_SetAGC(true);BK4819_InitAGC(false);
 BK4819_ToggleGpioOut(BK4819_GPIO0_PIN28_RX_ENABLE,false);
 BK4819_SetFilterBandwidth(tr_mod(v)==TR_FMW?BK4819_FILTER_BW_WIDE:BK4819_FILTER_BW_NARROW,false);
 BK4819_SetFrequency(f);BK4819_SetCompander(0);BK4819_PrepareTransmit();
 SYSTEM_DelayMs(10);BK4819_PickRXFilterPathBasedOnFrequency(f);
 BK4819_ToggleGpioOut(BK4819_GPIO1_PIN29_PA_ENABLE,true);
 SYSTEM_DelayMs(5);BK4819_SetupPowerAmplifier(pa,f);SYSTEM_DelayMs(10);
 if(type==1)BK4819_SetCTCSSFrequency(CTCSS_Options[code]);
 else if(type>=2)BK4819_SetCDCSSCodeWord(DCS_GetGolayCodeWord((DCS_CodeType_t)type,code));
 else BK4819_ExitSubAu();
 tr_v3_led(0,2);
 tx_on=true;return true;
}
static bool tx_active(void *ctx){(void)ctx;return tx_on;}
void tr_v3_tx_tone(void *ctx,unsigned hz){
 (void)ctx;if(!tx_on)return;BK4819_EnterTxMute();BK4819_SetAF(BK4819_AF_MUTE);
 BK4819_WriteRegister(BK4819_REG_70,BK4819_REG_70_ENABLE_TONE1|(66u<<BK4819_REG_70_SHIFT_TONE1_TUNING_GAIN));
 BK4819_EnableTXLink();BK4819_SetScrambleFrequencyControlWord(hz);BK4819_ExitTxMute();
}
static void tx_stop(void *ctx){
 (void)ctx;
 if(pa_safe&&!tx_on)return;
 /* Always force PA off, even after a partial start or stale software state. */
 AUDIO_AudioPathOff();
 BK4819_EnterTxMute();BK4819_SetupPowerAmplifier(0,0);BK4819_WriteRegister(BK4819_REG_70,0);
 BK4819_ToggleGpioOut(BK4819_GPIO1_PIN29_PA_ENABLE,false);
 tr_v3_led(0,0);
 BK4819_ToggleGpioOut(BK4819_GPIO0_PIN28_RX_ENABLE,true);
 BK4819_RX_TurnOn();tr_v3_rx_invalidate();tx_on=false;pa_safe=true;
}

void tr_v3_tx_bind(TrState *s,TrTxIO *io){*io=(TrTxIO){s,tx_start,tx_active,tx_stop};}
