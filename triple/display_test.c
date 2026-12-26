#include "display.h"
#include "lcd_dirty.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned px(uint8_t b[8][128],unsigned x,unsigned y){return (b[y/8][x]>>(y%8))&1;}
int main(void){uint8_t b[8][128],c[8][128];TrDisplayView v={.row={{.mode=TR_MARINE,.channel=72,.sql_level=3,.enabled=true,.age=12,.signal=true,.strength=80},{.mode=TR_RIVER,.channel=5,.sql_level=5,.enabled=true,.age=-1},{.mode=TR_DIRECT,.hz=145512500,.sql_level=2,.enabled=false,.age=47}},.selected=0,.rx=-1,.tx=-1,.battery=4};tr_display(b,&v);uint8_t status[128],frame[7][128];tr_display_split(status,frame,&v);assert(!memcmp(status,b[0],128));assert(!memcmp(frame,b[1],896));for(unsigned x=0;x<128;x++){assert(px(b,x,8));assert(px(b,x,25));}v.rx=0;tr_display(c,&v);for(unsigned x=0;x<128;x++){assert(!px(c,x,8));assert(!px(c,x,25));}for(unsigned y=0;y<64;y++)for(unsigned x=0;x<128;x++)if(y<8||y>=26)assert(px(b,x,y)==px(c,x,y));v.rx=-1;v.syl=true;tr_display(c,&v);assert(memcmp(b,c,128));assert(!memcmp(b[1],c[1],896));v.syl=false;v.menu_blink=false;tr_display(b,&v);v.menu_blink=true;tr_display(c,&v);assert(!memcmp(b,c,sizeof b));
/* Carrier alone must not blink; C remains visible when tone is pending. */
v.row[0].tone_pending=true;tr_display(c,&v);assert(memcmp(b,c,sizeof b));memcpy(b,c,sizeof b);v.menu_blink=false;tr_display(c,&v);assert(!memcmp(b,c,sizeof b));v.row[0].tone_pending=false;
v.rx=1;tr_display(b,&v);FILE *f=fopen("/tmp/triple_display.bin","wb");assert(f);assert(fwrite(b,1,sizeof b,f)==sizeof b);fclose(f);TrState s;TrSquelch q[3]={0};tr_init(&s);q[0].history=true;q[0].last_rx_end_ms=100;tr_display_view(&v,&s,q,60100,-1,-1,4);assert(v.row[0].age==60);
 /* Seconds/minutes boundary, minute quantization and expiry. */
 tr_display_view(&v,&s,q,60099,-1,-1,4);assert(v.row[0].age==59);
 tr_display(b,&v);tr_display_view(&v,&s,q,60100,-1,-1,4);tr_display(c,&v);assert(memcmp(b,c,sizeof b));
 tr_display_view(&v,&s,q,120099,-1,-1,4);assert(v.row[0].age==60);
 tr_display_view(&v,&s,q,120100,-1,-1,4);assert(v.row[0].age==120);
 tr_display_view(&v,&s,q,3600099,-1,-1,4);assert(v.row[0].age==3540);
 tr_display_view(&v,&s,q,3600100,-1,-1,4);assert(v.row[0].age==-1);
 /* Closed SQL history remains visible despite strong RF and RSSI bars. */
 q[0].signal=true;q[0].last_signal_ms=60100;q[0].strength=80;
 tr_display_view(&v,&s,q,60100,-1,-1,4);assert(v.row[0].age==60&&v.row[0].signal);
 tr_display(b,&v);v.row[0].age=-1;tr_display(c,&v);
 unsigned age_pixels=0;for(unsigned y=18;y<24;y++)for(unsigned x=85;x<100;x++)age_pixels+=px(b,x,y)!=px(c,x,y);assert(age_pixels);
 v.row[0].age=60;v.row[0].signal=false;tr_display(c,&v);
 for(unsigned y=18;y<24;y++)for(unsigned x=85;x<100;x++)assert(px(b,x,y)==px(c,x,y));
 tr_sq_leave(&q[1],60200);assert(tr_sq_age(&q[1],60200)==-1);q[1].open=true;tr_sq_leave(&q[1],60200);assert(tr_sq_age(&q[1],60200)==0&&tr_sq_age(&q[0],60200)==60);
 assert(tr_sq_age(&q[1],120200)==60);/* Two-column menu: fixed status, divider, parent and three child rows. */
 v=(TrDisplayView){.menu=4,.engineering=true,.menu_top=0,.rx=-1,.tx=-1,.settle_ms=2,.window_ms=20,.auto_hang_ms=150,.evidence=10};
 tr_display(b,&v);
 for(unsigned y=8;y<64;y++)assert(px(b,46,y));
 v.submenu=1;tr_display(c,&v);
 assert(!memcmp(b[0],c[0],128));
 for(unsigned y=8;y<64;y++)assert(px(c,46,y));
 for(unsigned x=3;x<44;x++)assert(px(c,x,21));
 memcpy(b,c,sizeof b);
 v.submenu=2;tr_display(c,&v);
 for(unsigned y=8;y<22;y++)for(unsigned x=0;x<46;x++)assert(px(b,x,y)==px(c,x,y));
 assert(memcmp(b,c,sizeof b));
 memcpy(b,c,sizeof b);v.menu_edit=true;v.menu_value=25;tr_display(c,&v);
 assert(memcmp(b,c,sizeof b));
 for(unsigned y=24;y<34;y++)for(unsigned x=3;x<43;x++)assert(px(b,x,y)==px(c,x,y));
 for(unsigned y=38;y<48;y++)for(unsigned x=3;x<43;x++)assert(px(b,x,y)==px(c,x,y));
 v.menu_edit=false;v.submenu=5;v.submenu_top=2;tr_display(c,&v);
 for(unsigned y=8;y<22;y++)for(unsigned x=0;x<46;x++)assert(px(b,x,y)==px(c,x,y));
 TrLcdDirty d={0};TrDisplayView w={0};assert(tr_lcd_view_changed(&d,&w));assert(!tr_lcd_view_changed(&d,&w));w.selected=1;assert(tr_lcd_view_changed(&d,&w));
 uint8_t a0[128]={0},a1[7][128]={0},b0[128]={0},b1[7][128]={0};
 assert(!tr_lcd_diff(a0,a1,b0,b1));a0[127]=1;a1[3][64]=128;a1[6][0]=1;
 uint8_t mask=tr_lcd_diff(a0,a1,b0,b1);assert(mask==0x91);assert(tr_lcd_next(mask)==0);mask&=~1u;assert(tr_lcd_next(mask)==4);mask&=~16u;assert(tr_lcd_next(mask)==7);assert(tr_lcd_next(0)==8);
 /* Detailed screen works without legacy telemetry; changing dBm changes only its cell. */
 v=(TrDisplayView){.diagnostic=true,.selected=0,.rx=0,.tx=-1,.battery=4};
 v.row[0]=(TrDisplayRow){.mode=TR_MEMORY,.mod=TR_FMW,.name="REPEATER",.hz=145625000,.tx_hz=145025000,.enabled=true,.sql_level=3,.rx_type=1,.rx_code=49,.tx_type=3,.tx_code=103,.received_type=1,.received_code=15,.dbm_valid=true,.dbm=-108};
 for(unsigned duplex=0;duplex<2;duplex++){
  v.row[0].tx_hz=duplex?145025000:145625000;
  v.row[0].dbm=-108;tr_display(b,&v);v.row[0].dbm=-129;tr_display(c,&v);
  unsigned diff=0;for(unsigned y=0;y<64;y++)for(unsigned x=0;x<128;x++){unsigned dpx=px(b,x,y)!=px(c,x,y);if(x>=94&&x<=123&&y>=10&&y<=19)diff+=dpx;else assert(!dpx);}
  assert(diff);v.row[0].dbm_valid=false;tr_display(c,&v);assert(memcmp(b,c,sizeof b));v.row[0].dbm_valid=true;
 }
 puts("PASS display");}
