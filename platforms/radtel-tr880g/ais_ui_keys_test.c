#include "../../triple/controls.h"
#include "../../triple/plans.h"
#include "../../triple/menu.h"
#include <assert.h>
#include <stdio.h>
static TrEvent click(TrControls*c,TrState*s,TrKey k,uint32_t*t){
 tr_controls_tick(c,s,k,*t+=100);
 return tr_controls_tick(c,s,KNONE,*t+=60);
}
int main(void){
 TrState s;tr_init(&s);assert(tr_install_builtin_plans(&s));
 TrControls c;tr_controls_init(&c);uint32_t t=0;
 assert(TR_MENU_ROOT_COUNT==7);
 for(unsigned i=0;i<TR_MENU_ROOT_COUNT;i++)assert(tr_menu_root[i]!=TR_MENU_EXPERIMENTAL);
 for(unsigned mode=1;mode<=2;mode++){
  tr_controls_rx_mode(&c,mode);c.ais_view=true;
  assert(click(&c,&s,KUP,&t)==EV_AIS_UP);
  assert(click(&c,&s,KDOWN,&t)==EV_AIS_DOWN);
  assert(click(&c,&s,K7,&t)==EV_AIS_ZOOM_IN);
  assert(click(&c,&s,K9,&t)==EV_AIS_ZOOM_OUT);
  assert(click(&c,&s,K8,&t)==EV_AIS_ORIENTATION);
  tr_controls_tick(&c,&s,K8,t+=100);
  assert(tr_controls_tick(&c,&s,K8,t+=601)==EV_NONE);
  assert(tr_controls_tick(&c,&s,KNONE,t+=10)==EV_NONE);
  c.locked=true;assert(click(&c,&s,K8,&t)==EV_NONE);c.locked=false;
 }
 tr_controls_rx_mode(&c,3);unsigned old=s.slot[s.selected].sql;
 s.slot[s.selected].sql=5;assert(click(&c,&s,K7,&t)==EV_NONE&&s.slot[s.selected].sql==4);
 assert(click(&c,&s,K9,&t)==EV_NONE&&s.slot[s.selected].sql==5);s.slot[s.selected].sql=old;
 c.menu=TR_MENU_ENGINEERING;click(&c,&s,KM,&t);
 for(unsigned i=0;i<TR_MENU_ENGINEERING_COUNT;i++)if(c.menu!=TR_MENU_AIR)click(&c,&s,KDOWN,&t);
 assert(c.menu==TR_MENU_AIR);
#ifdef RT_AIS_MONO
 assert(s.ais.rx_mode==TR_AIS_RX_A&&!tr_ais_live_set(&s.ais,TR_AIS_LIVE_MENU_RX,TR_AIS_RX_SMART));
 c.menu=TR_MENU_AIS;c.submenu=1;c.engineering=0;c.menu_edit=false;
 click(&c,&s,KM,&t);assert(c.menu_edit&&c.menu_value==TR_AIS_RX_A);
 click(&c,&s,KUP,&t);assert(c.menu_value==TR_AIS_RX_B);
 click(&c,&s,KUP,&t);assert(c.menu_value==TR_AIS_RX_A);
 click(&c,&s,KDOWN,&t);assert(c.menu_value==TR_AIS_RX_B);
 assert(click(&c,&s,KM,&t)==EV_SAVE&&s.ais.rx_mode==TR_AIS_RX_B);
#endif
 puts("PASS: production AIS navigation keys, orientation, lock, TMR SQL, AIR REC and no W83 menu");
}

