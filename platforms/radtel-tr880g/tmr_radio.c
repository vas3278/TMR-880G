#include "tmr_radio.h"
#include <string.h>
/* Related RT880 stock 1.16 RX route A: 64..260 MHz => A33=0x10,
 * 260..600 MHz => A33=0x20, PF0 LOW. Neutral frequency correction:
 * factory calibration is not loaded; no claim of calibrated frequency/RSSI.
 * All writes to B and TX functions are absent. */
static bool put(RtTmrRadio *r,uint8_t reg,uint16_t v){return !bsp_rf_rx_write(r->rf,reg,v);}
static bool get(RtTmrRadio *r,uint8_t reg,uint16_t *v){return !bsp_rf_rx_read(r->rf,reg,v)&&*v!=0xffffu;}
void rt_tmr_radio_quiet(RtTmrRadio *r){
 bool audio=!bsp_rf_rx_audio(r->rf,false);
 bool a=put(r,0x33,0),b=put(r,0x36,0x007f),c=put(r,0x30,0);
 r->tuned=false;r->muted=true;
 if(!audio||!a||!b||!c)r->fault=true;
}
void rt_tmr_radio_off(RtTmrRadio *r){
 (void)bsp_rf_rx_audio(r->rf,false);
 bool a=put(r,0x33,0),b=put(r,0x36,0x007f),c=put(r,0x30,0),d=put(r,0x37,0x1d0f);
 r->tuned=false;r->muted=true;
 if(!a||!b||!c||!d)r->fault=true;
}
static bool fail(RtTmrRadio *r){r->errors++;r->fault=true;rt_tmr_radio_off(r);return false;}
void rt_tmr_radio_init(RtTmrRadio *r,bsp_rf *rf){memset(r,0,sizeof *r);r->rf=rf;r->muted=true;r->rx_dac_gain=TR_RX_DAC_DEFAULT;
#ifdef RT_AIS_UNIFIED
 /* Same warm acquisition path in every receive mode of the combined firmware. */
 r->fast_rx=true;
#endif
}
bool rt_tmr_radio_gain(RtTmrRadio *r,unsigned gain){
 if(gain>TR_RX_DAC_MAX||r->fault)return false;
 if(r->rx_dac_gain==gain)return true;
 if(r->tuned){
  uint16_t v=0,expected=(uint16_t)(0xb0a0u|gain);
  if(!put(r,0x48,expected)||!get(r,0x48,&v)||v!=expected)return fail(r);
 }
 r->rx_dac_gain=(uint8_t)gain;return true;
}
static void mute(void *ctx,bool on){
 RtTmrRadio *r=ctx;
 if(!on&&(!r->tuned||r->fault))return;
 if(r->muted==on)return;
 if(bsp_rf_rx_audio(r->rf,!on)){(void)fail(r);return;}
 r->muted=on;
}
static bool tune(void *ctx,uint32_t hz,TrMod mod){
 RtTmrRadio *r=ctx;
 bool prepared=r->prequiet_once;r->prequiet_once=false;
 if(r->fault)return false;
 if(hz<=64000000u||hz>600000000u||hz%10u||mod>TR_AM){if(r->tuned)rt_tmr_radio_off(r);return false;}
 if(r->tuned&&r->hz==hz&&r->mod==mod)return true;
 /* Only skip the cold pre-VCO wait when RX power is actually still on.
    Caller still observes the full post-tune settle window. */
 uint16_t power=0;bool warm=r->fast_rx&&r->tunes&&get(r,0x37,&power)&&power==0x1f0f;
 r->last_tune_cold=!warm;
 if(warm){if(!prepared||r->tuned)rt_tmr_radio_quiet(r);}
 else rt_tmr_radio_off(r);
 if(r->fault)return false;
 static const uint16_t init[][2]={{0x13,0x03be},{0x12,0x037b},{0x11,0x027b},{0x10,0x007a},{0x14,0x0019},{0x49,0x2a38},{0x7b,0x8420}};
 if(!r->tunes)for(unsigned i=0;i<sizeof init/sizeof init[0];i++)if(!put(r,init[i][0],init[i][1]))return fail(r);
 uint32_t f=hz/10u;uint16_t route=hz<260000000u?0x10:0x20;
 if(bsp_rf_rx_route(r->rf)||!put(r,0x43,mod==TR_FMW?0x3028:0x4048)||
    !put(r,0x38,(uint16_t)f)||!put(r,0x39,(uint16_t)(f>>16))||!put(r,0x51,0)||
    !put(r,0x47,mod==TR_AM?0x6740:0x6140)||!put(r,0x48,(uint16_t)(0xb0a0u|r->rx_dac_gain))||
    !put(r,0x37,0x1f0f))return fail(r);
 /* Match stock RX delay after power profile, before starting VCO calibration.
    The crystal stays powered during retunes. Scheduler settle follows tune. */
 if(!r->rf->delay_us)return fail(r);
 if(!warm)r->rf->delay_us(r->rf->io?r->rf->io->ctx:0,10000u);
 if(!put(r,0x30,0x0200)||!put(r,0x30,0xbff1)||!put(r,0x33,route))return fail(r);
 uint16_t lo,hi,gate,pa,link;
 if(!get(r,0x38,&lo)||!get(r,0x39,&hi)||!get(r,0x33,&gate)||!get(r,0x36,&pa)||!get(r,0x30,&link)||
    lo!=(uint16_t)f||hi!=(uint16_t)(f>>16)||gate!=route||pa!=0x007f||link!=0xbff1)return fail(r);
 r->hz=hz;r->mod=mod;r->tuned=true;r->tunes++;return true;
}
static bool sample(void *ctx,TrProbeSample *p){
 RtTmrRadio *r=ctx;uint16_t a,b,c,d;
 if(!r->tuned||r->fault)return false;
 if(!get(r,0x67,&a)||!get(r,0x65,&b)||!get(r,0x63,&c)||!get(r,0x64,&d))return fail(r);
 *p=(TrProbeSample){.rssi=a&511u,.noise=b&127u,.glitch=c&255u,.voice=d};r->samples++;return true;
}
TrRxIO rt_tmr_radio_io(RtTmrRadio *r){return (TrRxIO){.ctx=r,.mute=mute,.tune=tune,.sample=sample};}
TrKey rt_tmr_key(uint16_t matrix){
 static const TrKey keys[]={K1,K4,K7,KSTAR,K2,K5,K8,K0,K3,K6,K9,KF,KM,KUP,KDOWN,KEXIT};
 for(unsigned i=0;i<16;i++)if(matrix==(1u<<i))return keys[i];
 return KNONE;
}
uint8_t rt_tmr_ptt(unsigned main,unsigned adc){
 /* Main PTT and measured two side levels. ALARM is never TX.
    Physical SIDE1/2 order must still be confirmed. */
 if(adc>=4000u&&adc<=4095u)return (uint8_t)(main?1u:0u);
 if(adc>=2850u&&adc<=3100u)return 0xffu; /* alarm is neither PTT nor qualified release */
 if(adc<1300u||adc>=2850u)return 0xffu; /* unknown ADC/chord fails closed */
 unsigned side=adc<2000u?4u:2u;
 return (uint8_t)((main?1u:0u)|side);
}
