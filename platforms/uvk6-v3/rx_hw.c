#include "rx_hw.h"
#include "probe_hw.h"
#include "driver/bk4819.h"
#include "driver/gpio.h"
#include "audio.h"
#include "factory_hw.h"
#include "dcs.h"
static TrMod active_mod;
static bool rx_config_valid;
void tr_v3_rx_invalidate(void){AUDIO_AudioPathOff();rx_config_valid=false;}
static void mute(void *ctx,bool m){(void)ctx;if(m)AUDIO_AudioPathOff();else if(rx_config_valid)AUDIO_AudioPathOn();}
static void configure_rx(TrMod mod){
 bool am=mod==TR_AM;
 if(!rx_config_valid){
  BK4819_SetupSquelch(0,0,127,127,255,255);
  unsigned gain=tr_v3_volume_gain,dac=tr_v3_dac_gain;
  if(gain>63)gain=58;
  if(dac>15)dac=8;
  BK4819_WriteRegister(BK4819_REG_48,(11u<<12)|(gain<<4)|dac);
  BK4819_WriteRegister(BK4819_REG_3D,0x2AAB);
 }
 if(!rx_config_valid || (active_mod==TR_AM)!=am){
  BK4819_InitAGC(am);
  BK4819_SetAGC(true);
  BK4819_SetRegValue(afcDisableRegSpec,am);
 }
 if(!rx_config_valid || active_mod!=mod){
  BK4819_SetFilterBandwidth(mod==TR_FMW?BK4819_FILTER_BW_WIDE:BK4819_FILTER_BW_NARROW,false);
 }
 /* V3 BK4829 AM demodulator sequence from pinned RADIO_SetModulation. */
 if(!rx_config_valid||(active_mod==TR_AM)!=am){
  uint16_t reg=BK4819_ReadRegister(0x31);
  BK4819_WriteRegister(0x31,am?(reg|1u):(reg&0xfffeu));
  BK4819_WriteRegister(0x42,am?0x6f5c:0x6b5a);
  BK4819_WriteRegister(0x2a,am?0x7434:0x7400);
  if(!am){BK4819_WriteRegister(0x2b,0);BK4819_WriteRegister(0x2f,0x9890);}
  BK4819_WriteRegister(0x54,0x9009);BK4819_WriteRegister(0x55,0x31a9);
 }
 BK4819_SetAF(BK4819_AF_FM);
 active_mod=mod;rx_config_valid=true;
}

static bool tune(void *ctx,uint32_t hz,TrMod mod){
 TrScheduler *r=&((TrRuntime*)ctx)->rx;
 AUDIO_AudioPathOff();
 if(hz<50000000u||hz>600000000u||hz%10u){rx_config_valid=false;return false;}
 configure_rx(mod);
 BK4819_SetFrequency(hz/10u);
 BK4819_PickRXFilterPathBasedOnFrequency(hz/10u);
 BK4819_RX_TurnOn();
 unsigned i=r->slot;
 unsigned type=i<3?r->tone_type[i]:0,code=i<3?r->tone_code[i]:0;
 BK4819_WriteRegister(BK4819_REG_3F,0);
 if(type==1&&code<50){BK4819_SetCTCSSFrequency(CTCSS_Options[code]);BK4819_WriteRegister(BK4819_REG_3F,BK4819_REG_3F_CTCSS_FOUND|BK4819_REG_3F_CTCSS_LOST);}
 else if(type>=2&&type<=3&&code<104){BK4819_SetCDCSSCodeWord(DCS_GetGolayCodeWord((DCS_CodeType_t)type,code));BK4819_WriteRegister(BK4819_REG_3F,BK4819_REG_3F_CDCSS_FOUND|BK4819_REG_3F_CDCSS_LOST);}
 BK4819_WriteRegister(BK4819_REG_02,0);

 return true;
}
static bool sample(void *ctx,TrProbeSample *p){
 TrScheduler *r=&((TrRuntime*)ctx)->rx;
 TrProbeIO probe;tr_v3_probe_bind(&probe);
 uint32_t t=tr_v3_clock_us(0);
 bool ok=probe.read(probe.ctx,p);
 if(ok && r->slot>=0 && r->slot<3){
  unsigned type=r->tone_type[r->slot];
  if(type&&(BK4819_ReadRegister(BK4819_REG_0C)&1u)){
   BK4819_WriteRegister(BK4819_REG_02,0);
   uint16_t flags=BK4819_ReadRegister(BK4819_REG_02);
   if(flags&(type==1?BK4819_REG_02_CTCSS_FOUND:BK4819_REG_02_CDCSS_FOUND))r->tone_match=true;
   if(flags&(type==1?BK4819_REG_02_CTCSS_LOST:BK4819_REG_02_CDCSS_LOST))r->tone_match=false;
  }
  unsigned slot=(unsigned)r->slot;
  if(type&&(r->tone_wait||r->phase==TR_ACTIVE)&&t-r->css_poll_us>=20000u){
   r->css_poll_us=t;
   uint32_t word=0;uint16_t freq=0;uint8_t kind=0,code=255;
   BK4819_CssScanResult_t result=BK4819_GetCxCSSScanResult(&word,&freq);
   if(result==BK4819_CSS_RESULT_CTCSS){code=DCS_GetCtcssCode(freq);if(code<50)kind=1;}
   else if(result==BK4819_CSS_RESULT_CDCSS){code=DCS_GetCdcssCode(word&0x7FFFFFu);if(code<104)kind=2;else{code=DCS_GetCdcssCode((~word)&0x7FFFFFu);if(code<104)kind=3;}}
   if(kind){r->received_type[slot]=kind;r->received_code[slot]=code;r->received_ms[slot]=t/1000u;}
  }
  uint8_t af=BK4819_ReadRegister(BK4819_REG_6F)&0x7Fu;
  r->af_current=af;r->af_available=true;

 }

 return ok;
}
static bool carrier(void *ctx,const TrProbeSample *p,uint8_t *strength){(void)ctx;unsigned r=p->rssi;*strength=r>300?100:r<100?0:(r-100)/2;return r>=100;}

void tr_v3_rx_bind(TrRuntime *runtime,TrRxIO *io){
 *io=(TrRxIO){mute,tune,sample,runtime,carrier};
}
