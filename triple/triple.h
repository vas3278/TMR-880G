#ifndef TRIPLE_H
#define TRIPLE_H
#include <stdbool.h>
#include <stdint.h>
#include "channel_editor.h"
#include "feature.h"
#include "sql_cal.h"
#include "rssi_cal.h"
#include "ais_settings.h"
#ifdef RT_AIS_UNIFIED
#include "air_settings.h"
#endif
#define TR_USER_MAX 64
#define TR_COUNT 3
#define TR_PLAN_MAX 128
#define TR_LIGHT_MIN_S 5u
#define TR_LIGHT_MAX_S 300u
#define TR_LIGHT_STEP_S 5u
#define TR_LIGHT_DEFAULT_S 120u
/* Common factory receiver timing (AUTO and SYL). */
#define TR_RX_DEFAULT_SETTLE_MS 10u
#define TR_RX_DEFAULT_WINDOW_MS 10u
typedef struct { uint16_t number; uint32_t rx_hz, tx_hz; } TrChannel;
typedef struct { const TrChannel *entries; uint16_t count; } TrPlan;
typedef enum { TR_MARINE, TR_RIVER, TR_AVIA, TR_DIRECT, TR_MEMORY } TrMode;
static inline bool tr_voice_tx_allowed(unsigned mode,uint32_t hz){
 return (mode==TR_MARINE||mode==TR_RIVER)&&hz!=0;

}
typedef enum { TR_FMN, TR_FMW, TR_AM } TrMod;
typedef struct { uint32_t rx_hz, tx_hz; bool tx_allowed; } TrProfile;
typedef struct { TrMode mode, last_ship; TrProfile profile[5]; TrUserChannel user; uint8_t user_index; TrMod direct_mod; bool rx_enabled; uint8_t sql; uint16_t channel[3]; uint32_t step_hz; } TrSlot;
typedef enum { TR_LOW, TR_MID, TR_HIGH } TrPower;
static inline uint32_t tr_uart_baud(unsigned i){static const uint32_t rates[]={9600,19200,38400,57600,115200,230400,460800};return rates[i<7?i:4];}
typedef enum { TR_DIAG_OFF, TR_DIAG_LEGACY, TR_DIAG_WINDOWS, TR_DIAG_TIMING } TrDiagMode;
typedef struct {
#ifdef RT_AIS_UNIFIED
 TrAirSettings air; bool ais_log,ais_last_b;
#endif
 TrAisSettings ais; TrSqlCal sql_cal; TrRssiCal rssi_cal[3]; uint8_t diag_mode,mic_level,mic_max,language; bool signal_light; uint8_t baud_index,led_mode,led_pulse,led_cycle; uint16_t light_time; TrUserChannel users[TR_USER_MAX]; uint8_t user_count; TrSlot slot[TR_COUNT];
#if TR_FEATURE_LEGACY
 uint16_t norm_gain[4]; int16_t norm_offset[4];
#endif
 uint8_t selected, cursor; bool syl; int8_t tx_owner; TrPlan plans[3]; uint8_t sql_level,rx_dac_gain; TrPower power, default_power; uint16_t evidence,syl_evidence,settle_ms, window_ms, syl_settle_ms, syl_window_ms, auto_hang_ms, syl_hang_ms, tot_s, auto_zero_s, syl_zero_s; } TrState;
void tr_user_sort(TrState *s);
bool tr_user_delete(TrState *s,unsigned index);
bool tr_user_select(TrState *s,unsigned slot,unsigned index);
bool tr_user_save(TrState *s,unsigned index,const TrUserChannel *ch);
TrMod tr_mod(const TrSlot *v);
bool tr_cycle_mod(TrState *s);
bool tr_set_plan(TrState *s, TrMode mode, const TrChannel *entries, unsigned count);
bool tr_channel_select(TrState *s, unsigned number);
bool tr_tune(TrState *s, int direction);
bool tr_set_step(TrState *s, uint32_t hz);
#define TR_RX_DAC_DEFAULT 8u
#define TR_RX_DAC_MAX 15u
void tr_init(TrState *s);
/* Hardware adapters set native range before loading persistent settings. */
void tr_mic_configure(TrState *s,uint8_t max,uint8_t initial);
uint16_t tr_mic_register(uint8_t level,bool v3);
bool tr_select(TrState *s, unsigned i);
bool tr_mode_short(TrState *s);
bool tr_rx_frequency_valid(uint32_t hz);
bool tr_direct_commit(TrState *s, uint32_t hz);
bool tr_toggle_rx(TrState *s);
int tr_next_rx(TrState *s);
/* Returns requested slot, not permission to key hardware. */
int tr_ptt_down(TrState *s, unsigned i);
void tr_ptt_up(TrState *s, unsigned i);
#endif
