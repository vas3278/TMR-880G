#include "tmr_ui.h"
#include "diagnostics/bsp_panel.h"
#include "../../triple/menu.h"
#include "../../dcs.h"
#include <stdio.h>
#include <string.h>

#define BG 0x10c4u
#define SELECT_BG 0x2376u
#define SELECT_EDGE 0x07ffu
#define EDIT_EDGE 0xffe0u
#define WHITE 0xffffu
#define MUTED 0xa514u
#define TX_RED 0xf800u
#define RX_GREEN 0x07e0u
#define KEY_MENU 0x46d6u /* turquoise, one continuous stroke */
#define KEY_EXIT 0xfd68u /* orange, two short strokes */

typedef struct {
 char line1[24],line2[24];
 uint16_t fg,bg,top,height;
 uint8_t strength,kind,selected,cursor;
} Ui;
_Static_assert(sizeof(Ui)<=LCDQ_MODEL,"native zone model");
static void pixel(uint8_t *out,unsigned i,uint16_t c){out[2*i]=c>>8;out[2*i+1]=(uint8_t)c;}
static unsigned codepoint(const char **p){
 const unsigned char *s=(const unsigned char *)*p;unsigned c=*s++;
 if(c>=0xc0&&c<=0xdf&&(*s&0xc0)==0x80)c=((c&31u)<<6)|(*s++&63u);
 *p=(const char *)s;return c;
}
static unsigned glyph(unsigned c,unsigned y){
 static const uint8_t cy[32][7]={
 {14,17,17,31,17,17,17},{31,16,16,30,17,17,30},{30,17,17,30,17,17,30},{31,16,16,16,16,16,16},
 {14,10,10,10,10,31,17},{31,16,16,30,16,16,31},{21,21,14,4,14,21,21},{14,17,1,6,1,17,14},
 {17,19,21,21,25,17,17},{10,4,17,19,21,25,17},{17,18,20,24,20,18,17},{7,9,9,9,9,9,17},
 {17,27,21,21,17,17,17},{17,17,17,31,17,17,17},{14,17,17,17,17,17,14},{31,17,17,17,17,17,17},
 {30,17,17,30,16,16,16},{14,17,16,16,16,17,14},{31,4,4,4,4,4,4},{17,17,17,15,1,2,12},
 {4,14,21,21,14,4,4},{17,17,10,4,10,17,17},{18,18,18,18,18,31,1},{17,17,17,15,1,1,1},
 {21,21,21,21,21,21,31},{21,21,21,21,21,31,1},{24,8,8,14,9,9,14},{17,17,17,29,21,21,29},
 {16,16,16,30,17,17,30},{14,17,1,7,1,17,14},{18,21,21,29,21,21,18},{15,17,17,15,5,9,17}};
 if(c>=0x430&&c<=0x44f)c-=32;
 if(c==0x401||c==0x451)c=0x415;
 if(c>=0x410&&c<=0x42f)return cy[c-0x410][y];
 if(c=='%'){static const uint8_t a[]={17,2,4,8,17,0,0};return a[y];}
 if(c=='>'){static const uint8_t a[]={8,4,2,1,2,4,8};return a[y];}
 if(c=='_')return y==6?31:0;
 if(c=='~')return y==2?10:y==3?21:y==4?10:0;
 if(c=='?'){static const uint8_t a[]={14,17,1,2,4,0,4};return a[y];}
 return c<128?bsp_panel_glyph((char)c,y):0;
}
static unsigned chars(const char *s){unsigned n=0;while(*s){(void)codepoint(&s);n++;}return n;}
static unsigned fit(const char *s,unsigned w,unsigned scale){while(scale>1&&chars(s)*6u*scale>w)scale--;return scale;}
static void text(uint8_t *out,lcdq_rect r,unsigned y,unsigned x,unsigned top,unsigned sx,unsigned sy,const char *s,uint16_t color){
 if(y<top||y>=top+7*sy)return;
 for(unsigned i=0;*s&&i<24;i++){
  unsigned bits=glyph(codepoint(&s),(y-top)/sy);
  for(unsigned k=0;k<5;k++)if(bits&(16u>>k))for(unsigned j=0;j<sx;j++){
   unsigned xx=x+i*6*sx+k*sx+j;if(xx>=r.x&&xx<r.x+r.w)pixel(out,xx-r.x,color);
  }
 }
}
static void copy(char dst[24],const char *src){
 size_t n=strlen(src);if(n>23)n=23;
 memcpy(dst,src,n);dst[n]=0;
}
static const char *lang(const TrDisplayView *v,const char *en,const char *ru){return v->language?en:ru;}

/* Physical RT-880G soft-key marks: one long turquoise stroke on the
 * left key, two orange strokes on the right. Render pixels, not glyphs;
 * rounded ends, 24 x 5 px envelope, 4 px gap on EXIT. */
static void key_stroke(uint8_t *out,lcdq_rect r,unsigned y,unsigned x,unsigned top,unsigned w,uint16_t color){
 if(y<top||y>=top+5u)return;
 unsigned inset=(y==top||y==top+4u)?1u:0u;
 for(unsigned i=inset;i<w-inset;i++)if(x+i>=r.x&&x+i<r.x+r.w)pixel(out,x+i-r.x,color);
}
static void softkey_footer(uint8_t *out,lcdq_rect r,unsigned y,const Ui *m){
 unsigned left=r.x+r.w/4u,right=r.x+3u*r.w/4u;
 unsigned offset=m->cursor?8u:0u; /* optional compact TMR status above */
 if(m->cursor){
  const char *status=m->cursor==2?"RF ERROR":m->cursor==3?"TX UNAVAILABLE":m->cursor==4?"TX ACTIVE":"TMR RX TX";
  text(out,r,y,r.x+(r.w-chars(status)*6u)/2u,m->top+1u,1,1,status,m->cursor==2?TX_RED:0xbdf7);
 }
 unsigned top=m->top+6u+offset;
 key_stroke(out,r,y,left-12u,top,24u,KEY_MENU);
 key_stroke(out,r,y,right-12u,top,10u,KEY_EXIT);
 key_stroke(out,r,y,right+2u,top,10u,KEY_EXIT);
 unsigned a=fit(m->line1,r.w/2u-12u,2),b=fit(m->line2,r.w/2u-12u,2);
 text(out,r,y,left-chars(m->line1)*6u*a/2u,m->top+20u+offset,a,2,m->line1,WHITE);
 text(out,r,y,right-chars(m->line2)*6u*b/2u,m->top+20u+offset,b,2,m->line2,WHITE);
}

static void render(void *ctx,unsigned id,const uint8_t *data,lcdq_rect r,unsigned y,uint8_t *out){
 (void)ctx;
 if(!id){memset(out,0,r.w*2u);return;}
 if(id==25){
  uint16_t bg=data[0]?TX_RED:RX_GREEN;
  for(unsigned i=0;i<r.w;i++)pixel(out,i,bg);
  text(out,r,y,r.x+15,5,2,2,data[0]?"TX":"RX",data[0]?WHITE:0);return;
 }
 Ui m;memcpy(&m,data,sizeof m);
 unsigned top=m.top,dy=y-top,h=m.height;
 for(unsigned i=0;i<r.w;i++)pixel(out,i,m.bg);
 /* r is a DMA stripe; all vertical geometry uses the WHOLE zone height. */
 if(m.kind==7){
  softkey_footer(out,r,y,&m);
 }else if(m.kind==4){
  unsigned a=fit(m.line1,110,2),b=fit(m.line2,108,2);
  unsigned width=chars(m.line2)*6u*b;
  unsigned right=r.x+r.w-8u-width;
  text(out,r,y,r.x+10,top+5,a,3,m.line1,m.fg);
  text(out,r,y,right,top+5,b,3,m.line2,m.selected?WHITE:0xbdf7);
  if(m.cursor&&dy>=h-5&&dy<h-3){
   unsigned cx=right+(m.cursor-1u)*6u*b;
   for(unsigned i=0;i<5u*b;i++)if(cx+i<r.x+r.w-3u)pixel(out,cx+i-r.x,WHITE);
  }
 }else if(m.kind==8){ /* compact two-column AIS diagnostics */
  unsigned a=fit(m.line1,108,2),b=fit(m.line2,108,2);
  text(out,r,y,r.x+4,top+3,a,2,m.line1,m.fg);
  text(out,r,y,r.x+r.w-4-chars(m.line2)*6u*b,top+3,b,2,m.line2,m.fg);
 }else if(m.kind==9){
  text(out,r,y,r.x+6,top+1,fit(m.line1,r.w-12,2),2,m.line1,m.fg);
  text(out,r,y,r.x+6,top+16,fit(m.line2,r.w-12,2),2,m.line2,m.fg);
 }else if(m.kind==5){
  unsigned a=fit(m.line1,r.w-16,3),width=chars(m.line1)*6u*a;
  text(out,r,y,r.x+(r.w-width)/2,top+5,a,3,m.line1,m.fg);
 }else if(m.kind==6){
  unsigned a=fit(m.line1,r.w-12,2);
  text(out,r,y,r.x+6,top+5,a,2,m.line1,m.fg);
 }else{
  unsigned x=r.x+8;
  unsigned scale=fit(m.line1,r.w-(x-r.x)-4,m.kind==1||m.kind==3?3:2);
  unsigned second=fit(m.line2,r.w-(x-r.x)-4,2);
  text(out,r,y,x,top+4,scale,scale,m.line1,m.fg);
  text(out,r,y,x,top+(m.kind==1||m.kind==3?32:m.kind==2?29:22),second,second,m.line2,m.fg);
  if((m.kind==1||m.kind==2)&&dy>=54&&dy<62)for(unsigned i=5;i<r.w-5u;i++)
   pixel(out,i,i<5u+(r.w-10u)*m.strength/100u?RX_GREEN:0x39e7);
 }
 if(m.selected){
  uint16_t edge=m.selected==2?EDIT_EDGE:SELECT_EDGE;
  for(unsigned i=0;i<r.w;i++)if(dy<3||dy>=h-3u||i<4||i>=r.w-3u)pixel(out,i,edge);
 }else if(m.kind==4&&dy==h-1u)for(unsigned i=0;i<r.w;i++)pixel(out,i,0x39e7);
}
static int submit(unsigned id,lcdq_rect r,Ui *m){m->top=r.y;m->height=r.h;return bsp_panel_zone(id,r,m,sizeof *m);}
static const char *name(const TrDisplayRow *a){return a->mode==TR_MARINE?"MAR":a->mode==TR_RIVER?"RIV":a->mode==TR_AVIA?"AIR":a->mode==TR_MEMORY?a->name:"VFO";}
static const char *mod(const TrDisplayRow *a){return a->mod==TR_AM?"AM":a->mod==TR_FMW?"WFM":"FM";}
static void freq(char s[24],uint32_t hz){snprintf(s,24,"%03lu.%05lu",(unsigned long)(hz/1000000u),(unsigned long)((hz%1000000u)/10u));}

static const char *root_label(const TrDisplayView *v,unsigned m){
 static const char *const en[]={"SQL","TYPE","STEP","AUTO","SYL","TOT","POWER","CAL","CHANNELS","TM","LED","MIC","DISPLAY","ENGINEER"};
 static const char *const ru[]={"ШП","ТИП","ШАГ","AUTO","SYL","TOT","МОЩНОСТЬ","КАЛИБР.","КАНАЛЫ","ТМ","LED","МИКРОФОН","ЭКРАН","ИНЖЕНЕР"};
 return m>=1&&m<=14?lang(v,en[m-1],ru[m-1]):"";
}
static unsigned children(unsigned m){
 switch(m){case TR_MENU_CHANNELS:case TR_MENU_LED:case TR_MENU_DISPLAY:return 3;case TR_MENU_UART:return 2;case TR_MENU_CAL:return 20;case TR_MENU_AUTO:case TR_MENU_SYL:return 5;default:return 0;}
}
static const char *sub_label(const TrDisplayView *v,unsigned m,unsigned i){
 static const char *const time_en[]={"SETTLE","WINDOW","HANG","ZERO","DEPTH"},*const time_ru[]={"УСТ.","ОКНО","ХВОСТ","НУЛЬ","ГЛУБИНА"};
 static const char *const norm[]={"QBASE","QFAST","GAIN","STABN","STABG","HOLD","ADD","MUTE","UNMUTE","AFMIN","BONUS","AFTIME","RESET","VGAIN","VOFF","MGAIN","MOFF","UGAIN","UOFF","R-RESET"};
 static const char *const led_en[]={"MODE","PULSE","CYCLE"},*const led_ru[]={"РЕЖИМ","ИМПУЛЬС","ЦИКЛ"};
 static const char *const disp_en[]={"LIGHT","TIME","LANG"},*const disp_ru[]={"СВЕТ","ВРЕМЯ","ЯЗЫК"};
 static const char *const ch_en[]={"NEW","EDIT","DELETE"},*const ch_ru[]={"НОВЫЙ","ПРАВИТЬ","УДАЛИТЬ"};
 switch(m){
 case TR_MENU_CAL:return norm[i];
 case TR_MENU_LED:return lang(v,led_en[i],led_ru[i]);
 case TR_MENU_DISPLAY:return lang(v,disp_en[i],disp_ru[i]);
 case TR_MENU_CHANNELS:return lang(v,ch_en[i],ch_ru[i]);
 case TR_MENU_UART:return i?"UART":lang(v,"MODE","РЕЖИМ");
 default:return lang(v,time_en[i],time_ru[i]);
 }
}
static void value(char b[24],const TrDisplayView *v,unsigned m,unsigned sub,bool edit){
 static const uint32_t steps[]={2500,5000,6250,10000,12500,25000,50000,100000};
 int32_t n=0;const char *unit="",*word=0;
 bool syl=m==TR_MENU_SYL;
 if(sub&&(m==TR_MENU_AUTO||syl)){
  unsigned a[]={syl?v->syl_settle_ms:v->settle_ms,syl?v->syl_window_ms:v->window_ms,syl?v->syl_hang_ms:v->auto_hang_ms,syl?v->syl_zero_s:v->auto_zero_s,syl?v->syl_evidence:v->evidence};
  n=(int32_t)a[sub-1];unit=sub==4?"s":sub==5?"":"ms";
 }else if(sub&&m==TR_MENU_CAL){
  if(sub>=14&&sub<=19){unsigned j=(sub-14)/2;n=sub%2?v->rssi_cal[j].anchor:v->rssi_cal[j].slope;}
  else if(sub!=20)n=tr_sql_cal_get(&v->sql_cal,sub-1);
 }else if(sub&&m==TR_MENU_LED){n=sub==1?v->led_mode:sub==2?v->led_pulse:v->led_cycle;unit=sub==2?"ms":"";}
 else if(sub&&m==TR_MENU_DISPLAY){n=sub==1?v->signal_light:sub==2?v->light_time:v->language;unit=sub==2?"s":"";}
 else if(sub&&m==TR_MENU_UART)n=sub==1?v->diag_mode:v->baud_index;
 else if(!sub&&m==TR_MENU_SQL)n=v->sql_default;
 else if(!sub&&m==TR_MENU_TYPE)n=v->syl;
 else if(!sub&&m==TR_MENU_STEP){while(n<7&&steps[n]!=v->step_hz)n++;unit="Hz";}
 else if(!sub&&m==TR_MENU_TOT){n=v->tot_s;unit="s";}
 else if(!sub&&m==TR_MENU_POWER)n=v->default_power;
 else if(!sub&&m==TR_MENU_MIC)n=v->mic_level;
 else {copy(b,">");return;}
 if(edit)n=v->menu_value;
 if(sub&&m==TR_MENU_CAL){if(sub>=3&&sub<=5){n*=5;unit="%";}else if(sub==6)unit="%";else if(sub==8||sub==9)unit="ms";else if(sub==12){n*=50;unit="ms";}else if(sub==13||sub==20)word=n?"YES":"NO";else if(sub>=14&&sub<=19)unit=sub%2?"dBm":"0.01dB";}
 if(sub==1&&m==TR_MENU_LED)word=n==1?"NORMAL":n==2?"CODE":"OFF";
 if(sub==1&&m==TR_MENU_DISPLAY)word=n?"ON":"OFF";
 if(sub==3&&m==TR_MENU_DISPLAY)word=n?"EN":"RU";
 if(sub&&m==TR_MENU_UART){if(sub==1)word=(edit?n==1:n==TR_DIAG_WINDOWS)?"WINDOWS":"OFF";else n=(int32_t)tr_uart_baud((unsigned)n);}
 if(!sub&&m==TR_MENU_TYPE)word=n?"SYL":"AUTO";
 if(!sub&&m==TR_MENU_POWER)word=n==2?"HIGH":n==1?"MID":"LOW";
 if(!sub&&m==TR_MENU_STEP)n=(int32_t)steps[(unsigned)n<8?(unsigned)n:0];
 if(word)copy(b,word);else snprintf(b,24,"%ld%s%s",(long)n,*unit?" ":"",unit);
}
static void css(char b[24],unsigned type,unsigned code){
 if(type==1&&code<50){unsigned hz=CTCSS_Options[code];snprintf(b,24,"%u.%u Hz",hz/10,hz%10);}
 else if((type==2||type==3)&&code<104)snprintf(b,24,"D%03o%c",(unsigned)DCS_Options[code],type==2?'N':'I');
 else copy(b,type?"ERROR":"OFF");
}
static void editor_value(char b[24],const TrChannelEditor *e,unsigned i){
 bool active=e->item==i&&e->stage;
 static const char *const mods[]={"FMN","FMW","AM"};
 if(i==0){if(active){memcpy(b,e->field,8);b[8]=0;if(e->stage==2&&e->pos<8)b[e->pos]=(char)e->symbol;}else copy(b,e->draft.name);}
 else if(i<=2){if(active){char n[9];memcpy(n,e->field,8);n[8]=0;if(e->stage==2&&e->pos<8)n[e->pos]=(char)e->symbol;snprintf(b,24,"%.3s.%.5s",n,n+3);}else freq(b,i==1?e->draft.rx_hz:e->draft.tx_hz);}
 else if(i==3){unsigned m=active?e->value:e->draft.mod;copy(b,mods[m<3?m:0]);}
 else if(i==4||i==5){unsigned t=active?e->type:i==4?e->draft.rx_type:e->draft.tx_type;unsigned c=active?e->code:i==4?e->draft.rx_code:e->draft.tx_code;
  if(active&&e->stage==1)copy(b,t==1?"CTCSS":t==2?"DCS-N":t==3?"DCS-I":"OFF");else css(b,t,c);}
 else if(i==6){unsigned n=active?e->value:e->draft.roger;if(n)snprintf(b,24,"%u",n);else copy(b,"OFF");}
 else copy(b,active&&!e->value?"NO":"YES");
}
static int menu_rows(const TrDisplayView *v){
 static const char *const fields_en[]={"NAME","RX","TX","MOD","RX CODE","TX CODE","ROGER","SAVE"},*const fields_ru[]={"ИМЯ","RX","TX","MOD","КОД RX","КОД TX","ROGER","СОХРАН."};
 unsigned m=v->menu,sub=v->submenu;
 const uint8_t *order=v->engineering?tr_menu_engineering:tr_menu_root;
 unsigned total=v->engineering?6:TR_MENU_ROOT_COUNT,top=0;
 if(sub){total=children(m);if(total>8){top=sub>8?sub-8:0;if(top>total-8)top=total-8;}}
 if(v->channel_open){total=8;top=0;}
 else if(v->channel_list||v->channel_delete){total=v->channel_delete?1:v->list_count;top=0;}
 for(unsigned row=0;row<8;row++){
  Ui a={0};a.kind=4;a.bg=BG;a.fg=WHITE;
  unsigned i=top+row;
  if(v->engineering_warning){
   a.kind=5;
   if(row==1)copy(a.line1,lang(v,"CAUTION","ВНИМАНИЕ"));
   if(row==2)copy(a.line1,lang(v,"RX SETTINGS","НАСТРОЙКИ RX"));
  }else if(v->channel_open){
   const TrChannelEditor *e=&v->channel_editor;copy(a.line1,lang(v,fields_en[row],fields_ru[row]));editor_value(a.line2,e,row);
   if(row==e->item){a.selected=e->stage?2:1;if(e->stage&&row<=2&&e->pos<8)a.cursor=(uint8_t)(1+e->pos+(row&&e->pos>=3));}
  }else if(v->channel_delete){
   if(!row){copy(a.line1,lang(v,"DELETE?","УДАЛИТЬ?"));copy(a.line2,v->list_name);a.selected=2;}
  }else if(v->channel_list){
   if(row<total&&row<3){copy(a.line1,v->list_names[row]);freq(a.line2,v->list_hz[row]);a.selected=v->channel_cursor==v->list_top+row+1;}
   else if(!row)copy(a.line1,lang(v,"EMPTY","ПУСТО"));
  }else if(v->edit){
   a.kind=5;
   if(!row)copy(a.line1,lang(v,v->edit==2?"FREQUENCY":"CHANNEL",v->edit==2?"ЧАСТОТА":"КАНАЛ"));
   if(row==2){unsigned n=v->n>8?8:v->n;char b[16];if(n)snprintf(b,sizeof b,"%0*lu_", (int)n,(unsigned long)(v->digits%100000000u));else strcpy(b,"_");copy(a.line1,b);a.selected=2;}
  }else if(i<total){
   unsigned item=sub?m:order[i];unsigned child=sub?i+1:0;
   copy(a.line1,sub?sub_label(v,item,i):root_label(v,item));
   bool sel=sub?sub==child:m==item;
   a.selected=sel?(v->menu_edit?2:1):0;value(a.line2,v,item,child,sel&&v->menu_edit);
  }
  if(a.selected)a.bg=SELECT_BG;
  if(submit(8+row,(lcdq_rect){4,(uint16_t)(28+row*31),232,31},&a))return -1;
 }
 return 0;
}
int rt_tmr_ui_tx_status(RtTmrUi *u,bool active){
 if(!u->scene||u->scene>=4||(u->tx_known&&u->tx_active==active))return 0;
 uint8_t state=active?1:0;
 if(bsp_panel_zone(25,(lcdq_rect){184,0,56,24},&state,1))return -1;
 bsp_panel_priority(25);u->tx_known=true;u->tx_active=active;return 0;
}
int rt_tmr_ui_update(RtTmrUi *u,const TrDisplayView *v,bool fault,bool tx_available){
 bool menu=v->menu||v->channel_open||v->channel_list||v->edit;
 bool detail=!menu&&v->diagnostic;
 int scene=menu?2:detail?3:1;
 if(u->scene!=scene){
  int e=bsp_panel_scene(render,0);if(e)return e<0?e:0;
  u->scene=scene;u->tx_known=false;
  if(bsp_panel_zone(0,(lcdq_rect){0,0,240,320},0,0))return -1;
 }
 Ui m={0};m.fg=WHITE;m.bg=BG;m.kind=6;
 unsigned count=0;for(unsigned i=0;i<3;i++)count+=v->row[i].enabled?1u:0u;
 if(menu)copy(m.line1,v->channel_open?lang(v,"CHANNEL","КАНАЛ"):v->edit?lang(v,"INPUT","ВВОД"):v->menu?root_label(v,v->menu):lang(v,"MENU","МЕНЮ"));
 else snprintf(m.line1,sizeof m.line1,"%u/3 %s %s",count%4u,v->syl?"SYL":"AUTO",v->locked?"LOCK":v->power==TR_HIGH?"HIGH":v->power==TR_MID?"MID":"LOW");
 if(submit(1,(lcdq_rect){0,0,184,24},&m))return -1;
 if(!u->tx_known&&rt_tmr_ui_tx_status(u,v->tx>=0))return -1;
 if(menu){
  if(menu_rows(v))return -1;
 }else{
  for(unsigned i=0;i<3;i++){
   const TrDisplayRow *a=&v->row[i];memset(&m,0,sizeof m);m.kind=detail?2:1;
   m.selected=i==v->selected?(v->station_control?2:1):0;m.bg=m.selected?SELECT_BG:BG;
   m.fg=v->tx==(int)i?0xfbcdu:!a->enabled?MUTED:v->rx==(int)i?RX_GREEN:WHITE;
   m.strength=a->enabled&&v->tx!=(int)i?a->strength:0;
   if(detail){
    snprintf(m.line1,sizeof m.line1,"%c %s",(char)('A'+i),v->tx==(int)i?"TX":v->rx==(int)i?"RX":!a->enabled?"--":"");
    if(a->mode==TR_DIRECT)copy(m.line2,"VFO");else if(a->mode==TR_MEMORY)snprintf(m.line2,sizeof m.line2,"%.3s",a->name);else snprintf(m.line2,sizeof m.line2,"%c%u",a->mode==TR_MARINE?'M':a->mode==TR_RIVER?'R':'A',(unsigned)a->channel);
   }else{
    uint32_t hz=v->tx==(int)i?a->tx_hz:a->hz;
    snprintf(m.line1,sizeof m.line1,"%c %lu.%05lu",(char)('A'+i),(unsigned long)(hz/1000000u),(unsigned long)((hz%1000000u)/10u));
    char state[6]="";if(v->tx==(int)i)strcpy(state,"TX");else if(!a->enabled)strcpy(state,"OFF");else if(v->rx==(int)i)strcpy(state,"RX");else if(a->age>=0&&a->age<3600)snprintf(state,sizeof state,"%um",(unsigned)a->age/60u);
    if(a->mode==TR_DIRECT||a->mode==TR_MEMORY)snprintf(m.line2,sizeof m.line2,"%.6s %.3s S%u %.3s",name(a),mod(a),(unsigned)a->sql_level%10u,state);
    else snprintf(m.line2,sizeof m.line2,"%.3s %u %.3s S%u %.3s",name(a),(unsigned)a->channel%10000u,mod(a),(unsigned)a->sql_level%10u,state);
   }
   if(submit(i+2,(lcdq_rect){4,(uint16_t)(24+i*68),(uint16_t)(detail?52:232),68},&m))return -1;
  }
  if(detail){
   unsigned selected=v->tx>=0&&v->tx<3?(unsigned)v->tx:v->selected<3?v->selected:0;
   const TrDisplayRow *a=&v->row[selected];
   memset(&m,0,sizeof m);m.fg=WHITE;m.bg=BG;
   if(a->mode==TR_DIRECT||a->mode==TR_MEMORY)copy(m.line1,name(a));else snprintf(m.line1,sizeof m.line1,"%.8s %u",name(a),(unsigned)a->channel);
   snprintf(m.line2,sizeof m.line2,"%s S%u",mod(a),(unsigned)a->sql_level);
   if(submit(6,(lcdq_rect){60,24,180,48},&m))return -1;
   m.kind=3;freq(m.line1,a->hz);strcpy(m.line2,"RX");
   if(submit(7,(lcdq_rect){60,72,180,68},&m))return -1;
   if(a->tx_hz&&a->tx_hz!=a->hz){freq(m.line1,a->tx_hz);strcpy(m.line2,v->tx==(int)selected?"TX ACTIVE":tx_available?"TX":"TX LOCK");if(v->tx==(int)selected)m.fg=0xfbcdu;}
   else{strcpy(m.line1,a->mod==TR_AM||!a->tx_hz?"RX ONLY":"SIMPLEX");m.line2[0]=0;}
   if(submit(24,(lcdq_rect){60,140,180,88},&m))return -1;
  }
 }
 memset(&m,0,sizeof m);m.bg=0x0010;m.fg=fault?TX_RED:WHITE;
 if(menu){
  m.kind=7;
  copy(m.line1,v->menu_edit||(v->channel_open&&v->channel_editor.stage)||v->edit?lang(v,"OK","ОК"):lang(v,"SELECT","ВЫБОР"));
  copy(m.line2,lang(v,"BACK","НАЗАД"));
  return submit(5,(lcdq_rect){0,276,240,44},&m);
 }
 copy(m.line1,fault?"RF ERROR":v->tx>=0?"TX ACTIVE":tx_available?"TMR RX TX":"TX UNAVAILABLE");
 if(v->station_control){
  m.kind=7;m.cursor=fault?2:v->tx>=0?4:tx_available?1:3;
  copy(m.line1,lang(v,"OK","ОК"));copy(m.line2,lang(v,"CANCEL","ОТМЕНА"));
 }else copy(m.line2,"RAM SETTINGS");
 if(submit(5,(lcdq_rect){0,228,240,48},&m))return -1;
 if(detail){
  const TrDisplayRow *a=&v->row[v->tx>=0&&v->tx<3?(unsigned)v->tx:v->selected<3?v->selected:0];
  memset(&m,0,sizeof m);m.bg=BG;m.fg=WHITE;
  if(v->tx<0&&a->enabled&&a->rssi_valid)snprintf(m.line1,24,"RSSI RAW %u",a->rssi_raw);else copy(m.line1,"RSSI RAW --");
  if(v->tx<0&&a->enabled&&a->dbm_valid)snprintf(m.line2,24,"~ %d dBm",(int)a->dbm);else copy(m.line2,"~ -- dBm");
  if(submit(26,(lcdq_rect){0,276,240,44},&m))return -1;
 }
 return 0;
}

static void coord(char *s,const char *label,int32_t e7){
 unsigned long mag=(unsigned long)(e7<0?-(int64_t)e7:e7)/1000u;
 snprintf(s,24,"%s %s%lu.%04lu",label,e7<0?"-":"",mag/10000u,mag%10000u);
}
static unsigned long count_ui(uint32_t n){return (unsigned long)(n>99999u?99999u:n);}
static int compare_result(unsigned zone,unsigned y,const RtAisBenchResult*r,const char*title,uint16_t fg){
 Ui m={0};m.kind=8;m.bg=BG;m.fg=fg;
 copy(m.line1,title);snprintf(m.line2,24,"A%lu B%lu",count_ui(r->ok[0]),count_ui(r->ok[1]));
 if(submit(zone,(lcdq_rect){4,y,232,22},&m))return -1;
 m.fg=WHITE;
 if(r->valid){snprintf(m.line1,24,"A%u T%u %c",r->channel+1u,r->last.type,r->path<=4u?" BSFD"[r->path]:' ');snprintf(m.line2,24,"%09lu",(unsigned long)r->last.mmsi);}
 else {copy(m.line1,"NO CRC OK");copy(m.line2,"");}
 if(submit(zone+1,(lcdq_rect){4,y+22,232,22},&m))return -1;
 if(r->valid&&r->last.position&&r->last.fix.valid){coord(m.line1,"LAT",r->last.fix.lat_e7);coord(m.line2,"LON",r->last.fix.lon_e7);}
 else{copy(m.line1,"LAT --");copy(m.line2,"LON --");}
 if(submit(zone+2,(lcdq_rect){4,y+44,232,22},&m))return -1;
 if(r->valid&&r->last.sog_valid)snprintf(m.line1,24,"S %u.%u KN",r->last.fix.sog_ckn/100u,(r->last.fix.sog_ckn/10u)%10u);else copy(m.line1,"S --");
 if(r->valid&&r->last.cog_valid)snprintf(m.line2,24,"C %u.%u DEG",r->last.fix.cog_cdeg/100u,(r->last.fix.cog_cdeg/10u)%10u);else copy(m.line2,"C --");
 if(submit(zone+3,(lcdq_rect){4,y+66,232,22},&m))return -1;
 m.kind=6;copy(m.line1,r->valid&&r->last.named&&r->last.name[0]?r->last.name:" ");
 return submit(zone+4,(lcdq_rect){4,y+88,232,22},&m);
}
static const char *cmx_label(const RtTmrAis*a){
 if(a->modem_state==1)return "INIT";
 if(a->modem_state==3)return "ERR";
 if(a->modem_state!=2)return "OFF";
 return a->modem_mode==2?"B202":a->modem_mode==3?"V23":"TONE";
}
static int compare_page(const RtTmrAis*a){
 Ui m={0};m.bg=BG;m.fg=WHITE;m.kind=6;
 const char *profile=a->profile==RT_AIS_VOICE?"VOICE":a->profile==RT_AIS_RAW?"RAW":"DISC";
 if(a->fault)snprintf(m.line1,24,"AIS ERR %u",a->fault_code);
 else snprintf(m.line1,24,"AIS%u %s %s %s",a->schedule.channel+1u,profile,cmx_label(a),a->capture?"RX":"TUNE");
 if(submit(1,(lcdq_rect){4,0,232,24},&m))return -1;
 if(compare_result(2,24,&a->corr_result,a->baseline_enabled?"PA5 CRC":"CORR CRC",0x07ff)||compare_result(7,134,&a->modem_result,"CMX CRC",0xffe0))return -1;
 m.kind=8;m.fg=MUTED;
 snprintf(m.line1,24,"P%lu H%lu",count_ui(a->preambles),count_ui(a->modem_events));
 snprintf(m.line2,24,"G%lu L%lums",count_ui(a->modem_gaps),count_ui(a->modem_run_max_us/1000u));
 if(submit(12,(lcdq_rect){4,244,232,22},&m))return -1;
 snprintf(m.line1,24,"ADC G%lu",count_ui(a->gaps));snprintf(m.line2,24,"CMX %luus",count_ui(a->modem_poll_gap));
 if(submit(13,(lcdq_rect){4,266,232,22},&m))return -1;
 memset(&m,0,sizeof m);m.kind=9;m.bg=0x0010;m.fg=WHITE;
 copy(m.line1,"1 TMR 2 A 3 B 4 ALT");copy(m.line2,"5RF 6CMX 7CLR 8LIST 9ADC");
 return submit(24,(lcdq_rect){0,288,240,32},&m);
}
int rt_tmr_ui_ais(RtTmrUi *u,const RtTmrAis *a,unsigned first){
 int scene=a->compare?5:4;
 if(u->scene!=scene){
  int e=bsp_panel_scene(render,0);if(e)return e<0?e:0;
  u->scene=scene;u->tx_known=false;
  if(bsp_panel_zone(0,(lcdq_rect){0,0,240,320},0,0))return -1;
 }
 if(a->compare)return compare_page(a);
 Ui m={0};m.bg=BG;m.fg=WHITE;m.kind=6;
 const char *profile=a->profile==RT_AIS_VOICE?"VOICE":a->profile==RT_AIS_RAW?"RAW":"DISC";
 if(a->modem_state==2)snprintf(m.line1,24,"AIS %s %s %luus",profile,cmx_label(a),(unsigned long)(a->modem_poll_gap>99999u?99999u:a->modem_poll_gap));
 else snprintf(m.line1,24,"AIS %s M:%s",profile,a->modem_state==1?"INIT":a->modem_state==3?"ERR":"OFF");
 if(submit(1,(lcdq_rect){4,0,232,24},&m))return -1;
 m.kind=4;copy(m.line1,a->schedule.channel?"AIS2":"AIS1");if(a->fault)snprintf(m.line2,24,"ERR %u",a->fault_code);else copy(m.line2,a->capture?"CAPTURE":"TUNE");
 if(submit(2,(lcdq_rect){4,24,232,31},&m))return -1;
 copy(m.line1,a->config.mode==RT_AIS_ALTERNATE?"ALT TEST":"UNSYNC");snprintf(m.line2,24,"%lu/%lu",(unsigned long)a->frames[0],(unsigned long)a->frames[1]);
 if(submit(3,(lcdq_rect){4,55,232,31},&m))return -1;
 copy(m.line1,"ADC MIN MAX");if(a->stats_valid)snprintf(m.line2,24,"%u/%u",a->min,a->max);else copy(m.line2,"--");
 if(submit(4,(lcdq_rect){4,86,232,31},&m))return -1;
 copy(m.line1,"RMS/RSSI");char rms[8]="--",rssi[8]="--";
 if(a->stats_valid)snprintf(rms,sizeof rms,"%u",a->rms);
 if(a->rssi_valid)snprintf(rssi,sizeof rssi,"%u",a->rssi);
 snprintf(m.line2,24,"%s/%s",rms,rssi);
 if(submit(5,(lcdq_rect){4,117,232,31},&m))return -1;
 snprintf(m.line1,24,"F%lu D%lu",count_ui(a->path_ok[2]),count_ui(a->path_ok[3]));snprintf(m.line2,24,"S%lu B%lu",count_ui(a->path_ok[1]),count_ui(a->path_ok[0]));
 if(submit(6,(lcdq_rect){4,148,232,31},&m))return -1;
 unsigned count=0;for(unsigned i=0;i<RT_NAV_CAP;i++)if(a->store.records[i].mmsi)count++;
 for(unsigned row=0;row<RT_AIS_VISIBLE_TARGETS;row++){
  memset(&m,0,sizeof m);m.kind=4;m.bg=BG;m.fg=WHITE;
  unsigned index=0;
  for(unsigned i=0;i<RT_NAV_CAP;i++)if(a->store.records[i].mmsi){
   const RtAisRecord *r=&a->store.records[i];if(index++!=first+row)continue;
   snprintf(m.line1,24,"%09lu",(unsigned long)r->mmsi);snprintf(m.line2,24,"%.16s",r->name[0]?r->name:r->emergency?"ALARM":"SHIP");
   if(r->emergency)m.fg=0xffe0;
   break;
  }
  if(!count&&!row)copy(m.line1,"NO PACKETS");
  if(submit(8+row,(lcdq_rect){4,(uint16_t)(179+row*31),232,31},&m))return -1;
 }
 memset(&m,0,sizeof m);m.bg=0x0010;m.fg=WHITE;copy(m.line1,"1 TMR 2 A 3 B UP/DN");copy(m.line2,"4ALT 5RF 6CMX 8CMP 9ADC");
 return submit(24,(lcdq_rect){0,276,240,44},&m);
}

