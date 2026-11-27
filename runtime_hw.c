#include "runtime_hw.h"
#include "runtime.h"
#include "rx_store.h"
#include "driver/eeprom.h"
#include "integration.h"
#include "probe_hw.h"
#include "audio.h"
#include "driver/bk4819.h"
#include "driver/keyboard.h"
#include "driver/st7565.h"
#include "driver/backlight.h"
#include "helper/battery.h"
#include "board.h"
#include "radio.h"
#include "settings.h"
#include "misc.h"
#include "driver/bk4819-regs.h"
#include <string.h>
#include "timing.h"
#ifdef ENABLE_UART
#include "bsp/dp32g030/uart.h"
#endif
/* Debugger-readable counters; no blocking UART output. */
volatile TrTiming tr_diag_tune,tr_diag_read,tr_diag_gap,tr_diag_tick,tr_diag_lcd,tr_diag_cycle;
volatile uint32_t tr_diag_late,tr_diag_missed;
/* Fixed little-endian diagnostic frame: magic, sequence, 6 triples, late, missed. */
#ifdef ENABLE_UART
static uint32_t diag_frame[22];
static unsigned diag_pos=sizeof diag_frame;
static uint32_t diag_seq,diag_last;
static void diag_poll(uint32_t ms){
 if(diag_pos==sizeof diag_frame && ms-diag_last>=1000u){
  diag_last=ms;diag_frame[0]=0x31445254u;diag_frame[1]=++diag_seq;
  volatile TrTiming *const stats[]={&tr_diag_tune,&tr_diag_read,&tr_diag_gap,&tr_diag_tick,&tr_diag_lcd,&tr_diag_cycle};
  for(unsigned i=0;i<6;i++){diag_frame[2+3*i]=stats[i]->count;diag_frame[3+3*i]=stats[i]->min;diag_frame[4+3*i]=stats[i]->max;}
  diag_frame[20]=tr_diag_late;diag_frame[21]=tr_diag_missed;diag_pos=0;
 }
 if(diag_pos<sizeof diag_frame && !(UART1->IF & UART_IF_TXFIFO_FULL_MASK))UART1->TDR=((const uint8_t*)diag_frame)[diag_pos++];
}
#endif
static uint32_t last_sample,last_a;
static bool have_sample,have_a;
static TrRuntime runtime;
static TrProbeHw hw;
static TrProbeIO probe;

/* Reserved legacy user-channel records 0..7; never calibration.
 * Explicit save only: long EXIT while outside menu/edit. */
#define RX_STORE_A 0x0000u
#define RX_STORE_B 0x0040u
static uint32_t store_seq;
static unsigned store_bank;
static void store_load(void){
 uint8_t a[64],b[64];TrState x=gTriple,y=gTriple;
 EEPROM_ReadBuffer(RX_STORE_A,a,64);EEPROM_ReadBuffer(RX_STORE_B,b,64);
 bool va=tr_store_decode(a,&x),vb=tr_store_decode(b,&y);
 if(vb&&(!va||(int32_t)(tr_store_get(b+4,4)-tr_store_get(a+4,4))>0)){gTriple=y;store_seq=tr_store_get(b+4,4);store_bank=1;}
 else if(va){gTriple=x;store_seq=tr_store_get(a+4,4);store_bank=0;}
}
static bool store_save(void){
 uint8_t b[64],check[64];unsigned bank=store_bank^1u;uint16_t addr=bank?RX_STORE_B:RX_STORE_A;
 tr_store_encode(b,&gTriple,store_seq+1u);
 for(unsigned i=0;i<64;i+=8)EEPROM_WriteBuffer(addr+i,b+i);
 EEPROM_ReadBuffer(addr,check,64);
 if(memcmp(b,check,64))return false;
 store_bank=bank;store_seq++;return true;
}
/* Keep the demodulator running while the external speaker path is muted.
 * The software detector owns audio gating; hardware SQL uses base SQL=0. */
static TrMod active_mod;
static bool rx_config_valid;
static void mute(void *ctx,bool m){
 (void)ctx;
 if(m)AUDIO_AudioPathOff();
 else if(rx_config_valid)AUDIO_AudioPathOn();
}
static void configure_rx(TrMod mod){
 bool am=mod==TR_AM;
 if(!rx_config_valid){
  BK4819_SetupSquelch(0,0,127,127,255,255);
  unsigned gain=gEeprom.VOLUME_GAIN,dac=gEeprom.DAC_GAIN;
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
 BK4819_SetAF(am?BK4819_AF_AM:BK4819_AF_FM);
 active_mod=mod;rx_config_valid=true;
}
static bool tune(void *ctx,uint32_t hz,TrMod mod){
 (void)ctx;AUDIO_AudioPathOff();
 uint32_t t=probe.clock_us(probe.ctx);
 configure_rx(mod);
 bool ok=probe.tune_rx(probe.ctx,hz);
 if(!ok)rx_config_valid=false;
 tr_timing_add(&tr_diag_tune,probe.clock_us(probe.ctx)-t);
 have_sample=false;return ok;
}
static bool sample(void *ctx,TrProbeSample *p){(void)ctx;uint32_t t=probe.clock_us(probe.ctx);if(have_sample){uint32_t gap=t-last_sample;tr_timing_add(&tr_diag_gap,gap);if(gap>1000u)tr_diag_late++;if(gap>=2000u)tr_diag_missed+=gap/1000u-1u;}last_sample=t;have_sample=true;bool ok=probe.read(probe.ctx,p);tr_timing_add(&tr_diag_read,probe.clock_us(probe.ctx)-t);return ok;}
/* Experimental absolute RSSI threshold, not calibrated. */
static bool carrier(void *ctx,const TrProbeSample *p,uint8_t *strength){(void)ctx;unsigned r=p->rssi;*strength=r>300?100:r<100?0:(r-100)/2;return r>=100;}
/* One hardware transmitter, independent of the selected display slot. */
static VFO_Info_t tx_vfo;
static bool tx_on;
static bool tx_inhibit(void){
 return gBatteryDisplayLevel==0 || gBatteryDisplayLevel>6 || SerialConfigInProgress();
}
static bool tx_start(void *ctx,unsigned owner,TrPower power){
 const TrState *s=ctx;
 if(owner>=TR_COUNT || tx_on || tx_inhibit())return false;
 const TrSlot *v=&s->slot[owner];
 if(v->mode!=TR_MARINE && v->mode!=TR_RIVER)return false;
 const TrProfile *p=&v->profile[v->mode];
 if(!p->tx_allowed || !tr_rx_frequency_valid(p->tx_hz) || TX_freq_check(p->tx_hz/10)!=0)return false;
 if(power>TR_HIGH)return false;
 memset(&tx_vfo,0,sizeof tx_vfo);
 tx_vfo.pRX=&tx_vfo.freq_config_RX;tx_vfo.pTX=&tx_vfo.freq_config_TX;
 tx_vfo.pRX->Frequency=p->rx_hz/10;tx_vfo.pTX->Frequency=p->tx_hz/10;
 tx_vfo.Modulation=MODULATION_FM;
 tx_vfo.CHANNEL_BANDWIDTH=tr_mod(v)==TR_FMW?BK4819_FILTER_BW_WIDE:BK4819_FILTER_BW_NARROW;
 tx_vfo.OUTPUT_POWER=power==TR_HIGH?OUTPUT_POWER_HIGH:power==TR_MID?OUTPUT_POWER_MID:OUTPUT_POWER_LOW1;
 RADIO_ConfigureSquelchAndOutputPower(&tx_vfo);
 VFO_Info_t *old_current=gCurrentVfo,*old_rx=gRxVfo;
 gCurrentVfo=&tx_vfo;gRxVfo=&tx_vfo;
 AUDIO_AudioPathOff();rx_config_valid=false;
 BK4819_DisableDTMF();BK4819_DisableScramble();
 BK4819_WriteRegister(BK4819_REG_7D,0xE940|(gEeprom.MIC_SENSITIVITY_TUNING&0x1f));
 RADIO_SetTxParameters();
 gCurrentVfo=old_current;gRxVfo=old_rx;
 BK4819_ToggleGpioOut(BK4819_GPIO5_PIN1_RED,true);
 tx_on=true;return true;
}
static bool tx_active(void *ctx){(void)ctx;return tx_on;}
static void tx_stop(void *ctx){
 (void)ctx;if(!tx_on)return;
 BK4819_EnterTxMute();BK4819_SetupPowerAmplifier(0,0);
 BK4819_ToggleGpioOut(BK4819_GPIO1_PIN29_PA_ENABLE,false);
 BK4819_ToggleGpioOut(BK4819_GPIO5_PIN1_RED,false);
 BK4819_ToggleGpioOut(BK4819_GPIO0_PIN28_RX_ENABLE,true);
 BK4819_RX_TurnOn();rx_config_valid=false;tx_on=false;have_sample=false;
}
static TrKey keymap(KEY_Code_t k){if(k<=KEY_9)return (TrKey)k;switch(k){case KEY_MENU:return KM;case KEY_UP:return KUP;case KEY_DOWN:return KDOWN;case KEY_EXIT:return KEXIT;case KEY_STAR:return KSTAR;case KEY_F:return KF;default:return KNONE;}}
_Noreturn void TRIPLE_Run(void){
 TRIPLE_InitOnce();store_load();tr_runtime_init(&runtime);tr_probe_hw_init(&hw,&probe);
 mute(0,true);BK4819_SetupPowerAmplifier(0,0);BK4819_ToggleGpioOut(BK4819_GPIO1_PIN29_PA_ENABLE,false);BK4819_ToggleGpioOut(BK4819_GPIO0_PIN28_RX_ENABLE,true);
 const TrTxIO tx_io={&gTriple,tx_start,tx_active,tx_stop};
 uint32_t battery_ms=0;unsigned battery_index=0;
 const TrRxIO io={mute,tune,sample,0,carrier};uint32_t last=probe.clock_us(probe.ctx),ms=0,rem=0,draw=0,keys=0;uint8_t raw=0;TrKey key=KNONE,candidate=KNONE;uint32_t key_since=0;bool lit=false;unsigned page=8;
 for(;;){uint32_t us=probe.clock_us(probe.ctx);uint32_t delta=us-last;last=us;ms+=delta/1000;rem+=delta%1000;ms+=rem/1000;rem%=1000;
 if(us-keys>=5000u){keys=us;TrKey k=keymap(KEYBOARD_PollTriple(&raw));if(k!=candidate){candidate=k;key_since=ms;}else if(ms-key_since>=20u)key=candidate;}
 int oldslot=runtime.rx.slot;TrRxPhase oldphase=runtime.rx.phase;uint32_t t=probe.clock_us(probe.ctx);
 if(ms-battery_ms>=125u){battery_ms=ms;BOARD_ADC_GetBatteryInfo(&gBatteryVoltages[battery_index++%4],&gBatteryCurrent);BATTERY_GetReadings(false);}
 TrEvent ev=tr_runtime_tick_tx(&runtime,&gTriple,&io,&tx_io,t,ms,key,raw,tx_inhibit());
 if(ev==EV_SAVE){mute(0,true);tr_sched_init(&runtime.rx);memset(runtime.q,0,sizeof runtime.q);runtime.notice=store_save()?1:2;runtime.notice_since=ms;}
 tr_timing_add(&tr_diag_tick,probe.clock_us(probe.ctx)-t);
#ifdef ENABLE_UART
 diag_poll(ms);
#endif
 if(runtime.rx.phase==TR_SETTLE && (oldslot!=runtime.rx.slot||oldphase!=TR_SETTLE) && runtime.rx.slot==0){if(have_a)tr_timing_add(&tr_diag_cycle,t-last_a);last_a=t;have_a=true;}
 if(runtime.rx.phase==TR_IDLE||runtime.rx.phase==TR_MONITOR)have_sample=false;
 bool active=runtime.tx.phase==TX_ACTIVE||runtime.rx.phase==TR_ACTIVE||runtime.rx.phase==TR_MONITOR||runtime.keys.diagnostic||runtime.keys.menu||runtime.keys.edit||key!=KNONE||(runtime.notice&&ms-runtime.notice_since<1500u);if(active!=lit){lit=active;BACKLIGHT_SetBrightness(lit?5:0);}
 if(runtime.rx.phase==TR_IDLE || runtime.rx.phase==TR_ZERO || runtime.rx.phase==TR_MONITOR || (runtime.rx.phase==TR_ACTIVE && (uint32_t)(t-runtime.rx.window.start)<500u) || (runtime.rx.phase==TR_SETTLE && us-runtime.rx.since<2000u)){
 if(page==8 && ms-draw>=100u){draw=ms;TrDisplayView v;tr_runtime_view(&runtime,&gTriple,ms,gBatteryDisplayLevel,&v);tr_display_split(gStatusLine,gFrameBuffer,&v);page=0;}
 if(page<8){uint32_t lcd_start=probe.clock_us(probe.ctx);if(page==0)ST7565_BlitStatusLine();else ST7565_BlitLine(page-1);page++;tr_timing_add(&tr_diag_lcd,probe.clock_us(probe.ctx)-lcd_start); }
 }
 }
}
