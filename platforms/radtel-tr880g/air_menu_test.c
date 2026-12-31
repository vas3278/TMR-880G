#include "../../triple/controls.h"
#include "../../triple/menu.h"
#include <assert.h>
#include <stdio.h>
static uint32_t now=0;
static TrEvent press(TrControls*c,TrState*s,TrKey k){
 (void)tr_controls_tick(c,s,k,now+=100);
 return tr_controls_tick(c,s,KNONE,now+=100);
}
int main(void){
 TrState s;TrControls c;tr_init(&s);tr_controls_init(&c);
 assert(tr_air_valid(&s.air)&&tr_air_get(&s.air,TR_AIR_GAIN)==18&&s.air.rate==4);
 for(TrKey k=K0;k<=K9;k++)assert(press(&c,&s,k)!=EV_AIR_START);
 tr_controls_init(&c);
 (void)tr_controls_tick(&c,&s,KM,now+=100);
 assert(tr_controls_tick(&c,&s,KM,now+=1000)==EV_MENU);
 (void)tr_controls_tick(&c,&s,KNONE,now+=100);
 assert(c.menu==TR_MENU_CHANNELS);
 press(&c,&s,KUP);assert(c.menu==TR_MENU_EXPERIMENTAL);press(&c,&s,KUP);assert(c.menu==TR_MENU_STATUS);press(&c,&s,KUP);assert(c.menu==TR_MENU_ENGINEERING);
 press(&c,&s,KM);assert(c.engineering&&c.menu==TR_MENU_AUTO);
 press(&c,&s,KUP);assert(c.menu==TR_MENU_AIR);
 press(&c,&s,KM);assert(c.submenu==TR_AIR_START);
 assert(s.air.hz==161975000&&tr_air_get(&s.air,TR_AIR_GAIN)==18&&s.air.rate==4);
 assert(press(&c,&s,KM)==EV_AIR_START);
 press(&c,&s,KDOWN);assert(c.submenu==TR_AIR_FREQ);
 press(&c,&s,KM);assert(c.menu_edit);
 TrKey digits[]={K4,K3,K3,K5,K0,K0};
 for(unsigned i=0;i<sizeof digits/sizeof digits[0];i++)press(&c,&s,digits[i]);
 press(&c,&s,KM);assert(!c.menu_edit&&s.air.hz==433500000u);
 press(&c,&s,KM);press(&c,&s,K1);press(&c,&s,K0);press(&c,&s,K0);
 assert(press(&c,&s,KM)==EV_NONE&&s.air.hz==100000000u);
 press(&c,&s,KM);press(&c,&s,K1);press(&c,&s,K0);press(&c,&s,K0);press(&c,&s,KEXIT);
 assert(!c.menu_edit&&s.air.hz==100000000u);
 press(&c,&s,KDOWN);assert(c.submenu==TR_AIR_COUNT);
 press(&c,&s,KM);press(&c,&s,K5);press(&c,&s,K0);press(&c,&s,KM);assert(s.air.count==50);
 press(&c,&s,KDOWN);press(&c,&s,KM);press(&c,&s,KUP);press(&c,&s,KM);assert(s.air.rate==5);
 press(&c,&s,KEXIT);assert(c.menu==TR_MENU_AIR&&!c.submenu);
 press(&c,&s,KM);assert(s.air.hz==100000000u&&s.air.rate==5&&s.air.count==50);
 press(&c,&s,KEXIT);press(&c,&s,KEXIT);assert(c.menu==TR_MENU_ENGINEERING&&!c.engineering);
 press(&c,&s,KDOWN);assert(c.menu==TR_MENU_STATUS);
 press(&c,&s,KM);assert(c.submenu==1&&!c.menu_edit);press(&c,&s,KM);assert(c.menu_value==1&&!c.menu_edit);press(&c,&s,KDOWN);assert(c.submenu==2);press(&c,&s,KUP);assert(c.submenu==1);press(&c,&s,KUP);assert(c.submenu==TR_STATUS_PAGES);press(&c,&s,KM);assert(c.submenu==TR_STATUS_PAGES&&!c.menu_edit);press(&c,&s,KDOWN);assert(c.submenu==1);press(&c,&s,KUP);assert(c.submenu==TR_STATUS_PAGES);press(&c,&s,KUP);assert(c.submenu==TR_STATUS_PAGES-1u);press(&c,&s,KUP);assert(c.submenu==TR_STATUS_PAGES-2u);press(&c,&s,KUP);assert(c.submenu==TR_STATUS_PAGES-3u);press(&c,&s,KEXIT);assert(!c.menu);
 c.menu=TR_MENU_STATUS;press(&c,&s,KDOWN);assert(c.menu==TR_MENU_EXPERIMENTAL);
 press(&c,&s,KM);assert(c.engineering==2&&c.menu==TR_MENU_CAL);
 press(&c,&s,KM);assert(c.submenu==1);press(&c,&s,KEXIT);
#if TR_FEATURE_TELEMETRY
 press(&c,&s,KDOWN);assert(c.menu==TR_MENU_UART);
 press(&c,&s,KM);press(&c,&s,KDOWN);
 for(unsigned i=2;i<=3;i++){
  assert(c.submenu==i);press(&c,&s,KM);press(&c,&s,KUP);press(&c,&s,KM);if(i==2)press(&c,&s,KDOWN);
 }
 assert(s.ais_log&&s.diag_mode==TR_DIAG_WINDOWS);
 press(&c,&s,KEXIT);
#endif
 press(&c,&s,KEXIT);assert(!c.engineering&&c.menu==TR_MENU_EXPERIMENTAL);
 press(&c,&s,KEXIT);assert(!c.menu);
 tr_controls_rx_mode(&c,1);assert(press(&c,&s,K0)==EV_AIS_VIEW&&c.ais_view);
 tr_controls_rx_mode(&c,3);assert(!c.ais_view&&press(&c,&s,K0)==EV_NONE&&!c.ais_view);
 bool syl=s.syl;press(&c,&s,K8);assert(s.syl!=syl);
 tr_controls_rx_mode(&c,1);syl=s.syl;press(&c,&s,K8);assert(s.syl==syl);
 tr_controls_rx_mode(&c,2);assert(c.ais_only&&c.ais_view&&press(&c,&s,K0)==EV_NONE&&tr_controls_ptt_down(&c,&s,0)==-1);
 tr_controls_rx_mode(&c,3);assert(!c.ais_view&&!c.ais_only);
 puts("PASS: service recorder, session settings, experimental menu and mode isolation");
}
