#ifndef TR_DISPLAY_H
#define TR_DISPLAY_H
#include <stdint.h>
#include <stdbool.h>
#include "triple.h"
#include "channel_editor.h"
#include "squelch.h"
#include "probe.h"
typedef struct { TrMode mode; TrMod mod; char name[9]; uint8_t rx_type,tx_type,roger,rx_code,tx_code; bool tone_pending; uint8_t received_type,received_code; uint16_t channel; uint32_t hz, tx_hz; uint8_t sql_level; bool enabled; int16_t age; bool signal; uint8_t strength; int16_t dbm; uint16_t rssi_raw; bool dbm_valid,rssi_valid; } TrDisplayRow;
typedef struct {
#ifdef RT_AIS_UNIFIED
 TrAirSettings air; bool ais_log;
 uint16_t air_sent,air_capacity,air_error;uint8_t air_status;
#endif
 TrChannelEditor channel_editor; bool channel_open,channel_list,channel_delete; uint8_t channel_cursor,user_count; char list_name[9],list_names[3][9]; uint32_t list_hz[3]; uint8_t list_top,list_count; TrDisplayRow row[3]; bool diagnostic,diag_valid,station_control; TrProbeSample diag_raw; int32_t diag_cum[4]; uint8_t diag_count; uint32_t diag_age,diag_seq; TrAisSettings ais; TrSqlCal sql_cal; TrRssiCal rssi_cal[3]; uint8_t norm_item,diag_phase; uint8_t selected,sql_default,rx_dac_gain; int8_t rx, tx; uint8_t battery; bool syl; TrPower power,default_power; uint8_t edit,n,menu,submenu,menu_top,submenu_top; uint32_t step_hz; uint16_t evidence,syl_evidence,settle_ms,window_ms,syl_settle_ms,syl_window_ms,auto_hang_ms,syl_hang_ms,tot_s,auto_zero_s,syl_zero_s; uint8_t diag_mode,mic_level,language; bool signal_light; uint8_t baud_index,led_mode,led_pulse,led_cycle; uint16_t light_time; bool menu_edit,menu_blink,engineering_warning; uint8_t engineering; uint8_t ants_phase; int32_t menu_value; uint32_t digits; bool locked; uint8_t notice; } TrDisplayView;
/* Page-major, bit 0 at top; page zero is status line. */
void tr_display(uint8_t out[8][128], const TrDisplayView *v);
void tr_splash_split(uint8_t status[128],uint8_t frame[7][128]);
void tr_display_split(uint8_t status[128],uint8_t frame[7][128],const TrDisplayView *v);
void tr_display_view(TrDisplayView *v, const TrState *s, const TrSquelch q[3], uint32_t now, int rx, int tx, unsigned battery);
#endif
