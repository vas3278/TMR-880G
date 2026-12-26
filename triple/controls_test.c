#include "feature.h"
#include "controls.h"
#include "menu.h"
#include <assert.h>
static uint32_t t;
static TrEvent press(TrControls*c,TrState*s,TrKey k,unsigned ms){TrEvent first=tr_controls_tick(c,s,k,t);TrEvent e=tr_controls_tick(c,s,k,t+ms);TrEvent r=tr_controls_tick(c,s,KNONE,t+ms+1);t+=ms+10;return r?r:e?e:first;}
int main(void){TrState s;TrControls c;tr_init(&s);tr_controls_init(&c);press(&c,&s,K2,50);assert(s.selected==0);press(&c,&s,KDOWN,50);assert(s.selected==1);press(&c,&s,K5,50);assert(s.slot[1].mode==TR_RIVER);press(&c,&s,K5,700);assert(c.edit==2&&s.slot[1].mode==TR_RIVER);TrKey digits[]={K1,K4,K5,K5,K0,K0};for(unsigned i=0;i<6;i++)press(&c,&s,digits[i],50);press(&c,&s,KM,50);assert(s.slot[1].mode==TR_DIRECT&&s.slot[1].profile[TR_DIRECT].rx_hz==145500000);press(&c,&s,K5,50);assert(s.slot[1].mode==TR_RIVER);press(&c,&s,KSTAR,50);assert(!s.slot[1].rx_enabled);press(&c,&s,KSTAR,700);assert(s.slot[1].rx_enabled);press(&c,&s,KUP,50);assert(s.selected==0);press(&c,&s,KDOWN,50);assert(s.selected==1);press(&c,&s,K9,50);assert(s.sql_level==3&&s.slot[1].sql==4&&s.slot[0].sql==3&&s.slot[2].sql==3);press(&c,&s,KF,700);press(&c,&s,K1,50);assert(s.selected==1);press(&c,&s,KF,700);assert(!c.locked);press(&c,&s,K5,700);press(&c,&s,KEXIT,50);assert(!c.edit&&s.slot[1].mode==TR_RIVER);press(&c,&s,KM,50);assert(c.station_control);press(&c,&s,K1,50);assert(c.edit==1&&c.digits==1&&s.selected==1);press(&c,&s,KEXIT,50);assert(!c.edit&&!c.station_control);press(&c,&s,KM,50);t+=10001;tr_controls_tick(&c,&s,KNONE,t);assert(!c.station_control);assert(press(&c,&s,KM,700)==EV_MENU);assert(c.menu==9);press(&c,&s,KDOWN,50);press(&c,&s,KDOWN,50);assert(c.menu==1);
press(&c,&s,KM,50);assert(c.submenu==TR_SQL_MENU_LEVEL&&!c.menu_edit);
press(&c,&s,KM,50);assert(c.menu_edit);press(&c,&s,KUP,50);assert(s.sql_level==3&&c.menu_value==4);press(&c,&s,KEXIT,50);assert(!c.menu_edit&&s.sql_level==3);
press(&c,&s,KM,50);press(&c,&s,KUP,50);press(&c,&s,KM,50);assert(s.sql_level==4&&!c.menu_edit);
assert(s.slot[0].sql==3&&s.slot[1].sql==4&&s.slot[2].sql==3);
press(&c,&s,KDOWN,50);assert(c.submenu==TR_SQL_MENU_MODE);press(&c,&s,KM,50);press(&c,&s,KUP,50);assert(c.menu_value==1&&!s.syl);
press(&c,&s,KEXIT,50);assert(!s.syl&&!c.menu_edit);press(&c,&s,KM,50);press(&c,&s,KUP,50);press(&c,&s,KM,50);assert(s.syl&&!c.menu_edit);
press(&c,&s,KDOWN,50);assert(c.submenu==TR_SQL_MENU_LEVEL);press(&c,&s,KUP,50);assert(c.submenu==TR_SQL_MENU_MODE);
press(&c,&s,KEXIT,50);assert(c.menu==TR_MENU_SQL&&!c.submenu);
for(unsigned i=0;i<4;i++){press(&c,&s,KDOWN,50);}
assert(c.menu==TR_MENU_ENGINEERING);press(&c,&s,KM,50);assert(c.menu==TR_MENU_STEP&&c.engineering&&!c.engineering_warning);
press(&c,&s,KDOWN,50);assert(c.menu==TR_MENU_AUTO);press(&c,&s,KM,50);assert(c.submenu==1);
press(&c,&s,KDOWN,50);assert(c.submenu==2);press(&c,&s,KM,50);for(unsigned i=0;i<30;i++)press(&c,&s,KDOWN,50);assert(c.menu_value==5&&s.window_ms==10);press(&c,&s,KM,50);assert(s.window_ms==5);
press(&c,&s,KM,50);for(unsigned i=0;i<40;i++)press(&c,&s,KUP,50);press(&c,&s,KM,50);assert(s.window_ms==40&&s.syl_window_ms==10);
press(&c,&s,KDOWN,50);press(&c,&s,KDOWN,50);press(&c,&s,KDOWN,50);assert(c.submenu==5&&c.submenu_top==2);
press(&c,&s,KM,50);for(unsigned i=0;i<20;i++)press(&c,&s,KDOWN,50);assert(c.menu_value==4);press(&c,&s,KM,50);assert(s.evidence==4&&s.syl_evidence==10);
press(&c,&s,KM,50);for(unsigned i=0;i<20;i++)press(&c,&s,KUP,50);assert(c.menu_value==16);press(&c,&s,KM,50);assert(s.evidence==16);
press(&c,&s,KEXIT,50);assert(c.menu==4&&!c.submenu&&!c.submenu_top);press(&c,&s,KEXIT,50);assert(c.menu==14&&!c.engineering);press(&c,&s,KEXIT,50);assert(!c.menu);
c.menu=8;c.engineering=true;c.submenu=1;press(&c,&s,KM,50);press(&c,&s,KUP,50);press(&c,&s,KM,50);assert(s.sql_cal.base==37);
c.submenu=13;press(&c,&s,KM,50);press(&c,&s,KUP,50);press(&c,&s,KM,50);assert(s.sql_cal.base==36);c.menu=c.submenu=0;c.engineering=false;
assert(press(&c,&s,KF,50)==EV_NONE);assert(press(&c,&s,KF,50)==EV_LIGHT);assert(!c.diagnostic);
s.diag_mode=TR_DIAG_OFF;press(&c,&s,KF,50);t+=400;tr_controls_tick(&c,&s,KNONE,t);assert(c.diagnostic);press(&c,&s,KF,50);t+=400;tr_controls_tick(&c,&s,KNONE,t);assert(!c.diagnostic);
press(&c,&s,KF,700);assert(c.locked);press(&c,&s,KF,700);assert(!c.locked);
tr_init(&s);tr_controls_init(&c);assert(s.diag_mode==TR_DIAG_OFF);c.menu=10;c.submenu=1;for(unsigned i=1;i<=(TR_FEATURE_LEGACY?4u:2u);i++){press(&c,&s,KM,50);press(&c,&s,KUP,50);assert(press(&c,&s,KM,50)==EV_NONE);assert(s.diag_mode==(TR_FEATURE_LEGACY?i%4:(i%2?TR_DIAG_WINDOWS:TR_DIAG_OFF)));assert(!c.diagnostic);}return 0;}

