#include "display.h"
#include <string.h>
/* 3x5 glyphs, rows encoded MSB-left. Lowercase m and Cyrillic glyphs use internal tokens. */
static const struct {char c; uint8_t r[5];} glyphs[]={
{'0',{7,5,5,5,7}},{'1',{2,6,2,2,7}},{'2',{7,1,7,4,7}},{'3',{7,1,7,1,7}},{'4',{5,5,7,1,1}},{'5',{7,4,7,1,7}},{'6',{7,4,7,5,7}},{'7',{7,1,2,2,2}},{'8',{7,5,7,5,7}},{'9',{7,5,7,1,7}},
{'A',{2,5,7,5,5}},{'B',{6,5,6,5,6}},{'C',{7,4,4,4,7}},{'M',{5,7,7,5,5}},{'O',{7,5,5,5,7}},{'P',{6,5,6,4,4}},{'E',{7,4,6,4,7}},{'h',{5,5,7,1,1}},{'p',{7,5,5,5,5}},{'v',{6,5,6,5,6}},
{'H',{5,5,7,5,5}},{'D',{6,5,5,5,6}},{'N',{5,7,7,7,5}},{'W',{5,5,7,7,5}},{'I',{7,2,2,2,7}},{'G',{7,4,5,5,7}},{'R',{6,5,6,5,5}},{'X',{5,5,2,5,5}},{'T',{7,2,2,2,2}},{'S',{7,4,7,1,7}},{'Q',{7,5,5,7,1}},{'L',{4,4,4,4,7}},{'K',{5,5,6,5,5}},{'Z',{7,1,2,4,7}},{'V',{5,5,5,5,2}},{'Y',{5,5,2,2,2}},{'U',{5,5,5,5,7}},{'F',{7,4,6,4,4}},{'m',{0,7,7,5,5}},{'.',{0,0,0,0,2}},{'/',{1,1,2,4,4}},{'-',{0,0,7,0,0}}};
static void pixel(uint8_t *b[8],unsigned x,unsigned y){if(x<128&&y<64)b[y/8][x]|=(uint8_t)(1u<<(y%8));}
static void text(uint8_t *b[8],unsigned x,unsigned y,const char *s,unsigned scale){for(;*s;s++,x+=4*scale){for(unsigned g=0;g<sizeof glyphs/sizeof *glyphs;g++)if(glyphs[g].c==*s){for(unsigned r=0;r<5;r++)for(unsigned c=0;c<3;c++)if(glyphs[g].r[r]&(4u>>c))for(unsigned dy=0;dy<scale;dy++)for(unsigned dx=0;dx<scale;dx++)pixel(b,x+c*scale+dx,y+r*scale+dy);break;}}}
static void digits(char *s,unsigned n,unsigned width){s[width]=0;while(width){s[--width]=(char)('0'+n%10);n/=10;}}
static void render(uint8_t *b[8],const TrDisplayView *v){
 for(unsigned page=0;page<8;page++){memset(b[page],0,128);} unsigned count=0; for(unsigned i=0;i<3;i++)count+=v->row[i].enabled;
 char status[]="RX 0/3";status[3]=(char)('0'+count);text(b,1,1,status,1);text(b,55,1,v->syl?"SYL":"AUTO",1);
 char sql[]="SQL0";sql[3]=(char)('0'+(v->row[0].sql_level>9?9:v->row[0].sql_level));(void)sql;if(v->notice)text(b,30,1,v->notice==1?"SAVED":"ERR",1);else if(v->locked)text(b,30,1,"LOCK",1);else text(b,30,1,v->power==TR_HIGH?"HIGH":v->power==TR_MID?"MID":"LOW",1);
 for(unsigned x=114;x<126;x++){pixel(b,x,1);pixel(b,x,6);}for(unsigned y=1;y<=6;y++){pixel(b,114,y);pixel(b,125,y);}pixel(b,126,3);pixel(b,126,4);for(unsigned x=116;x<116+(v->battery>4?4:v->battery)*2u;x++)for(unsigned y=3;y<5;y++)pixel(b,x,y);
 if(v->menu==8){
  text(b,2,9,"NORM GAIN / OFFSET",1);
  const char *names[]={"R","N","G","V"};char a[8],z[8];
  for(unsigned j=0;j<4;j++){unsigned y=19+10*j;text(b,2,y,names[j],1);digits(a,v->norm_gain[j],4);text(b,20,y,a,1);int o=v->norm_offset[j];z[0]=o<0?'-':' ';digits(z+1,o<0?-o:o,4);text(b,65,y,z,1);unsigned x=v->norm_item%2?65:20;if(v->norm_item/2==j)for(unsigned k=x;k<x+20;k++)pixel(b,k,y+6);}
  text(b,2,59,"1-8 UP/DOWN EXIT",1);return;
 }
 if(v->diagnostic&&!v->menu&&!v->edit&&v->tx<0){
  char a[12];const char *names[]={"RSSI","NOISE","GLITCH","VOICE"};
  unsigned raw[]={v->diag_raw.rssi,v->diag_raw.noise,v->diag_raw.glitch,v->diag_raw.voice};
  text(b,2,9,"V",1);digits(a,v->selected+1,1);text(b,6,9,a,1);text(b,28,9,"RAW",1);text(b,52,9,"NORM",1);text(b,88,9,"CUM",1);
  for(unsigned j=0;j<4;j++){unsigned y=18+9*j;text(b,0,y,names[j],1);if(v->diag_valid){digits(a,raw[j],5);text(b,28,y,a,1);int32_t n=(int32_t)raw[j]*v->norm_gain[j]/100+v->norm_offset[j];a[0]=n<0?'-':' ';digits(a+1,n<0?-n:n,7);text(b,50,y,a,1);}if(v->diag_count){int32_t c=v->diag_cum[j];a[0]=c<0?'-':' ';digits(a+1,c<0?-c:c,9);text(b,86,y,a,1);}}
  text(b,2,55,"N",1);digits(a,v->diag_count,2);text(b,8,55,a,1);text(b,22,55,"SQL",1);digits(a,v->row[v->selected].sql_level,1);text(b,36,55,a,1);text(b,46,55,v->diag_valid?"":"STALE",1);text(b,82,55,v->rx==(int)v->selected?"RX":"MUTE",1);return;
 }
 if(v->menu){
  char val[8];
  if(v->submenu){bool syl=v->menu==5;text(b,2,10,syl?"SYL TIME":"AUTO TIME",2);const char *names[]={"1 SETTLE","2 WINDOW","3 HANG","4 ZERO TIME"};unsigned values[]={syl?v->syl_settle_ms:v->settle_ms,syl?v->syl_window_ms:v->window_ms,syl?v->syl_hang_ms:v->auto_hang_ms,syl?v->syl_zero_s:v->auto_zero_s};for(unsigned i=0;i<4;i++){unsigned y=23+i*8;text(b,2,y,names[i],1);digits(val,values[i],4);text(b,78,y,val,1);text(b,98,y,i==3?"S":"mS",1);if(i==3&&!values[i])text(b,78,y,"OFF",1);if(v->submenu==i+1)for(unsigned x=0;x<128;x++)pixel(b,x,y-1);}text(b,2,57,"1-4 UP/DOWN EXIT",1);return;}
  const char *names[]={"1 SQL","2 TYPE","3 STEP","4 AUTO TIME","5 SYL TIME","6 TOT","7 TX POWER"};
  for(unsigned i=0;i<7;i++){unsigned y=9+i*8;text(b,2,y,names[i],1);if(v->menu==i+1)for(unsigned x=0;x<128;x++)pixel(b,x,y-1);}
  digits(val,v->sql_default,1);text(b,82,9,val,1);text(b,82,17,v->syl?"SYL":"AUTO",1);digits(val,v->step_hz,6);text(b,82,25,val,1);text(b,82,33,"M",1);text(b,82,41,"M",1);digits(val,v->tot_s,3);text(b,82,49,val,1);text(b,82,57,"8 NORM",1);return;
 }
 for(unsigned i=0;i<3;i++){
 const TrDisplayRow *r=&v->row[i];unsigned y=8+i*18;char slot[]={(char)('A'+i),0};text(b,2,y+4,slot,2);char num[12];
 if(r->mode==TR_DIRECT){text(b,11,y+2,r->mod==TR_AM?"AM":r->mod==TR_FMW?"FMW":"FMN",1);if(r->hz&&r->hz<1000000000u){digits(num,r->hz/1000000,3);num[3]='.';digits(num+4,(r->hz%1000000)/10,5);text(b,11,y+7,num,2);}else text(b,11,y+7,"---",2);}
 else {text(b,11,y+4,r->mode==TR_RIVER?"PEh":r->mode==TR_AVIA?"ABI":"MOP",2);if(r->channel&&r->channel<=9999)digits(num,r->channel,r->channel>999?4:r->channel>99?3:2);else strcpy(num,"--");text(b,36,y+2,num,r->channel>999?2:3);}

 char level[]="S0";level[1]='0'+r->sql_level;text(b,116,y+2,level,1);
 bool tx=v->tx==(int)i,rx=r->enabled&&v->rx==(int)i;
 if(r->enabled&&r->signal&&!rx&&!tx){text(b,85,y+2,"SIG",1);for(unsigned k=0;k<4;k++)if(r->strength>k*25u)for(unsigned h=0;h<2+k;h++)pixel(b,99+k*2,y+6-h);}
 if(tx)text(b,87,y+10,"TX",1);else if(rx){text(b,87,y+10,"RX",1);if(r->signal)for(unsigned k=0;k<4;k++)if(r->strength>k*25u)for(unsigned h=0;h<2+k;h++)pixel(b,103+k*3,y+14-h);}else {if(!r->enabled)text(b,87,y+2,"OFF",1);if(r->age>=0&&r->age<60){char age[]="RX 00m";age[3]=(char)('0'+r->age/10);age[4]=(char)('0'+r->age%10);text(b,87,y+10,age,1);}}
 if(v->edit&&v->selected==i){
  for(unsigned yy=y+1;yy<y+17;yy++)for(unsigned x=1;x<127;x++)b[yy/8][x]&=(uint8_t)~(1u<<(yy%8));
  text(b,3,y+2,v->edit==2?"FREQ":"CH",1);
  unsigned n=v->n>8?8:v->n;digits(num,v->digits,n);num[n]='-';num[n+1]=0;text(b,3,y+7,num,2);text(b,85,y+2,"M OK",1);text(b,85,y+10,"EXIT",1);
 }
 if(v->selected==i){for(unsigned x=0;x<128;x++){pixel(b,x,y);pixel(b,x,y+17);}for(unsigned yy=y;yy<y+18;yy++){pixel(b,0,yy);pixel(b,127,yy);}}
 if(tx||rx)for(unsigned yy=y;yy<y+18;yy++)for(unsigned x=0;x<128;x++)b[yy/8][x]^=(uint8_t)(1u<<(yy%8));
 }
}
void tr_display(uint8_t b[8][128],const TrDisplayView *v){uint8_t *pages[8];for(unsigned i=0;i<8;i++)pages[i]=b[i];render(pages,v);}
void tr_display_split(uint8_t status[128],uint8_t frame[7][128],const TrDisplayView *v){uint8_t *pages[8]={status};for(unsigned i=1;i<8;i++)pages[i]=frame[i-1];render(pages,v);}
void tr_display_view(TrDisplayView *v,const TrState *s,const TrSquelch q[3],uint32_t now,int rx,int tx,unsigned battery){
 memset(v,0,sizeof *v);v->selected=s->selected;v->sql_default=s->sql_level;v->auto_zero_s=s->auto_zero_s;v->syl_zero_s=s->syl_zero_s;v->syl=s->syl;v->power=s->power;v->rx=rx;v->tx=tx;v->battery=battery>4?4:battery;
 for(unsigned i=0;i<3;i++){const TrSlot *a=&s->slot[i];TrDisplayRow *r=&v->row[i];r->mode=a->mode;r->mod=tr_mod(a);r->channel=a->mode<3&&a->channel[a->mode]<s->plans[a->mode].count?s->plans[a->mode].entries[a->channel[a->mode]].number:0;r->hz=a->profile[a->mode].rx_hz;r->sql_level=a->sql;r->enabled=a->rx_enabled;r->age=tr_sq_age(&q[i],now);r->signal=q[i].signal&&now-q[i].last_signal_ms<3000u;r->strength=q[i].strength;}
}
