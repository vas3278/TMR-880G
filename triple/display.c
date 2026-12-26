#include "display.h"
#include "menu.h"
static const uint16_t tr_ctcss_values[50] = {
     670,  693,  719,  744,  770,  797,  825,  854,  885,  915,
     948,  974, 1000, 1035, 1072, 1109, 1148, 1188, 1230, 1273,
    1318, 1365, 1413, 1462, 1514, 1567, 1598, 1622, 1655, 1679,
    1713, 1738, 1773, 1799, 1835, 1862, 1899, 1928, 1966, 1995,
    2035, 2065, 2107, 2181, 2257, 2291, 2336, 2418, 2503, 2541
};

static const uint16_t tr_dcs_values[104] = {
    0x0013, 0x0015, 0x0016, 0x0019, 0x001A, 0x001E, 0x0023, 0x0027,
    0x0029, 0x002B, 0x002C, 0x0035, 0x0039, 0x003A, 0x003B, 0x003C,
    0x004C, 0x004D, 0x004E, 0x0052, 0x0055, 0x0059, 0x005A, 0x005C,
    0x0063, 0x0065, 0x006A, 0x006D, 0x006E, 0x0072, 0x0075, 0x007A,
    0x007C, 0x0085, 0x008A, 0x0093, 0x0095, 0x0096, 0x00A3, 0x00A4,
    0x00A5, 0x00A6, 0x00A9, 0x00AA, 0x00AD, 0x00B1, 0x00B3, 0x00B5,
    0x00B6, 0x00B9, 0x00BC, 0x00C6, 0x00C9, 0x00CD, 0x00D5, 0x00D9,
    0x00DA, 0x00E3, 0x00E6, 0x00E9, 0x00EE, 0x00F4, 0x00F5, 0x00F9,
    0x0109, 0x010A, 0x010B, 0x0113, 0x0119, 0x011A, 0x0125, 0x0126,
    0x012A, 0x012C, 0x012D, 0x0132, 0x0134, 0x0135, 0x0136, 0x0143,
    0x0146, 0x014E, 0x0153, 0x0156, 0x015A, 0x0166, 0x0175, 0x0186,
    0x018A, 0x0194, 0x0197, 0x0199, 0x019A, 0x01AC, 0x01B2, 0x01B4,
    0x01C3, 0x01CA, 0x01D3, 0x01D9, 0x01DA, 0x01DC, 0x01E3, 0x01EC,
};


#include <string.h>
#include "fonts.h"
#include "locale.h"
static void pixel(uint8_t *b[8],unsigned x,unsigned y){if(x<128&&y<64)b[y/8][x]|=(uint8_t)(1u<<(y%8));}
static void border_dot(uint8_t *b[8],unsigned x,unsigned y,unsigned n,bool ants,unsigned phase){if(!ants||((n+8u-phase)&7u)<4u)pixel(b,x,y);}
static void border(uint8_t *b[8],unsigned x,unsigned y,unsigned w,unsigned h,bool ants,unsigned phase){
 unsigned n=0;
 for(unsigned k=0;k<w;k++)border_dot(b,x+k,y,n++,ants,phase);
 for(unsigned k=1;k<h;k++)border_dot(b,x+w-1,y+k,n++,ants,phase);
 for(unsigned k=1;k<w;k++)border_dot(b,x+w-1-k,y+h-1,n++,ants,phase);
 for(unsigned k=1;k+1<h;k++)border_dot(b,x,y+h-1-k,n++,ants,phase);
}
static unsigned text_width(const char *s,unsigned scale){return (unsigned)strlen(s)*(scale==1?5:4*scale);}
#ifdef TR_DISPLAY_AUDIT
extern void tr_audit_text(const char *,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned);
extern void tr_audit_clear(unsigned,unsigned,unsigned,unsigned);
#endif
static void text_impl(uint8_t *b[8],unsigned x,unsigned y,const char *s,unsigned scale
#ifdef TR_DISPLAY_AUDIT
,unsigned line
#endif
){
 static const uint8_t widths[]={4,6,9,13},heights[]={6,10,15,19};
 if(scale<1||scale>4)return;
 unsigned w=widths[scale-1],h=heights[scale-1],pitch=scale==1?5:4*scale;
#ifdef TR_DISPLAY_AUDIT
 if(*s)tr_audit_text(s,x,y,(unsigned)(strlen(s)-1)*pitch+w,h,scale,line);
#endif
 for(;*s;s++,x+=pitch){
  unsigned ch=(uint8_t)*s;
  if(ch>=128&&ch-128<sizeof tr_cyrillic/sizeof tr_cyrillic[0]){
   if(scale<=2)for(unsigned r=0;r<h;r++){unsigned bits=tr_cyrillic[ch-128][r*10/h];for(unsigned k=0;k<w;k++)if(bits&(1u<<(5u-k*6u/w)))pixel(b,x+k,y+r);}
   continue;
  }
  const char *p=strchr(tr_font_chars,*s);if(!p)continue;
  unsigned g=(unsigned)(p-tr_font_chars);
  for(unsigned r=0;r<h;r++){unsigned bits=scale==1?tr_font_1[g][r]:scale==2?tr_font_2[g][r]:scale==3?tr_font_3[g][r]:tr_font_4[g][r];
   for(unsigned k=0;k<w;k++)if(bits&(1u<<(w-1-k)))pixel(b,x+k,y+r);
  }
 }
}
#ifdef TR_DISPLAY_AUDIT
#define text(b,x,y,s,scale) text_impl((b),(x),(y),(s),(scale),__LINE__)
#else
#define text text_impl
#endif
static void digits(char *s,unsigned n,unsigned width){s[width]=0;while(width){s[--width]=(char)('0'+n%10);n/=10;}}
static void menu_frame(uint8_t *b[8]){
 for(unsigned y=8;y<64;y++)pixel(b,46,y);
 for(unsigned x=0;x<128;x++)pixel(b,x,8);
 for(unsigned x=47;x<128;x++)pixel(b,x,54);
}
static void hints(uint8_t *b[8],bool editing,bool numeric){
 text(b,49,57,editing?"M OK":"M EDIT",1);
 text(b,editing?72:81,57,"EXIT",1);
 if(numeric)text(b,95,57,"0-9",1);
 for(unsigned i=0;i<3;i++)for(unsigned j=0;j<=2*i;j++){
  pixel(b,120+j+2-i,55+i);pixel(b,120+j+2-i,63-i);
 }
}
static void right_value(uint8_t *b[8],const char *s,unsigned max){
 unsigned sc=max;while(sc>1&&text_width(s,sc)>78)sc--;
 unsigned w=text_width(s,sc);if(w<=80)text(b,47+(81-w)/2,25,s,sc);
}
static void menu_row(uint8_t *b[8],unsigned y,const char *s,bool selected,bool active,unsigned phase){
 text(b,3,y+2,s,2);if(selected)border(b,0,y,46,13,active,phase);
}
static void render(uint8_t *b[8],const TrDisplayView *v){
 for(unsigned page=0;page<8;page++){memset(b[page],0,128);} unsigned count=0; for(unsigned i=0;i<3;i++)count+=v->row[i].enabled;
 char status[]="0/3";status[0]=(char)('0'+count);text(b,1,1,status,1);text(b,60,1,v->syl?"SYL":"AUTO",1);
 char sql[]="SQL0";sql[3]=(char)('0'+(v->row[0].sql_level>9?9:v->row[0].sql_level));(void)sql;if(v->notice)text(b,30,1,v->notice==1?"SAVED":"ERR",1);else if(v->locked)text(b,30,1,"LOCK",1);else text(b,27,1,v->power==TR_HIGH?"HIGH":v->power==TR_MID?"MID":"LOW",1);
 if(!v->menu&&!v->channel_open&&!v->channel_list&&!v->notice&&!v->locked){
  unsigned i=v->selected;if(!v->diagnostic)for(unsigned j=0;j<3;j++)if(v->row[j].tone_pending&&v->row[j].signal){i=j;break;}
  const TrDisplayRow *r=&v->row[i];if(r->received_type){
   char code[7];bool ok=false;
   if(r->received_type==1&&r->received_code<50){unsigned n=tr_ctcss_values[r->received_code];digits(code,n/10,3);code[3]='.';code[4]='0'+n%10;code[5]=0;ok=true;}
   else if(r->received_type>=2&&r->received_type<=3&&r->received_code<104){unsigned n=tr_dcs_values[r->received_code];code[0]='D';code[1]='0'+((n>>6)&7);code[2]='0'+((n>>3)&7);code[3]='0'+(n&7);code[4]=r->received_type==2?'N':'I';code[5]=0;ok=true;}
   if(ok){memset(b[0]+82,0,31);text(b,83,1,code,1);}
  }
 }
 for(unsigned x=114;x<126;x++){pixel(b,x,1);pixel(b,x,6);}for(unsigned y=1;y<=6;y++){pixel(b,114,y);pixel(b,125,y);}pixel(b,126,3);pixel(b,126,4);for(unsigned x=116;x<116+(v->battery>4?4:v->battery)*2u;x++)for(unsigned y=3;y<5;y++)pixel(b,x,y);
 if(v->channel_open){
  const TrChannelEditor *e=&v->channel_editor;unsigned lang=v->language==1;
  menu_frame(b);unsigned top=e->item>3?e->item-3:0;
  for(unsigned k=0;k<4;k++)menu_row(b,9+14*k,tr_fields_labels[top+k][lang],e->item==top+k,!e->stage,v->ants_phase);
  char buf[16];const char *value=buf;
  static const char *const mods[]={"FMN","FMW","AM"},*const types[]={"OFF","CTCSS","DCS-N","DCS-I"};
  if(e->item<=2){
   char raw[9];if(e->stage)memcpy(raw,e->field,9);else if(!e->item){memset(raw,' ',TR_USER_NAME_MAX);unsigned n=0;while(n<TR_USER_NAME_MAX&&e->draft.name[n]){raw[n]=e->draft.name[n];n++;}raw[TR_USER_NAME_MAX]=0;}else digits(raw,(e->item==1?e->draft.rx_hz:e->draft.tx_hz)/10,8);
   if(e->stage==2)raw[e->pos]=e->symbol;
   for(unsigned i=0;i<tr_ce_width(e);i++){unsigned x=54+i*8+(e->item&&i>=3?5:0);char ch[2]={raw[i],0};text(b,x,27,ch,2);if(e->stage&&i==e->pos)border(b,x-1,24,9,16,true,v->ants_phase);}
   if(e->item){text(b,77,27,".",1);text(b,79,43,"MHz",1);}
   if(e->item==2){int32_t shift=tr_ce_shift(e);if(!shift)text(b,67,16,"SIMPLEX",1);else{buf[0]=shift<0?'-':'+';digits(buf+1,(unsigned)(shift<0?-shift:shift)/1000,6);buf[7]='K';buf[8]=0;text(b,67,16,buf,1);}}
  }else{
   if(e->item==3)value=mods[e->stage?e->value:e->draft.mod];
   else if(e->item==6){unsigned n=e->stage?e->value:e->draft.roger;if(n){buf[0]='0'+n;buf[1]=0;}else value="OFF";}
   else if(e->item==7)value=e->stage&&!e->value?"NO":"YES";
   else{unsigned type=e->stage?e->type:e->item==4?e->draft.rx_type:e->draft.tx_type;unsigned code=e->stage?e->code:e->item==4?e->draft.rx_code:e->draft.tx_code;value=types[type];
    if(type&&(e->stage==2||!e->stage)){text(b,65,13,types[type],1);
     if(type==1&&code<50){unsigned hz=tr_ctcss_values[code];digits(buf,hz/10,3);buf[3]='.';buf[4]='0'+hz%10;buf[5]=0;value=buf[0]=='0'?buf+1:buf;}
     else if(type>=2&&type<=3&&code<104){unsigned n=tr_dcs_values[code];buf[0]='0'+((n>>6)&7);buf[1]='0'+((n>>3)&7);buf[2]='0'+(n&7);buf[3]=0;value=buf;}
     else value="ERR";
    }
   }
   right_value(b,value,3);if(e->stage)border(b,48,20,79,23,true,v->ants_phase);
  }
  hints(b,e->stage!=0,e->stage&&e->item<=2);return;
 }
 if(v->menu==TR_MENU_CHANNELS&&v->submenu){
  unsigned lang=v->language==1;menu_frame(b);
  text(b,3,10,tr_root_labels[8][lang],2);for(unsigned x=3;x<44;x++)pixel(b,x,21);
  for(unsigned i=0;i<3;i++)menu_row(b,22+i*14,tr_channel_labels[i][lang],v->submenu==i+1,!v->channel_list,v->ants_phase);
  if(v->submenu==1)right_value(b,"NEW",3);
  else if(v->channel_delete){text(b,54,13,"DELETE?",2);right_value(b,v->list_name,2);}
  else if(!v->user_count)right_value(b,"EMPTY",2);
  else for(unsigned i=0;i<3&&i<v->list_count;i++){unsigned y=10+i*14;text(b,49,y+3,v->list_names[i],1);char hz[8];digits(hz,v->list_hz[i]/1000000,3);hz[3]='.';digits(hz+4,(v->list_hz[i]%1000000)/1000,3);text(b,91,y+3,hz,1);if(v->channel_list&&v->channel_cursor==v->list_top+i+1)border(b,48,y,79,13,true,v->ants_phase);}
  hints(b,v->channel_list,false);return;
 }
 if(v->diagnostic&&!v->menu){
  unsigned i=v->tx>=0?(unsigned)v->tx:v->selected;
  if(i>=3)i=v->selected;
  const TrDisplayRow *r=&v->row[i];char num[12];
  for(unsigned y=8;y<64;y++)pixel(b,19,y);
  for(unsigned j=0;j<3;j++){
   const TrDisplayRow *q=&v->row[j];unsigned y=8+j*18;
   char label[6]={(char)('1'+j),0};text(b,1,y+1,label,1);
   if(q->mode==TR_MEMORY){memcpy(label,q->name,3);label[3]=0;}
   else if(q->mode==TR_DIRECT)strcpy(label,"pPh");
   else {label[0]=q->mode==TR_MARINE?'M':q->mode==TR_RIVER?'P':'A';digits(label+1,q->channel,q->channel>99?3:2);}
   if(strlen(label)>3)label[3]=0;
   text(b,1,y+8,label,1);
   if(q->enabled&&q->strength&&v->tx!=(int)j)for(unsigned h=0;h<((unsigned)q->strength+6u)/7u&&h<15u;h++)pixel(b,17,y+16-h);
   if(v->tx==(int)j)text(b,7,y+1,"TX",1);
   else if(v->rx==(int)j)text(b,7,y+1,"RX",1);
   else if(!q->enabled)text(b,4,y+1,"OFF",1);
   else if(q->tone_pending&&q->signal)text(b,8,y+1,"C",1);
   else if(j==v->selected)for(unsigned x=6;x<15;x++)pixel(b,x,y+3);
   if((v->tx==(int)j&&v->menu_blink)||v->rx==(int)j)for(unsigned yy=y;yy<y+17;yy++)for(unsigned x=0;x<19;x++)b[yy/8][x]^=(uint8_t)(1u<<(yy%8));
   for(unsigned x=0;x<19;x++)pixel(b,x,y+17);
  }
  if(v->edit){char input[12];unsigned n=v->n>8?8:v->n;digits(input,v->digits,n);input[n]='-';input[n+1]=0;text(b,24,12,v->edit==2?"FREQ":"CHANNEL",2);text(b,24,30,input,3);text(b,24,57,"M OK EXIT",1);return;}
  const char *mode=r->mode==TR_DIRECT?"pPh":r->mode==TR_MARINE?"MOP":r->mode==TR_RIVER?"PEh":"ABiA";
  digits(num,r->hz/1000000,3);num[3]='.';digits(num+4,(r->hz%1000000)/10,5);
  char heading[12];strcpy(heading,mode);
  if(r->mode==TR_MEMORY){memcpy(heading,r->name,9);heading[8]=0;}else if(r->mode!=TR_DIRECT&&r->mode!=TR_AVIA){unsigned w=r->channel>999?4:r->channel>99?3:2;unsigned l=strlen(heading);heading[l++]=' ';digits(heading+l,r->channel,w);}
  unsigned sc=4;while(sc>1&&text_width(heading,sc)>68)sc--;
  text(b,21,10,heading,sc);
  /* Dedicated header cell: x94..123, y10..26. No CSS/frequency overlap. */
  char dbm[5]="----";
  if(r->dbm_valid&&r->enabled&&v->tx<0&&r->dbm<=0&&r->dbm>=-999){
   dbm[0]='-';digits(dbm+1,(unsigned)-r->dbm,3);
  }
  text(b,94,10,dbm,2);text(b,101,21,"DBM",1);
  bool duplex=r->tx_hz&&r->tx_hz!=r->hz;
  if(duplex){
   text(b,21,32,"RX",1);text(b,36,30,num,2);
   digits(num,r->tx_hz/1000000,3);num[3]='.';digits(num+4,(r->tx_hz%1000000)/10,5);
   text(b,21,45,"TX",1);text(b,36,43,num,2);
  }else{
   text(b,21,30,num,3);
   text(b,55,47,r->mod==TR_AM||!r->tx_hz?"RX ONLY":"SIMPLEX",1);
  }
  for(unsigned x=20;x<128;x++)pixel(b,x,55);
  text(b,21,57,r->mod==TR_AM?"AM":r->mod==TR_FMW?"FMW":"FMN",1);
  char sql[]="S0";sql[1]='0'+r->sql_level;text(b,41,57,sql,1);
  if(r->mode==TR_MEMORY){
   for(unsigned k=0;k<2;k++){
    unsigned type=k?r->tx_type:r->rx_type,code=k?r->tx_code:r->rx_code;
    char css[8];css[0]=k?'T':'R';
    if(type==1&&code<50){unsigned n=tr_ctcss_values[code];digits(css+1,n/10,3);css[4]='.';css[5]='0'+n%10;css[6]=0;if(css[1]=='0')memmove(css+1,css+2,5);}
    else if(type>=2&&type<=3&&code<104){unsigned n=tr_dcs_values[code];css[1]='0'+((n>>6)&7);css[2]='0'+((n>>3)&7);css[3]='0'+(n&7);css[4]=type==2?'N':'I';css[5]=0;}
    else strcpy(css+1,"OFF");
    text(b,k?94:61,57,css,1);
   }
  }
  if(v->station_control)border(b,20,8,108,47,true,v->ants_phase);
  return;
 }
 if(v->menu){
  unsigned m=v->menu,sub=v->submenu,lang=v->language==1;
  if(m>TR_MENU_AIR)return;
#ifdef RT_AIS_UNIFIED
  if(v->engineering||m==TR_MENU_ENGINEERING||m==TR_MENU_AIR||m==TR_MENU_STATUS||m==TR_MENU_EXPERIMENTAL){text(b,5,10,"SERVICE",2);text(b,5,34,"TFT MENU",1);return;}
#endif
  if(v->engineering_warning){text(b,28,12,(v->language?"CAUTION":"BHiMAHiE"),2);text(b,14,33,(v->language?"RX SETTINGS":"HACTPO\205Ki pPiEMA"),1);text(b,20,57,"M OK  EXIT",1);return;}
  menu_frame(b);
  unsigned total=tr_menu_children(m),count=v->engineering?TR_MENU_ENGINEERING_COUNT:TR_MENU_ROOT_COUNT;
  const uint8_t *order=v->engineering?tr_menu_engineering:tr_menu_root;
  unsigned index=tr_menu_index(m,order,count);
  if(!sub){
   unsigned cap=count>4?count-4:0;unsigned top=v->menu_top>cap?cap:v->menu_top;if(index<top)top=index;if(index>=top+4)top=index-3;
   for(unsigned k=0;k<4&&top+k<count;k++){unsigned item=order[top+k];menu_row(b,9+14*k,tr_root_labels[item-1][lang],item==m,!v->menu_edit,v->ants_phase);}
  }else{
   unsigned top=v->submenu_top,max=total>3?total-3:0;if(top>max)top=max;if(sub-1<top)top=sub-1;if(sub-1>=top+3)top=sub-3;
   text(b,3,10,tr_root_labels[m-1][lang],2);for(unsigned x=3;x<44;x++)pixel(b,x,21);
   for(unsigned k=0;k<3&&top+k<total;k++){unsigned i=top+k;const char *s=m==8?tr_norm_labels[i][lang]:m==11?tr_led_labels[i][lang]:m==13?tr_disp_labels[i][lang]:m==10?(i?"UART":tr_led_labels[0][lang]):m==TR_MENU_SQL?tr_sql_labels[i][lang]:m==TR_MENU_AIS?tr_ais_labels[i][lang]:m==TR_MENU_CHANNELS?(i==3?tr_root_labels[TR_MENU_STEP-1][lang]:tr_channel_labels[i][lang]):m==TR_MENU_TX?tr_root_labels[tr_menu_field(m,i+1u)-1][lang]:tr_time_labels[i][lang];menu_row(b,22+k*14,s,sub==i+1,!v->menu_edit,v->ants_phase);}
  }
  unsigned field=tr_menu_field(m,sub);if(field!=m){m=field;sub=0;}
  const char *value=0,*unit=0;char buf[16];int32_t n=0;bool timing=m==4||m==5,syl=m==5;
  static const uint32_t steps[]={2500,5000,6250,10000,12500,25000,50000,100000};
  if(sub&&timing){unsigned a[]={syl?v->syl_settle_ms:v->settle_ms,syl?v->syl_window_ms:v->window_ms,syl?v->syl_hang_ms:v->auto_hang_ms,syl?v->syl_zero_s:v->auto_zero_s,syl?v->syl_evidence:v->evidence};n=a[sub-1];if(sub<5)unit=sub==4?"S":"MS";}
  else if(sub&&m==8){if(sub>=14&&sub<=19){unsigned j=(sub-14)/2;n=(sub%2)?v->rssi_cal[j].anchor:v->rssi_cal[j].slope;}else n=tr_sql_cal_get(&v->sql_cal,sub-1);}
  else if(sub&&m==11){n=sub==1?v->led_mode:sub==2?v->led_pulse:v->led_cycle;if(sub==2)unit="MS";}
  else if(sub&&m==13){n=sub==1?v->signal_light:sub==2?v->light_time:v->language;if(sub==2)unit="S";}
  else if(sub&&m==TR_MENU_AIS)n=tr_ais_setting(&v->ais,sub);
  else if(sub&&m==10)n=sub==1?v->diag_mode:v->baud_index;
  else if(m==12)n=v->mic_level;
  else if(m==TR_MENU_SQL)n=sub==TR_SQL_MENU_DAC?v->rx_dac_gain:sub==TR_SQL_MENU_MODE?v->syl:v->sql_default;
  else if(m==2)n=v->syl;
  else if(m==3){while(n<7&&steps[n]!=v->step_hz)n++;unit="HZ";}
  else if(m==6){n=v->tot_s;unit="S";}
  else if(m==7)n=v->default_power;
  else value="OPEN";
  if(v->menu_edit)n=v->menu_value;
  if(sub&&m==TR_MENU_AIS){if(sub==TR_AIS_MENU_BAND)value=n?"WIDE":"NARROW";else if(sub==TR_AIS_MENU_FILTER)value=n?"ON":"OFF";else if(sub==TR_AIS_MENU_NOISE&&!n)value="OFF";else if(sub==TR_AIS_MENU_RESET)value=n?"YES":"NO";}
  if(sub&&m==8){if(sub>=3&&sub<=5){n*=5;unit="%";}else if(sub==6)unit="%";else if(sub==8||sub==9)unit="MS";else if(sub==12){n*=50;unit="MS";}else if(sub==13||sub==20)value=n?"YES":"NO";else if(sub>=14&&sub<=19)unit=sub%2?"DBM":"0.01DB";}
  if(sub&&m==11&&sub==1){static const char *const a[]={"OFF","NORMAL","CODE"};value=a[(unsigned)n<3?(unsigned)n:0];}
  if(sub&&m==13&&sub==1)value=n?"ON":"OFF";
  if(sub&&m==13&&sub==3)value=n?"EN":"RU";
  if(TR_FEATURE_TELEMETRY&&sub&&m==10){if(sub==1){static const char *const a[]={"OFF","LEGACY","WINDOWS","TIMING"};value=TR_FEATURE_LEGACY?a[(unsigned)n<4?(unsigned)n:0]:(n==TR_DIAG_WINDOWS|| (v->menu_edit&&n==1)?"WINDOWS":"OFF");}else n=tr_uart_baud((unsigned)n);}
  if((m==TR_MENU_SQL&&sub==TR_SQL_MENU_MODE)||(!sub&&m==TR_MENU_TYPE))value=n?"SYL":"AUTO";
  if(!sub&&m==7)value=n==2?"HIGH":n==1?"MID":"LOW";
  if(!sub&&m==3)n=steps[(unsigned)n<8?(unsigned)n:0];
  if(!value){unsigned neg=n<0,mag=neg?-n:n,w=1;for(unsigned z=mag;z>=10;z/=10)w++;if(neg)buf[0]='-';digits(buf+neg,mag,w);value=buf;}
  if(!sub&&(m==TR_MENU_TX||m==TR_MENU_SQL||m==9||m==11||m==13||m==14||m==10||m==4||m==5||m==8)){
   if(m==9||m==11||m==13){const char (*a)[2][6]=m==9?tr_channel_labels:m==11?tr_led_labels:tr_disp_labels;for(unsigned i=0;i<3;i++)text(b,51,12+i*13,a[i][lang],2);}
   else if(m==TR_MENU_TX){for(unsigned i=0;i<3;i++)text(b,51,12+i*13,tr_root_labels[tr_menu_field(m,i+1u)-1][lang],2);}
   else if(m==TR_MENU_SQL){for(unsigned i=0;i<tr_menu_children(m);i++)text(b,51,12+i*13,tr_sql_labels[i][lang],2);}
   else if(m==14){for(unsigned i=0;i<TR_MENU_ENGINEERING_COUNT;i++)text(b,51+(i/3)*40,12+(i%3)*13,tr_root_labels[tr_menu_engineering[i]-1][lang],1);}
   else if(TR_FEATURE_TELEMETRY&&m==10){text(b,51,12,tr_led_labels[0][lang],2);text(b,51,25,"UART",2);}
   else {const char (*a)[2][6]=m==8?tr_norm_labels:tr_time_labels;unsigned n=m==8?8:5;for(unsigned i=0;i<n;i++)text(b,50+(i/4)*39,10+(i%4)*10,a[i][lang],1);}
  }else right_value(b,value,3);
  if(unit)text(b,47+(81-text_width(unit,1))/2,45,unit,1);
  if(v->menu_edit)border(b,48,20,79,23,true,v->ants_phase);
  hints(b,v->menu_edit,false);return;
 }
 for(unsigned i=0;i<3;i++){
 const TrDisplayRow *r=&v->row[i];unsigned y=8+i*18;char slot[]={(char)('A'+i),0};text(b,2,y+2,slot,1);char num[12];
 if(r->mode==TR_MEMORY){text(b,11,y+4,r->name,2);}
 else if(r->mode==TR_DIRECT){text(b,11,y+1,r->mod==TR_AM?"AM":r->mod==TR_FMW?"FMW":"FMN",1);if(r->hz&&r->hz<1000000000u){digits(num,r->hz/1000000,3);num[3]='.';digits(num+4,(r->hz%1000000)/10,5);text(b,11,y+7,num,2);}else text(b,11,y+7,"---",2);}
 else {text(b,11,y+4,r->mode==TR_RIVER?"PEh":r->mode==TR_AVIA?"ABiA":"MOP",2);
 unsigned x=r->mode==TR_AVIA?44:36;
 if(v->edit==1&&v->selected==i){
  unsigned count=v->n>4?4:v->n,scale=count>=4?2:3,pitch=4*scale;
  digits(num,v->digits,count);text(b,x,y+2,num,scale);
  if(count<4&&x+count*pitch+6<85)for(unsigned k=0;k<7;k++)pixel(b,x+count*pitch+k,y+16);
 }else{if(r->channel&&r->channel<=9999)digits(num,r->channel,r->channel>999?4:r->channel>99?3:2);else strcpy(num,"--");text(b,x,y+2,num,r->channel>999?2:3);}
 }

 char level[]="S0";level[1]='0'+r->sql_level;text(b,116,y+2,level,1);
 bool tx=v->tx==(int)i,rx=r->enabled&&v->rx==(int)i;
 if(r->enabled&&r->signal&&r->tone_pending&&!rx&&!tx)text(b,85,y+2,"C",1);
 if(r->enabled&&r->strength&&!tx)for(unsigned k=0;k<4;k++)if(r->strength>k*25u)for(unsigned h=0;h<2+k;h++)for(unsigned dx=0;dx<2;dx++)pixel(b,103+k*3+dx,y+15-h);
 if(tx)text(b,87,y+10,"TX",1);else if(rx){text(b,87,y+10,"RX",1);}else {if(!r->enabled)text(b,87,y+2,"OFF",1);if(r->enabled&&r->age>=0&&r->age<3600){unsigned n=(unsigned)r->age;char age[]="00s";if(n>=60){n/=60;age[2]='m';}age[0]=(char)('0'+n/10);age[1]=(char)('0'+n%10);text(b,85,y+10,age,1);}}
 if(v->edit&&v->selected==i&&(v->edit==2||r->mode==TR_MEMORY)){
  #ifdef TR_DISPLAY_AUDIT
  tr_audit_clear(1,y+1,126,16);
#endif
  for(unsigned yy=y+1;yy<y+17;yy++)for(unsigned x=1;x<127;x++)b[yy/8][x]&=(uint8_t)~(1u<<(yy%8));
  text(b,3,y+2,v->edit==2?"FREQ":"CH",1);
  unsigned n=v->n>8?8:v->n;digits(num,v->digits,n);num[n]='-';num[n+1]=0;text(b,3,y+7,num,2);text(b,85,y+2,"M OK",1);text(b,85,y+10,"EXIT",1);
 }
 if(v->selected==i)border(b,0,y,128,18,v->station_control,v->ants_phase);
 if((tx&&v->menu_blink)||rx)for(unsigned yy=y;yy<y+18;yy++)for(unsigned x=0;x<128;x++)b[yy/8][x]^=(uint8_t)(1u<<(yy%8));
 }
}
void tr_display(uint8_t b[8][128],const TrDisplayView *v){uint8_t *pages[8];for(unsigned i=0;i<8;i++)pages[i]=b[i];render(pages,v);}
void tr_display_split(uint8_t status[128],uint8_t frame[7][128],const TrDisplayView *v){uint8_t *pages[8]={status};for(unsigned i=1;i<8;i++)pages[i]=frame[i-1];render(pages,v);}
void tr_display_view(TrDisplayView *v,const TrState *s,const TrSquelch q[3],uint32_t now,int rx,int tx,unsigned battery){
 memset(v,0,sizeof *v);
#ifdef RT_AIS_UNIFIED
 v->air=s->air;v->ais_log=s->ais_log;
#endif
 v->ais=s->ais;v->sql_cal=s->sql_cal;memcpy(v->rssi_cal,s->rssi_cal,sizeof v->rssi_cal);v->language=s->language;v->diag_mode=s->diag_mode;v->mic_level=s->mic_level;v->led_mode=s->led_mode;v->light_time=s->light_time;v->led_pulse=s->led_pulse;v->led_cycle=s->led_cycle;v->signal_light=s->signal_light;v->baud_index=s->baud_index;v->selected=s->selected;v->sql_default=s->sql_level;v->rx_dac_gain=s->rx_dac_gain;v->auto_zero_s=s->auto_zero_s;v->syl_zero_s=s->syl_zero_s;v->syl=s->syl;v->power=s->power;v->rx=rx;v->tx=tx;v->battery=battery>4?4:battery;
 for(unsigned i=0;i<3;i++){const TrSlot *a=&s->slot[i];TrDisplayRow *r=&v->row[i];r->mode=a->mode;r->mod=tr_mod(a);if(a->mode==TR_MEMORY){memcpy(r->name,a->user.name,9);r->rx_type=a->user.rx_type;r->rx_code=a->user.rx_code;r->tx_type=a->user.tx_type;r->tx_code=a->user.tx_code;r->roger=a->user.roger;}r->channel=a->mode<3&&a->channel[a->mode]<s->plans[a->mode].count?s->plans[a->mode].entries[a->channel[a->mode]].number:0;r->hz=a->profile[a->mode].rx_hz;r->tx_hz=a->profile[a->mode].tx_hz;r->sql_level=a->sql;r->enabled=a->rx_enabled;r->age=tr_sq_age(&q[i],now);if(r->age>=60)r->age=(r->age/60)*60;r->signal=q[i].signal&&now-q[i].last_signal_ms<3000u;r->strength=q[i].strength;}
}

/* Approved 128x52 logo, page-major RLE, decoded into existing LCD buffers. */
static const uint8_t tr_logo_rle[]={

 0x94,0x00,0x11,0xe0,0xf0,0xf0,0xc0,0x00,0x80,0x80,0xe0,0x60,0x60,0xc6,0xce,0x8c,
 0x1c,0x38,0x70,0xe0,0xc0,0xed,0x00,0x83,0xff,0x0e,0x00,0x01,0x01,0x03,0xff,0x7e,
 0x00,0x81,0xff,0x7f,0x00,0x00,0x3f,0xff,0xc7,0x8a,0xc0,0x81,0x00,0x88,0xc0,0x81,
 0x80,0x82,0x00,0x84,0xc0,0x81,0x00,0x89,0xc0,0x00,0x80,0x82,0x00,0x00,0x80,0x83,
 0xc0,0x88,0x00,0x8b,0xc0,0x9d,0x00,0x04,0xc0,0xf0,0xf0,0x78,0x3f,0x83,0x9f,0x82,
 0xb8,0x82,0xbc,0x03,0x3c,0xf1,0xf0,0xe0,0x82,0x00,0x83,0x03,0x84,0xff,0x83,0x03,
 0x81,0x00,0x83,0xff,0x83,0xf3,0x05,0xff,0xff,0x7f,0x3f,0x08,0x00,0x84,0xff,0x81,
 0x00,0x84,0xff,0x82,0xf3,0x05,0xff,0x7f,0x7f,0x3f,0x1e,0x00,0x84,0xff,0x88,0x00,
 0x84,0xff,0x85,0x73,0x00,0x03,0x9d,0x00,0x04,0x7f,0xff,0xff,0xfe,0x80,0x89,0x83,
 0x00,0x80,0x82,0xff,0x84,0x00,0x81,0x80,0x82,0x1f,0x81,0x9f,0x83,0x00,0x01,0x80,
 0x00,0x82,0x1f,0x0b,0x9f,0x80,0x80,0x83,0x0f,0x1f,0x1f,0x9e,0x18,0x10,0x80,0x9f,
 0x82,0x1f,0x00,0x9f,0x81,0x00,0x84,0x9f,0x83,0x00,0x83,0x80,0x00,0x00,0x83,0x1f,
 0x81,0x9f,0x83,0x1e,0x03,0x9e,0x9e,0x80,0x00,0x82,0x1f,0x01,0x9f,0x1f,0x82,0x1e,
 0x82,0x9e,0x01,0x1e,0x1c,0x9d,0x00,0x00,0xff,0x81,0x7f,0x82,0x3c,0x00,0xbf,0x82,
 0xbc,0x01,0xbe,0xbf,0x82,0x3c,0x02,0x7f,0x7f,0x40,0x83,0x00,0x22,0x1f,0x3f,0x03,
 0x0f,0x1e,0x07,0x07,0x3f,0x00,0x30,0x3c,0x0f,0x09,0x0f,0x1e,0x38,0x00,0x3f,0x9f,
 0x84,0x9c,0xbf,0xb3,0x00,0x3f,0x1f,0x00,0x3f,0x3f,0x03,0x0e,0x1c,0x3f,0x1f,0x00,
 0x81,0x3f,0x82,0x36,0x83,0x00,0x08,0x3f,0x3f,0x04,0x0c,0x3f,0x33,0x20,0x38,0x1f,
 0x82,0x0f,0x03,0x3c,0x30,0x00,0x3f,0x82,0x30,0x07,0x1f,0x0f,0x00,0x3f,0x1f,0x00,
 0x1f,0x3b,0x82,0x30,0x01,0x3b,0x1f,0x98,0x00,0x02,0x10,0x10,0x18,0x81,0x0c,0x81,
 0x0e,0x86,0x07,0x82,0x0f,0x83,0x1f,0x02,0x1e,0x3e,0x3c,0x81,0x7c,0x81,0x78,0x85,
 0x70,0x82,0x38,0x81,0x1c,0x81,0x1e,0x81,0x4f,0x81,0x6f,0x85,0x67,0x00,0xe7,0x82,
 0xef,0x06,0xce,0xde,0xdc,0x9c,0x98,0x98,0xb8,0x83,0x30,0x82,0x70,0x82,0x38,0x01,
 0x3c,0x1c,0x82,0x1e,0x00,0x1f,0x86,0x0f,0x00,0x0e,0x81,0x1e,0x82,0x1c,0x01,0x18,
 0x38,0x82,0x30,0x84,0x20,0x81,0x00,0x81,0x10,0xcd,0x00,0x8a,0x01,0xb1,0x00
};
#ifndef TR_SPLASH_VERSION
#define TR_SPLASH_VERSION "1.088"
#endif
void tr_splash_split(uint8_t status[128],uint8_t frame[7][128]){
 uint8_t *pages[8]={status};for(unsigned p=1;p<8;p++)pages[p]=frame[p-1];
 unsigned i=0,pos=0;
 while(i<sizeof tr_logo_rle){unsigned c=tr_logo_rle[i++],n=(c&127)+1;
  uint8_t v=0;if(c&128)v=tr_logo_rle[i++];
  while(n--){pages[pos>>7][pos&127]=(c&128)?v:tr_logo_rle[i++];pos++;}
 }
 memset(pages[7],0,128);
 text(pages,(128u-text_width(TR_SPLASH_VERSION,2)+2u)/2u,54,TR_SPLASH_VERSION,2);
}

