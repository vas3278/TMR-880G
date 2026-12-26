#ifndef TR_CONTROLS_H
#define TR_CONTROLS_H
#include "triple.h"
#include "channel_editor.h"
typedef enum { K0,K1,K2,K3,K4,K5,K6,K7,K8,K9,KUP,KDOWN,KM,KEXIT,KSTAR,KF,KNONE } TrKey;
typedef enum { EV_NONE,EV_TUNE_UP,EV_TUNE_DOWN,EV_CHANNEL,EV_POWER,EV_MENU,EV_SLOT_MENU,EV_SQL_MENU,EV_MON_ON,EV_MON_OFF,EV_ERROR,EV_SAVE,EV_LIGHT,EV_AIS_VIEW,EV_AIS_PAGE,EV_AIS_UP,EV_AIS_DOWN,EV_AIS_INFO,EV_AIS_BACK,EV_AIS_STATS,EV_AIR_START,EV_AIS_MOB,EV_AIS_MOB_CLEAR,EV_SURVIVAL,EV_AIS_ZOOM_IN,EV_AIS_ZOOM_OUT,EV_AIS_ORIENTATION } TrEvent;
typedef struct { TrChannelEditor channel_editor; bool channel_open,channel_list,channel_delete; uint8_t channel_cursor; TrKey held; uint32_t since,repeat; bool fired,locked,diagnostic,station_control; uint32_t station_since; uint8_t norm_item; uint8_t edit,n,menu,submenu,menu_top,submenu_top; uint32_t digits; bool f_pending,ais_view,ais_only; uint8_t rx_mode; uint32_t f_time; bool menu_edit,engineering_warning; uint8_t engineering; int32_t menu_value; TrSlot original_slot; uint8_t original_index; bool original_valid, refresh_requested; } TrControls;
void tr_controls_init(TrControls *c);
void tr_controls_rx_mode(TrControls *c,unsigned mode);
void tr_controls_cancel(TrControls *c,TrState *s);
/* Call periodically with debounced key or KNONE. Times in milliseconds. */
TrEvent tr_controls_tick(TrControls *c,TrState *s,TrKey key,uint32_t now);
/* Call on PTT press before any hardware TX; -1 means no TX. */
int tr_controls_ptt_down(TrControls *c,TrState *s,unsigned slot);
#endif
