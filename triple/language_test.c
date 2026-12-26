#include "controls.h"
#include "menu.h"
#include "plans.h"
#include "rx_store.h"
#include "display.h"
#include <assert.h>
#include <string.h>
static unsigned t;
static void tap(TrControls*c,TrState*s,TrKey k){tr_controls_tick(c,s,k,t);tr_controls_tick(c,s,KNONE,t+50);t+=100;}
int main(void){
 TrState s,r;TrControls c;TrDisplayView v;TrSquelch q[3]={0};uint8_t data[64],a[8][128],b[8][128];
 tr_init(&s);tr_init(&r);assert(tr_install_builtin_plans(&s));assert(tr_install_builtin_plans(&r));assert(s.language==0);
 tr_controls_init(&c);c.menu=TR_MENU_DISPLAY;tap(&c,&s,KM);tap(&c,&s,KDOWN);tap(&c,&s,KDOWN);assert(c.submenu==3);
 tap(&c,&s,KM);tap(&c,&s,KUP);assert(c.menu_value==1&&s.language==0);tap(&c,&s,KM);assert(s.language==1);
 tr_store_encode(data,&s,1);assert(tr_store_decode(data,&r)&&r.language==1);
 data[25]&=127;tr_store_put(data+60,4,tr_store_crc(data));assert(tr_store_decode(data,&r)&&r.language==0);
 tr_display_view(&v,&s,q,0,-1,-1,4);v.menu=TR_MENU_DISPLAY;v.submenu=3;tr_display(a,&v);v.language=0;tr_display(b,&v);assert(memcmp(a,b,sizeof a));
 return 0;
}
