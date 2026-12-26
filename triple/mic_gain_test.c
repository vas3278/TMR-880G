#include "controls.h"
#include "rx_store.h"
#include "plans.h"
#include "display.h"
#include <assert.h>
static unsigned t;
static void tap(TrControls*c,TrState*s,TrKey k){tr_controls_tick(c,s,k,t);tr_controls_tick(c,s,KNONE,t+50);t+=100;}
int main(void){
 TrState s,b;TrControls c;TrDisplayView v;TrSquelch q[3]={0};uint8_t data[64],a[8][128],z[8][128];
 const uint8_t native1[]={3,8,16,24,31},native3[]={3,8,16,24,32,40,48,56,63};
 for(unsigned i=0;i<5;i++)assert(tr_mic_register(i,false)==(0xE940u|native1[i]));
 for(unsigned i=0;i<9;i++)assert(tr_mic_register(i,true)==(0xE940u|native3[i]));
 for(unsigned max=4;max<=8;max+=4){
  tr_init(&s);tr_init(&b);tr_mic_configure(&s,max,4);tr_mic_configure(&b,max,4);
  assert(tr_install_builtin_plans(&s));assert(tr_install_builtin_plans(&b));tr_controls_init(&c);
  c.menu=1;tap(&c,&s,KDOWN);assert(c.menu==12&&c.menu_top==0);
  tap(&c,&s,KM);assert(c.menu_edit&&c.menu_value==4);
  for(unsigned i=0;i<12;i++)tap(&c,&s,KUP);
  assert(c.menu_value==(int)max&&s.mic_level==4);
  tap(&c,&s,KEXIT);assert(!c.menu_edit&&s.mic_level==4);
  tap(&c,&s,KM);for(unsigned i=0;i<12;i++)tap(&c,&s,KDOWN);
  tap(&c,&s,KM);assert(s.mic_level==0&&!c.menu_edit);
  for(unsigned i=0;i<=max;i++){s.mic_level=i;tr_store_encode(data,&s,1);assert(tr_store_decode(data,&b)&&b.mic_level==i);}
  data[50]&=15u;tr_store_put(data+60,4,tr_store_crc(data));assert(tr_store_decode(data,&b)&&b.mic_level==4);
  tr_display_view(&v,&s,q,0,-1,-1,4);v.menu=12;v.menu_top=8;tr_display(a,&v);v.mic_level=0;tr_display(z,&v);assert(memcmp(a,z,sizeof a));
  tap(&c,&s,KDOWN);assert(c.menu==13);tap(&c,&s,KDOWN);assert(c.menu==11);tap(&c,&s,KDOWN);assert(c.menu==14);tap(&c,&s,KDOWN);assert(c.menu==10);tap(&c,&s,KDOWN);assert(c.menu==9);
 }
 return 0;
}
