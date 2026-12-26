#include "triple/runtime_hw.h"
#include "triple/runtime.h"
#include "triple/lcd_dirty.h"
#include "triple/rx_store.h"
#include "triple/cal_store.h"
#include "triple/user_store.h"
#include "driver/eeprom.h"
#include "triple/integration.h"
#include "triple/probe_hw.h"
#include "audio.h"
#include "driver/bk4819.h"
#include "driver/keyboard.h"
#include "driver/st7565.h"
#include "driver/backlight.h"
#include "helper/battery.h"
#include "board.h"
#include "radio.h"
#include "dcs.h"
#include "settings.h"
#include "misc.h"
#include "driver/bk4819-regs.h"
#include <string.h>
#include "triple/timing.h"
#ifdef ENABLE_UART
#include "bsp/dp32g030/uart.h"
#include "bsp/dp32g030/syscon.h"
#endif
static TrRuntime runtime;
static TrProbeHw hw;
static TrProbeIO probe;
/* AF diagnostic only; keep legacy VOX and detector unchanged. */

/* Reserved legacy user-channel records 0..7; never calibration.
 * Explicit save only: long EXIT while outside menu/edit. */
#define RX_STORE_A 0x0000u
#define RX_STORE_B 0x0040u
/* Within former stock channel space, outside both Triple user banks. */
#define CAL_A 0x06A0u
#define CAL_B 0x1570u
_Static_assert(TR_USER_BANK_A+TR_USER_BANK_SIZE<=CAL_A && CAL_A+64u<=TR_USER_BANK_B,"cal A overlap");
_Static_assert(TR_USER_BANK_B+TR_USER_BANK_SIZE<=CAL_B && CAL_B+64u<=0x1BD0u,"cal B overlap");
static uint32_t cal_seq;
static unsigned cal_bank;
static TrSqlCal cal_saved;static TrRssiCal rssi_saved[3];
static void cal_load(void){
 uint8_t b[64];bool valid=false;
 for(unsigned i=0;i<2;i++){
  EEPROM_ReadBuffer(i?CAL_B:CAL_A,b,64);
  if((!valid||(int32_t)(tr_store_get(b+4,4)-cal_seq)>0)&&tr_cal_state_decode(b,&gTriple)){
   cal_seq=tr_store_get(b+4,4);cal_bank=i;valid=true;
  }
 }
 cal_saved=gTriple.sql_cal;memcpy(rssi_saved,gTriple.rssi_cal,sizeof rssi_saved);
}
static bool cal_save(void){
 if(!memcmp(&cal_saved,&gTriple.sql_cal,sizeof cal_saved)&&!memcmp(rssi_saved,gTriple.rssi_cal,sizeof rssi_saved))return true;
 uint8_t b[64],check[64],invalid[8]={0};unsigned bank=cal_bank^1u;uint16_t a=bank?CAL_B:CAL_A;
 tr_cal_state_encode(b,&gTriple,cal_seq+1u);
 EEPROM_WriteBuffer(a,invalid);
 for(unsigned i=8;i<64;i+=8)EEPROM_WriteBuffer(a+i,b+i);
 EEPROM_WriteBuffer(a,b);EEPROM_ReadBuffer(a,check,64);
 if(memcmp(b,check,64))return false;
 cal_bank=bank;cal_seq++;cal_saved=gTriple.sql_cal;memcpy(rssi_saved,gTriple.rssi_cal,sizeof rssi_saved);return true;
}
static uint32_t store_seq;
static unsigned store_bank;
static uint32_t user_seq;
static unsigned user_bank;
static uint16_t user_addr(unsigned bank){return bank?TR_USER_BANK_B:TR_USER_BANK_A;}
static bool user_check(unsigned bank,uint8_t h[32]){
 uint16_t a=user_addr(bank);uint8_t b[24];TrUserChannel ch;
 EEPROM_ReadBuffer(a,h,32);
 if(tr_store_get(h,4)!=0x37525355u||h[8]>TR_USER_MAX)return false;
 uint32_t crc=tr_user_crc_add(~0u,h+4,24);
 for(unsigned i=0;i<h[8];i++){EEPROM_ReadBuffer(a+32+i*24,b,24);if(!tr_user_decode(b,&ch))return false;crc=tr_user_crc_add(crc,b,24);}
 return ~crc==tr_store_get(h+28,4);
}
static bool settings_v4;
static void user_load(void){
 uint8_t a[32],b[32],rec[24];bool va=user_check(0,a),vb=user_check(1,b);
 if(!va&&!vb)return;
 user_bank=vb&&(!va||(int32_t)(tr_store_get(b+4,4)-tr_store_get(a+4,4))>0);
 const uint8_t *h=user_bank?b:a;user_seq=tr_store_get(h+4,4);gTriple.user_count=h[8];
 for(unsigned i=0;i<h[8];i++){EEPROM_ReadBuffer(user_addr(user_bank)+32+i*24,rec,24);tr_user_decode(rec,&gTriple.users[i]);}
 for(unsigned i=0;i<TR_COUNT;i++){unsigned idx=settings_v4?gTriple.slot[i].user_index:h[9+i];if(idx<gTriple.user_count){bool enabled=gTriple.slot[i].rx_enabled;unsigned sql=gTriple.slot[i].sql;tr_user_select(&gTriple,i,idx);gTriple.slot[i].rx_enabled=enabled;gTriple.slot[i].sql=sql;}}
}
static bool user_save(void){
 unsigned bank=user_bank^1u;uint16_t a=user_addr(bank);uint8_t h[32]={0},b[24],check[32];
 tr_store_put(h,4,0x37525355u);tr_store_put(h+4,4,user_seq+1);h[8]=gTriple.user_count;
 for(unsigned i=0;i<TR_COUNT;i++)h[9+i]=gTriple.slot[i].mode==TR_MEMORY?gTriple.slot[i].user_index:255;
 uint32_t crc=tr_user_crc_add(~0u,h+4,24);
 uint8_t invalid[8]={0};EEPROM_WriteBuffer(a,invalid);
 for(unsigned i=0;i<h[8];i++){tr_user_encode(b,&gTriple.users[i]);crc=tr_user_crc_add(crc,b,24);for(unsigned j=0;j<24;j+=8)EEPROM_WriteBuffer(a+32+i*24+j,b+j);}
 tr_store_put(h+28,4,~crc);for(unsigned j=8;j<32;j+=8)EEPROM_WriteBuffer(a+j,h+j);EEPROM_WriteBuffer(a,h);
 if(!user_check(bank,check)||memcmp(h,check,32))return false;
 user_bank=bank;user_seq++;return true;
}
static void store_load(void){
 uint8_t a[64],b[64];
 EEPROM_ReadBuffer(RX_STORE_A,a,64);EEPROM_ReadBuffer(RX_STORE_B,b,64);
 bool va=tr_store_decode(a,&gTriple);
 if(va){store_seq=tr_store_get(a+4,4);store_bank=0;settings_v4=tr_store_get(a,4)==0x34585254u;}
 if((!va||(int32_t)(tr_store_get(b+4,4)-store_seq)>0)&&tr_store_decode(b,&gTriple)){store_seq=tr_store_get(b+4,4);store_bank=1;settings_v4=tr_store_get(b,4)==0x34585254u;}
}
static bool store_save(void){
 uint8_t b[64],check[64];unsigned bank=store_bank^1u;uint16_t addr=bank?RX_STORE_B:RX_STORE_A;
 tr_store_encode(b,&gTriple,store_seq+1u);
 for(unsigned i=0;i<64;i+=8)EEPROM_WriteBuffer(addr+i,b+i);
 EEPROM_ReadBuffer(addr,check,64);
 if(memcmp(b,check,64))return false;
 store_bank=bank;store_seq++;return cal_save();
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
 configure_rx(mod);
 bool ok=probe.tune_rx(probe.ctx,hz);
 unsigned i=runtime.rx.slot;
 unsigned type=i<3?runtime.rx.tone_type[i]:0,code=i<3?runtime.rx.tone_code[i]:0;
 BK4819_WriteRegister(BK4819_REG_3F,0);
 if(type==1&&code<50){BK4819_SetCTCSSFrequency(CTCSS_Options[code]);BK4819_WriteRegister(BK4819_REG_3F,BK4819_REG_3F_CTCSS_FOUND|BK4819_REG_3F_CTCSS_LOST);}
 else if(type>=2&&type<=3&&code<104){BK4819_SetCDCSSCodeWord(DCS_GetGolayCodeWord((DCS_CodeType_t)type,code));BK4819_WriteRegister(BK4819_REG_3F,BK4819_REG_3F_CDCSS_FOUND|BK4819_REG_3F_CDCSS_LOST);}
 BK4819_WriteRegister(BK4819_REG_02,0);
 if(!ok)rx_config_valid=false;
 return ok;
}
static bool sample(void *ctx,TrProbeSample *p){(void)ctx;uint32_t t=probe.clock_us(probe.ctx);bool ok=probe.read(probe.ctx,p);
 if(ok && runtime.rx.slot>=0 && runtime.rx.slot<3){
  unsigned type=runtime.rx.tone_type[runtime.rx.slot];
  if(type&&(BK4819_ReadRegister(BK4819_REG_0C)&1u)){
   BK4819_WriteRegister(BK4819_REG_02,0);
   uint16_t flags=BK4819_ReadRegister(BK4819_REG_02);
   if(flags&(type==1?BK4819_REG_02_CTCSS_FOUND:BK4819_REG_02_CDCSS_FOUND))runtime.rx.tone_match=true;
   if(flags&(type==1?BK4819_REG_02_CTCSS_LOST:BK4819_REG_02_CDCSS_LOST))runtime.rx.tone_match=false;
  }
  unsigned slot=(unsigned)runtime.rx.slot;
  if(type&&(runtime.rx.tone_wait||runtime.rx.phase==TR_ACTIVE)&&t-runtime.rx.css_poll_us>=20000u){
   runtime.rx.css_poll_us=t;
   uint32_t word=0;uint16_t freq=0;uint8_t kind=0,code=255;
   BK4819_CssScanResult_t result=BK4819_GetCxCSSScanResult(&word,&freq);
   if(result==BK4819_CSS_RESULT_CTCSS){code=DCS_GetCtcssCode(freq);if(code<50)kind=1;}
   else if(result==BK4819_CSS_RESULT_CDCSS){code=DCS_GetCdcssCode(word&0x7FFFFFu);if(code<104)kind=2;else{code=DCS_GetCdcssCode((~word)&0x7FFFFFu);if(code<104)kind=3;}}
   if(kind){runtime.rx.received_type[slot]=kind;runtime.rx.received_code[slot]=code;runtime.rx.received_ms[slot]=t/1000u;}
  }
  uint8_t af=BK4819_ReadRegister(BK4819_REG_6F)&0x7Fu;
  runtime.rx.af_current=af;runtime.rx.af_available=true;

 }
 return ok;}
/* Experimental absolute RSSI threshold, not calibrated. */
static bool carrier(void *ctx,const TrProbeSample *p,uint8_t *strength){(void)ctx;unsigned r=p->rssi;*strength=r>300?100:r<100?0:(r-100)/2;return r>=100;}
/* One hardware transmitter, independent of the selected display slot. */
static VFO_Info_t tx_vfo;
static bool tx_on;
static uint8_t led_state=255;
static void led_set(uint8_t state){
 if(state==led_state)return;
 BK4819_ToggleGpioOut(BK4819_GPIO6_PIN2_GREEN,(state&1u)!=0);
 BK4819_ToggleGpioOut(BK4819_GPIO5_PIN1_RED,(state&2u)!=0);
 led_state=state;
}
static void led_tick(uint32_t ms){
 if(tx_on){led_set(2);return;}
 if(!gTriple.led_mode){led_set(0);return;}
 if(runtime.rx.phase==TR_ACTIVE||runtime.rx.phase==TR_MONITOR||runtime.rx.phase==TR_ZERO){led_set(1);return;}
 if(gTriple.led_mode==1){led_set(0);return;}
 unsigned span=(unsigned)gTriple.led_cycle*250u,pulse=gTriple.led_pulse,small=pulse*7u/3u;
 unsigned i=(ms%(span*4u))/span,t=ms%span;
 unsigned yellow=span*3u/5u;if(small*2u+pulse>yellow)small=(yellow-pulse)/2u;
 unsigned second=yellow+small;if(second+pulse>span)second=span-pulse;
 uint8_t state=0;
 if(i<3&&gTriple.slot[i].rx_enabled&&runtime.q[i].signal&&ms-runtime.q[i].last_signal_ms<1000u){
  if(t/small<=i&&t%small<pulse)state=1;
  else if(t>=yellow&&t<yellow+pulse)state=3;
  else if(t>=second&&t<second+pulse&&runtime.rx.tone_blocked[i])state=3;
 }
 led_set(state);
}
static bool tx_inhibit(void){
 return gBatteryDisplayLevel==0 || gBatteryDisplayLevel>6 || SerialConfigInProgress();
}
static bool tx_start(void *ctx,unsigned owner,TrPower power){
 const TrState *s=ctx;
 if(owner>=TR_COUNT || tx_on || tx_inhibit())return false;
 const TrSlot *v=&s->slot[owner];
 if(tr_mod(v)==TR_AM)return false;
 const TrProfile *p=&v->profile[v->mode];
 if(!p->tx_allowed || !tr_rx_frequency_valid(p->tx_hz) || TX_freq_check(p->tx_hz/10)!=0)return false;
 if(power>TR_HIGH)return false;
 if(v->mode==TR_RIVER&&power<TR_HIGH)power=(TrPower)(power+1);
 memset(&tx_vfo,0,sizeof tx_vfo);
 tx_vfo.pRX=&tx_vfo.freq_config_RX;tx_vfo.pTX=&tx_vfo.freq_config_TX;
 tx_vfo.pRX->Frequency=p->rx_hz/10;tx_vfo.pTX->Frequency=p->tx_hz/10;
 if(v->mode==TR_MEMORY){
  unsigned type=v->user.tx_type,code=v->user.tx_code;
  if(type>3||(type&&code>=(type==1?50u:104u)))return false;
  tx_vfo.pTX->CodeType=(DCS_CodeType_t)type;
  tx_vfo.pTX->Code=code;
 }
 tx_vfo.Modulation=MODULATION_FM;
 tx_vfo.CHANNEL_BANDWIDTH=tr_mod(v)==TR_FMW?BK4819_FILTER_BW_WIDE:BK4819_FILTER_BW_NARROW;
 tx_vfo.OUTPUT_POWER=power==TR_HIGH?OUTPUT_POWER_HIGH:power==TR_MID?OUTPUT_POWER_MID:OUTPUT_POWER_LOW1;
 RADIO_ConfigureSquelchAndOutputPower(&tx_vfo);
 VFO_Info_t *old_current=gCurrentVfo,*old_rx=gRxVfo;
 gCurrentVfo=&tx_vfo;gRxVfo=&tx_vfo;
 AUDIO_AudioPathOff();rx_config_valid=false;
 BK4819_DisableDTMF();BK4819_DisableScramble();
 BK4819_WriteRegister(BK4819_REG_7D,tr_mic_register(s->mic_level,false));
 led_set(0);
 RADIO_SetTxParameters();
 gCurrentVfo=old_current;gRxVfo=old_rx;
 led_set(2);
 tx_on=true;return true;
}
static bool tx_active(void *ctx){(void)ctx;return tx_on;}
static void tx_tone(void *ctx,unsigned hz){
 (void)ctx;BK4819_EnterTxMute();BK4819_SetAF(BK4819_AF_MUTE);
 BK4819_WriteRegister(BK4819_REG_70,BK4819_REG_70_ENABLE_TONE1|(66u<<BK4819_REG_70_SHIFT_TONE1_TUNING_GAIN));
 BK4819_EnableTXLink();BK4819_SetScrambleFrequencyControlWord(hz);BK4819_ExitTxMute();
}
static void tx_stop(void *ctx){
 (void)ctx;
 /* Always force PA off, even after a partial start or stale software state. */
 AUDIO_AudioPathOff();
 BK4819_EnterTxMute();BK4819_SetupPowerAmplifier(0,0);BK4819_WriteRegister(BK4819_REG_70,0);
 BK4819_ToggleGpioOut(BK4819_GPIO1_PIN29_PA_ENABLE,false);
 led_set(0);
 BK4819_ToggleGpioOut(BK4819_GPIO0_PIN28_RX_ENABLE,true);
 BK4819_RX_TurnOn();rx_config_valid=false;tx_on=false;
}
static TrKey keymap(KEY_Code_t k){if(k<=KEY_9)return (TrKey)k;switch(k){case KEY_MENU:return KM;case KEY_UP:return KUP;case KEY_DOWN:return KDOWN;case KEY_EXIT:return KEXIT;case KEY_STAR:return KSTAR;case KEY_F:return KF;default:return KNONE;}}
_Noreturn void TRIPLE_Run(void){
 TRIPLE_InitOnce();tr_mic_configure(&gTriple,4,4);store_load();cal_load();user_load();tr_runtime_init(&runtime);runtime.tx.tone=tx_tone;tr_probe_hw_init(&hw,&probe);
 mute(0,true);BK4819_SetupPowerAmplifier(0,0);BK4819_ToggleGpioOut(BK4819_GPIO1_PIN29_PA_ENABLE,false);BK4819_ToggleGpioOut(BK4819_GPIO0_PIN28_RX_ENABLE,true);
 tr_splash_split(gStatusLine,gFrameBuffer);ST7565_BlitStatusLine();for(unsigned p=0;p<7;p++)ST7565_BlitLine(p);
 BACKLIGHT_SetBrightness(10);
 uint32_t splash_start=probe.clock_us(probe.ctx);while((uint32_t)(probe.clock_us(probe.ctx)-splash_start)<1500000u){}
 const TrTxIO tx_io={&gTriple,tx_start,tx_active,tx_stop};
 uint32_t battery_ms=0;unsigned battery_index=0;
 const TrRxIO io={mute,tune,sample,0,carrier};uint32_t last=probe.clock_us(probe.ctx),ms=0,rem=0,draw=0,keys=0;uint8_t raw=0;TrKey key=KNONE,candidate=KNONE;uint32_t key_since=0;bool light_manual=false;uint32_t light_since=0,light_manual_since=0;TrLcdDirty lcd={0};static uint8_t old_status[128],old_frame[7][128];uint8_t saved[TR_SETTINGS_SNAPSHOT_SIZE],pending[TR_SETTINGS_SNAPSHOT_SIZE],current[TR_SETTINGS_SNAPSHOT_SIZE];uint32_t dirty_since=0,snapshot_ms=0;tr_settings_snapshot(saved,&gTriple);memcpy(pending,saved,sizeof saved);
 for(;;){uint32_t us=probe.clock_us(probe.ctx);uint32_t delta=us-last;last=us;ms+=delta/1000;rem+=delta%1000;ms+=rem/1000;rem%=1000;
 if(us-keys>=5000u){keys=us;TrKey k=keymap(KEYBOARD_PollTriple(&raw));if(k!=candidate){candidate=k;key_since=ms;}else if(ms-key_since>=20u)key=candidate;}
 uint32_t t=probe.clock_us(probe.ctx);
 if(ms-battery_ms>=125u){battery_ms=ms;BOARD_ADC_GetBatteryInfo(&gBatteryVoltages[battery_index++%4],&gBatteryCurrent);BATTERY_GetReadings(false);}
 bool editing_before=runtime.keys.station_control||runtime.keys.edit;TrKey held_before=runtime.keys.held;bool fired_before=runtime.keys.fired;uint32_t repeat_before=runtime.keys.repeat;
 TrEvent ev=tr_runtime_tick_tx(&runtime,&gTriple,&io,&tx_io,t,ms,key,raw,tx_inhibit());
 if(ev==EV_SAVE){mute(0,true);tx_stop(0);tr_ptt_init(&runtime.ptt);tr_ptt_input_init(&runtime.input);runtime.key_release_required=true;tr_user_sort(&gTriple);tr_sched_init(&runtime.rx);memset(runtime.q,0,sizeof runtime.q);tr_settings_snapshot(current,&gTriple);runtime.notice=(user_save()&&(!memcmp(saved,current,sizeof saved)||store_save()))?1:2;runtime.notice_since=ms;}
 /* Persistent fields change through key actions (including release/repeat),
  * or selected VRS during diagnostic TX. No serialization in idle polling. */
 if(!runtime.keys.station_control&&!runtime.keys.edit&&(ms-snapshot_ms>=100u||editing_before||held_before!=runtime.keys.held||fired_before!=runtime.keys.fired||repeat_before!=runtime.keys.repeat||ev!=EV_NONE||gTriple.selected!=(pending[8]&3u))){
  snapshot_ms=ms;tr_settings_snapshot(current,&gTriple);
  if(memcmp(current,pending,sizeof pending)){memcpy(pending,current,sizeof pending);dirty_since=ms;}
  if(ev==EV_SAVE && runtime.notice==1)memcpy(saved,current,sizeof saved);
 }
 if(!runtime.keys.station_control&&!runtime.keys.edit&&memcmp(saved,pending,sizeof saved)&&ms-dirty_since>=3000u&&raw==0u&&key==KNONE&&!tx_on&&gTriple.tx_owner<0&&runtime.rx.phase==TR_IDLE){
  if(store_save())memcpy(saved,pending,sizeof saved);else dirty_since=ms;
 }
 led_tick(ms);
 /* Independent backlight timers, wrapping monotonic milliseconds. */
 if(key!=KNONE || raw!=0u)light_since=ms;
 if(gTriple.signal_light&&!tx_on)for(unsigned i=0;i<3;i++)if(gTriple.slot[i].rx_enabled&&runtime.q[i].signal&&ms-runtime.q[i].last_signal_ms<1000u)light_since=ms;
 if(ev==EV_LIGHT){light_manual=true;light_manual_since=ms;}
 if(light_manual&&ms-light_manual_since>=120000u)light_manual=false;
 bool active=light_manual||ms-light_since<(uint32_t)gTriple.light_time*1000u;
 uint8_t target=active?8:0;
 gBacklightCountdown_500ms=0;
 if(BACKLIGHT_GetBrightness()!=target)BACKLIGHT_SetBrightness(target);
 if(runtime.rx.phase==TR_IDLE || runtime.rx.phase==TR_ZERO || runtime.rx.phase==TR_MONITOR || (runtime.rx.phase==TR_ACTIVE && (uint32_t)(t-runtime.rx.window.start)<500u) || (runtime.rx.phase==TR_SETTLE && us-runtime.rx.since<2000u)){
 if(!lcd.pending&&(runtime.keys.refresh_requested||ms-draw>=100u)){
  runtime.keys.refresh_requested=false;
 draw=ms;
 TrDisplayView v;tr_runtime_view(&runtime,&gTriple,ms,gBatteryDisplayLevel,&v);
 /* Ignore invisible clocks and diagnostic fields in the ordinary view. */
 if(!v.menu&&!v.channel_open&&!v.channel_list&&!v.station_control)v.ants_phase=0;
 if(v.tx<0&&!v.menu)v.menu_blink=false;
 if(!v.diagnostic){v.diag_age=v.diag_seq=0;v.diag_raw=(TrProbeSample){0};v.diag_count=0;v.diag_valid=false;v.diag_phase=0;}
 bool first=!lcd.valid;
 if(tr_lcd_view_changed(&lcd,&v)){
  if(!first){memcpy(old_status,gStatusLine,128);memcpy(old_frame,gFrameBuffer,896);}
  tr_display_split(gStatusLine,gFrameBuffer,&v);
  lcd.pending=first?255u:tr_lcd_diff(gStatusLine,gFrameBuffer,old_status,old_frame);
 }

}
 if(lcd.pending){unsigned page=tr_lcd_next(lcd.pending);if(page==0)ST7565_BlitStatusLine();else ST7565_BlitLine(page-1);lcd.pending&=(uint8_t)~(1u<<page); }
 }
 }
}
