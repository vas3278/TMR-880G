#ifndef TR_CONTROLS_H
#define TR_CONTROLS_H
#include "triple.h"
typedef enum { K0,K1,K2,K3,K4,K5,K6,K7,K8,K9,KUP,KDOWN,KM,KEXIT,KSTAR,KF,KNONE } TrKey;
typedef enum { EV_NONE,EV_TUNE_UP,EV_TUNE_DOWN,EV_CHANNEL,EV_POWER,EV_MENU,EV_SLOT_MENU,EV_SQL_MENU,EV_MON_ON,EV_MON_OFF,EV_ERROR,EV_SAVE } TrEvent;
typedef struct { TrKey held; uint32_t since,repeat; bool fired,locked,diagnostic; uint8_t norm_item; uint8_t edit,n,menu,submenu; uint32_t digits; } TrControls;
void tr_controls_init(TrControls *c);
/* Call periodically with debounced key or KNONE. Times in milliseconds. */
TrEvent tr_controls_tick(TrControls *c,TrState *s,TrKey key,uint32_t now);
/* Call on PTT press before any hardware TX; -1 means no TX. */
int tr_controls_ptt_down(TrControls *c,TrState *s,unsigned slot);
#endif
