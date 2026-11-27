#ifndef TRIPLE_H
#define TRIPLE_H
#include <stdbool.h>
#include <stdint.h>
#define TR_COUNT 3
#define TR_PLAN_MAX 128
typedef struct { uint16_t number; uint32_t rx_hz, tx_hz; } TrChannel;
typedef struct { const TrChannel *entries; uint16_t count; } TrPlan;
typedef enum { TR_MARINE, TR_RIVER, TR_AVIA, TR_DIRECT } TrMode;
static inline bool tr_voice_tx_allowed(unsigned mode,uint32_t hz){
 return (mode==TR_MARINE||mode==TR_RIVER)&&hz!=0;

}
typedef enum { TR_FMN, TR_FMW, TR_AM } TrMod;
typedef struct { uint32_t rx_hz, tx_hz; bool tx_allowed; } TrProfile;
typedef struct { TrMode mode, last_ship; TrProfile profile[4]; TrMod direct_mod; bool rx_enabled; uint8_t sql; uint16_t channel[3]; uint32_t step_hz; } TrSlot;
typedef enum { TR_LOW, TR_MID, TR_HIGH } TrPower;
typedef struct { TrSlot slot[TR_COUNT]; uint16_t norm_gain[4]; int16_t norm_offset[4]; uint8_t selected, cursor; bool syl; int8_t tx_owner; TrPlan plans[3]; uint8_t sql_level; TrPower power, default_power; uint16_t settle_ms, window_ms, syl_settle_ms, syl_window_ms, auto_hang_ms, syl_hang_ms, tot_s, auto_zero_s, syl_zero_s; } TrState;
TrMod tr_mod(const TrSlot *v);
bool tr_cycle_mod(TrState *s);
bool tr_set_plan(TrState *s, TrMode mode, const TrChannel *entries, unsigned count);
bool tr_channel_select(TrState *s, unsigned number);
bool tr_tune(TrState *s, int direction);
bool tr_set_step(TrState *s, uint32_t hz);
void tr_init(TrState *s);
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
