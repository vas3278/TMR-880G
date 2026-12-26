#include "../../triple/controls.h"
#include "../../triple/menu.h"
#include <assert.h>
#include <stdio.h>
static uint32_t now;
static TrEvent click(TrControls*c,TrState*s,TrKey k){
 tr_controls_tick(c,s,k,++now);return tr_controls_tick(c,s,KNONE,now+=30);
}
int main(void){
 TrState s;TrControls c;tr_init(&s);tr_controls_init(&c);
 assert(s.ais.rx_mode==TR_AIS_RX_SMART&&s.ais.range==TR_AIS_RANGE_AUTO&&s.ais.sql==3);
 assert(tr_menu_root[tr_menu_index(TR_MENU_AIS,tr_menu_root,TR_MENU_ROOT_COUNT)]==TR_MENU_AIS);
 c.menu=TR_MENU_AIS;click(&c,&s,KM);click(&c,&s,KM);
 assert(c.submenu==1&&c.menu_edit&&c.menu_value==TR_AIS_RX_SMART);
 click(&c,&s,KUP);assert(c.menu_value==TR_AIS_RX_A);click(&c,&s,KEXIT);assert(s.ais.rx_mode==TR_AIS_RX_SMART);
 click(&c,&s,KM);click(&c,&s,KDOWN);assert(click(&c,&s,KM)==EV_SAVE&&s.ais.rx_mode==TR_AIS_RX_B);
#ifndef RT_AIS_UNIFIED
 click(&c,&s,KDOWN);click(&c,&s,KM);click(&c,&s,KUP);assert(click(&c,&s,KM)==EV_SAVE&&s.ais.sql==4);
#endif
 click(&c,&s,KDOWN);click(&c,&s,KM);click(&c,&s,KUP);assert(click(&c,&s,KM)==EV_SAVE&&s.ais.range==0);
 click(&c,&s,KEXIT);assert(c.menu==TR_MENU_AIS&&!c.submenu);click(&c,&s,KEXIT);assert(!c.menu);
#ifdef RT_AIS_UNIFIED
 c.engineering=1;c.menu=TR_MENU_AIS;click(&c,&s,KM);click(&c,&s,KM);
 click(&c,&s,KUP);assert(click(&c,&s,KM)==EV_SAVE&&s.ais.sql==4);
 click(&c,&s,KDOWN);click(&c,&s,KM);assert(c.menu_value==TR_AIS_GAIN_18);
 click(&c,&s,KUP);assert(click(&c,&s,KM)==EV_SAVE&&s.ais.gain==TR_AIS_GAIN_24);
#endif
 puts("PASS: common AIS menu RX/SQL/RANGE, edit cancel, explicit save and root navigation");
}
