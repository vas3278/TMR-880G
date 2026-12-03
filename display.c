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
static void text(uint8_t *b[8],unsigned x,unsigned y,const char *s,unsigned scale){
 static const uint8_t widths[]={4,6,9,13},heights[]={6,10,15,19};
 if(scale<1||scale>4)return;
 unsigned w=widths[scale-1],h=heights[scale-1],pitch=scale==1?5:4*scale;
 for(;*s;s++,x+=pitch){
  unsigned ch=(uint8_t)*s;
  if(ch>=128&&ch-128<sizeof tr_cyrillic/sizeof tr_cyrillic[0]){
   for(unsigned r=0;r<h;r++){unsigned bits=tr_cyrillic[ch-128][r*6/h];for(unsigned k=0;k<w;k++)if(bits&(1u<<(3u-k*4u/w)))pixel(b,x+k,y+r);}
   continue;
  }
  const char *p=strchr(tr_font_chars,*s);if(!p)continue;
  unsigned g=(unsigned)(p-tr_font_chars);
  for(unsigned r=0;r<h;r++){unsigned bits=scale==1?tr_font_1[g][r]:scale==2?tr_font_2[g][r]:scale==3?tr_font_3[g][r]:tr_font_4[g][r];
   for(unsigned k=0;k<w;k++)if(bits&(1u<<(w-1-k)))pixel(b,x+k,y+r);
  }
 }
}
static void digits(char *s,unsigned n,unsigned width){s[width]=0;while(width){s[--width]=(char)('0'+n%10);n/=10;}}
static void render(uint8_t *b[8],const TrDisplayView *v){
 bool en=v->language==1;
 for(unsigned page=0;page<8;page++){memset(b[page],0,128);} unsigned count=0; for(unsigned i=0;i<3;i++)count+=v->row[i].enabled;
 char status[]="0/3";status[0]=(char)('0'+count);text(b,1,1,status,1);text(b,60,1,v->syl?"SYL":tr_l(en,"ABTO","AUTO"),1);
 char sql[]="SQL0";sql[3]=(char)('0'+(v->row[0].sql_level>9?9:v->row[0].sql_level));(void)sql;if(v->notice)text(b,30,1,v->notice==1?tr_l(en,"\204A\210\205C\221","SAVED"):tr_l(en,"O\215\200","ERR"),1);else if(v->locked)text(b,30,1,tr_l(en,"\200\207OK","LOCK"),1);else text(b,27,1,v->power==TR_HIGH?tr_l(en,"B\220C","HIGH"):v->power==TR_MID?tr_l(en,"CPE\202","MID"):tr_l(en,"H\205\204","LOW"),1);
 if(!v->menu&&!v->channel_open&&!v->channel_list&&!v->notice&&!v->locked){
  unsigned i=v->selected;for(unsigned j=0;j<3;j++)if(v->row[j].tone_pending&&v->row[j].signal){i=j;break;}
  const TrDisplayRow *r=&v->row[i];if(r->received_type){
   char code[7];bool ok=false;
   if(r->received_type==1&&r->received_code<50){unsigned n=tr_ctcss_values[r->received_code];digits(code,n/10,3);code[3]='.';code[4]='0'+n%10;code[5]=0;ok=true;}
   else if(r->received_type>=2&&r->received_type<=3&&r->received_code<104){unsigned n=tr_dcs_values[r->received_code];code[0]='D';code[1]='0'+((n>>6)&7);code[2]='0'+((n>>3)&7);code[3]='0'+(n&7);code[4]=r->received_type==2?'N':'I';code[5]=0;ok=true;}
   if(ok){memset(b[0]+82,0,31);text(b,83,1,code,1);}
  }
 }
 for(unsigned x=114;x<126;x++){pixel(b,x,1);pixel(b,x,6);}for(unsigned y=1;y<=6;y++){pixel(b,114,y);pixel(b,125,y);}pixel(b,126,3);pixel(b,126,4);for(unsigned x=116;x<116+(v->battery>4?4:v->battery)*2u;x++)for(unsigned y=3;y<5;y++)pixel(b,x,y);
 if(v->channel_open){
  const TrChannelEditor *e=&v->channel_editor;
  const char *names[]={tr_l(en,"\205M\224","NAME"),tr_l(en,"\214ACT RX","RX FREQ"),tr_l(en,"\214ACT TX","TX FREQ"),tr_l(en,"MO\202\211\207\224\213\205\224","MOD"),tr_l(en,"KO\202 RX","RX CODE"),tr_l(en,"KO\202 TX","TX CODE"),tr_l(en,"PO\201EP","ROGER"),tr_l(en,"\204A\210\205C\221","SAVE")};
  const char *mods[]={"FMN","FMW","AM"},*types[]={tr_l(en,"B\220K\207","OFF"),"CTCSS","DCS-N","DCS-I"},*roger[]={tr_l(en,"B\220K\207","OFF"),"ROGER 1","ROGER 2"};
  char buf[16],idx[5];const char *name=names[e->item],*value=buf;
  unsigned ns=2;while(ns>1&&text_width(name,ns)>128)ns--;text(b,(128-text_width(name,ns))/2,11,name,ns);
  if(e->item<=2){
   char raw[9];if(e->stage)memcpy(raw,e->field,9);else if(!e->item){memset(raw,' ',8);memcpy(raw,e->draft.name,strlen(e->draft.name));raw[8]=0;}else digits(raw,(e->item==1?e->draft.rx_hz:e->draft.tx_hz)/10,8);
   if(e->stage==2)raw[e->pos]=e->symbol;
   for(unsigned i=0;i<8;i++){unsigned x=7+i*12+(e->item&&i>=3?9:0);char ch[2]={raw[i],0};text(b,x,27,ch,3);
    if(e->stage&&i==e->pos){if(e->stage==1){for(unsigned k=0;k<10;k++)pixel(b,x+k,43);}else for(unsigned y=25;y<44;y++)for(unsigned k=0;k<11;k++)b[y/8][x+k]^=(uint8_t)(1u<<(y%8));}}
   if(e->item)text(b,43,27,".",3);
   if(e->item==2){int32_t shift=tr_ce_shift(e);uint32_t mag=shift<0?(uint32_t)(-shift):(uint32_t)shift;buf[0]=shift<0?'-':'+';digits(buf+1,mag/1000,6);buf[7]='K';buf[8]=0;text(b,42,47,shift?buf:tr_l(en,"C\205M\210\207EKC","SIMPLEX"),1);}
  }else{
   if(e->item==3)value=mods[e->stage?e->value:e->draft.mod];
   else if(e->item==6)value=roger[e->stage?e->value:e->draft.roger];
   else if(e->item==7)value=e->stage&&!e->value?tr_l(en,"HET","NO"):tr_l(en,"\202A","YES");
   else{unsigned type=e->stage?e->type:e->item==4?e->draft.rx_type:e->draft.tx_type;unsigned code=e->stage?e->code:e->item==4?e->draft.rx_code:e->draft.tx_code;value=types[type];if(type&&(e->stage==2||!e->stage)){if(type==1&&code<50){unsigned hz=tr_ctcss_values[code];digits(buf,hz/10,3);buf[3]='.';buf[4]='0'+hz%10;buf[5]=0;value=buf[0]=='0'?buf+1:buf;}
   else if(type>=2&&type<=3&&code<104){unsigned n=tr_dcs_values[code];buf[0]='D';buf[1]='0'+((n>>6)&7);buf[2]='0'+((n>>3)&7);buf[3]='0'+(n&7);buf[4]=type==2?'N':'I';buf[5]=0;value=buf;}
   else { value=tr_l(en,"O\215\200","ERR"); }
   text(b,2,47,types[type],1);
   }}
   unsigned sc=3;while(sc>1&&text_width(value,sc)>128)sc--;text(b,(128-text_width(value,sc))/2,27,value,sc);
   if(e->stage)for(unsigned y=25;y<44;y++)for(unsigned x=5;x<123;x++)b[y/8][x]^=(uint8_t)(1u<<(y%8));
  }
  idx[0]='1'+e->item;idx[1]='/';idx[2]='8';idx[3]=0;text(b,2,57,idx,1);text(b,25,57,e->stage?"M OK EXIT":"UP/DN M EDIT EXIT",1);return;
 }
 if(v->channel_list){
  const char *name=v->channel_cursor?v->list_name:tr_l(en,"HOB\220\206","NEW");
  const char *title=v->channel_delete?tr_l(en,"\211\202A\207\205T\221?","DELETE?"):v->channel_cursor?tr_l(en,"KAHA\207","EDIT CHANNEL"):tr_l(en,"CO\204\202AT\221","CREATE");
  unsigned ts=2;while(ts>1&&text_width(title,ts)>128)ts--;text(b,(128-text_width(title,ts))/2,11,title,ts);
  unsigned len=strlen(name);text(b,(128-len*12)/2,29,name,3);
  char idx[6];digits(idx,v->channel_cursor,2);idx[2]='/';digits(idx+3,v->user_count,2);text(b,2,57,idx,1);
  text(b,32,57,v->channel_delete?"M YES EXIT NO":v->channel_cursor?"M OPEN * DEL EXIT":"M NEW EXIT",1);return;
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
   else if(!q->enabled)text(b,4,y+1,tr_l(en,"B\220K\207","OFF"),1);
   else if(q->tone_pending&&q->signal)text(b,8,y+1,"C",1);
   else if(j==v->selected)for(unsigned x=6;x<15;x++)pixel(b,x,y+3);
   if((v->tx==(int)j&&v->menu_blink)||v->rx==(int)j)for(unsigned yy=y;yy<y+17;yy++)for(unsigned x=0;x<19;x++)b[yy/8][x]^=(uint8_t)(1u<<(yy%8));
   for(unsigned x=0;x<19;x++)pixel(b,x,y+17);
  }
  if(v->edit){char input[12];unsigned n=v->n>8?8:v->n;digits(input,v->digits,n);input[n]='-';input[n+1]=0;text(b,24,12,v->edit==2?tr_l(en,"\214ACTOTA","FREQ"):tr_l(en,"KAHA\207","CHANNEL"),2);text(b,24,30,input,3);text(b,24,57,"M OK EXIT",1);return;}
  const char *mode=r->mode==TR_DIRECT?"pPh":r->mode==TR_MARINE?"MOP":r->mode==TR_RIVER?"PEh":"ABiA";
  digits(num,r->hz/1000000,3);num[3]='.';digits(num+4,(r->hz%1000000)/10,5);
  char heading[12];strcpy(heading,mode);
  if(r->mode==TR_MEMORY){memcpy(heading,r->name,9);heading[8]=0;}else if(r->mode!=TR_DIRECT&&r->mode!=TR_AVIA){unsigned w=r->channel>999?4:r->channel>99?3:2;unsigned l=strlen(heading);heading[l++]=' ';digits(heading+l,r->channel,w);}
  unsigned sc=4;while(sc>1&&text_width(heading,sc)>108)sc--;
  text(b,20+(108-text_width(heading,sc))/2,9,heading,sc);
  bool duplex=r->tx_hz&&r->tx_hz!=r->hz;
  if(duplex){
   text(b,21,32,"RX",1);text(b,36,30,num,2);
   digits(num,r->tx_hz/1000000,3);num[3]='.';digits(num+4,(r->tx_hz%1000000)/10,5);
   text(b,21,45,"TX",1);text(b,36,43,num,2);
  }else{
   text(b,20,30,num,3);
   text(b,55,47,r->mod==TR_AM||!r->tx_hz?tr_l(en,"TO\207\221KO RX","RX ONLY"):tr_l(en,"C\205M\210\207EKC","SIMPLEX"),1);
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
    else strcpy(css+1,tr_l(en,"B\220K\207","OFF"));
    text(b,k?94:61,57,css,1);
   }
  }
  if(v->station_control)border(b,20,8,108,47,true,v->ants_phase);
  return;
 }
 if(v->menu){
  const char *names[]={tr_l(en,"\215\210","SQL DEFAULT"),tr_l(en,"T\205\210 \215\210","SQL TYPE"),tr_l(en,"\215A\201 \214ACT","FREQ STEP"),tr_l(en,"ABTO TA\206M","AUTO TIME"),tr_l(en,"C\207O\201 TA\206M","SYLLABIC TIME"),tr_l(en,"TA\206MEP TX","TX TIMEOUT"),tr_l(en,"MO\216HOCT\221","TX POWER"),tr_l(en,"KA\207\205\200POBKA","CALIBRATE"),tr_l(en,"KAHA\207\220","CHANNELS"),tr_l(en,"TE\207EMETP\205\224","TELEMETRY"),tr_l(en,"CBETO\202\205O\202","LED"),tr_l(en,"M\205KPO\212OH","MIC GAIN"),tr_l(en,"\202\205C\210\207E\206","DISPLAY"),tr_l(en,"\205H\203 MEH\223","ENGINEER")};
  const char *times[]={tr_l(en,"\211CTAHOBKA","SETTLE"),tr_l(en,"OKHO","WINDOW"),tr_l(en,"\211\202EP\203AH\205E","HANG"),tr_l(en,"H\211\207\221","ZERO TIME"),tr_l(en,"\201\207\211\200\205HA","EVIDENCE")};
  const char *norms[]={tr_l(en,"RSSI \211C","RSSI GAIN"),tr_l(en,"RSSI CM","RSSI OFFSET"),tr_l(en,"\215\211M \211C","NOISE GAIN"),tr_l(en,"\215\211M CM","NOISE OFFSET"),tr_l(en,"C\200O\206 \211C","GLITCH GAIN"),tr_l(en,"C\200O\206 CM","GLITCH OFFSET"),tr_l(en,"PE\214\221 \211C","VOICE GAIN"),tr_l(en,"PE\214\221 CM","VOICE OFFSET")};
  if(v->menu>14)return;
  if(v->engineering_warning){text(b,18,14,tr_l(en,"BH\205MAH\205E","CAUTION"),2);text(b,16,30,tr_l(en,"\205H\203EHEPHOE MEH\223","ENGINEER MENU"),1);text(b,10,40,tr_l(en,"HACTPO\206K\205 \210P\205EMA","RX SETTINGS MAY CHANGE"),1);text(b,8,56,tr_l(en,"M BXO\202 EXIT HA\204A\202","M ENTER  EXIT BACK"),1);return;}
  const char *short_names[]={tr_l(en,"\215\210","SQL DEF"),tr_l(en,"T\205\210 \215\210","SQL TYPE"),tr_l(en,"\215A\201 \214ACT","FREQ STEP"),tr_l(en,"ABTO TA\206M","AUTO TIME"),tr_l(en,"C\207O\201 TA\206M","SYL TIME"),tr_l(en,"TA\206MEP TX","TX TIME"),tr_l(en,"MO\216HOCT\221","TX POWER"),tr_l(en,"KA\207\205\200POBKA","CALIBRATE"),tr_l(en,"KAHA\207\220","CHANNELS"),tr_l(en,"TE\207EMETP\205\224","TELEMETRY"),tr_l(en,"CBETO\202\205O\202","LED"),tr_l(en,"M\205KPO\212OH","MIC GAIN"),tr_l(en,"\202\205C\210\207E\206","DISPLAY"),tr_l(en,"\205H\203 MEH\223","ENGINEER")};
  const char *short_times[]={tr_l(en,"\211CTAHOBKA","SETTLE"),tr_l(en,"OKHO","WINDOW"),tr_l(en,"\211\202EP\203AH\205E","HANG"),tr_l(en,"H\211\207\221","ZERO TIME"),tr_l(en,"\201\207\211\200\205HA","EVIDENCE")};
  const char *short_norms[]={tr_l(en,"RSSI \211C","RSSI GAIN"),tr_l(en,"RSSI CM","RSSI OFF"),tr_l(en,"\215\211M \211C","NOISE GN"),tr_l(en,"\215\211M CM","NOISE OFF"),tr_l(en,"C\200O\206 \211C","GLITCH GN"),tr_l(en,"C\200O\206 CM","GLITCH OF"),tr_l(en,"PE\214\221 \211C","VOICE GN"),tr_l(en,"PE\214\221 CM","VOICE OFF")};
  const char *short_led[]={tr_l(en,"PE\203\205M LED","LED MODE"),tr_l(en,"\205M\210\211\207\221C","LED PULSE"),tr_l(en,"\213\205K\207 LED","LED CYCLE")};
  const char *short_display[]={tr_l(en,"\210O\202CBETKA","SIG LIGHT"),tr_l(en,"BPEM\224","LIGHT TM"),tr_l(en,"\224\204\220K","LANGUAGE")};
  unsigned m=v->menu,sub=v->submenu;
  unsigned total=tr_menu_children(m);
  unsigned count=v->engineering?6:8;
  const uint8_t *order=v->engineering?tr_menu_engineering:tr_menu_root;
  unsigned index=tr_menu_index(m,order,count);
  if(sub&&(sub>total||!(m==4||m==5||m==8||m==10||m==11||m==13)))return;
  for(unsigned y=8;y<64;y++)pixel(b,79,y);
  if(!sub){
   unsigned top=v->menu_top>count-4?count-4:v->menu_top;
   if(index<top)top=index;
   if(index>=top+4u)top=index-3u;
   for(unsigned k=0;k<4;k++){
    unsigned item=order[top+k],y=8+k*14;char no[3];digits(no,top+k+1,2);
    text(b,2,y+4,no,1);text(b,15,y+4,short_names[item-1],1);
    if(item==m&&!v->menu_edit)border(b,0,y,79,14,true,v->ants_phase);
   }
  }else{
   unsigned top=v->submenu_top,max=total>3?total-3:0;
   if(top>max)top=max;
   if(sub-1u<top)top=sub-1u;
   if(sub-1u>=top+3u)top=sub-3u;
   char no[3];digits(no,index+1,2);text(b,2,10,no,1);text(b,15,10,short_names[m-1],1);
   for(unsigned x=5;x<76;x++)pixel(b,x,18);
   for(unsigned k=0;k<3&&top+k<total;k++){
    unsigned item=top+k+1,y=22+k*14;
    const char *label=m==8?short_norms[item-1]:m==11?short_led[item-1]:m==13?short_display[item-1]:m==10?(item==1?tr_l(en,"PE\203\205M","DIAG MODE"):tr_l(en,"CKOPOCT\221","BAUD RATE")):short_times[item-1];
    char index[2]={(char)('0'+item),0};
    text(b,7,y+4,index,1);char clipped[13];unsigned ll=strlen(label);if(ll>12)ll=12;memcpy(clipped,label,ll);clipped[ll]=0;text(b,17,y+4,clipped,1);
    if(item==sub&&!v->menu_edit)border(b,5,y,74,14,true,v->ants_phase);
   }
  }
  const char *name=names[m-1],*value=0;char buf[16];int32_t n=0;unsigned width=1;
  bool timing=m==4||m==5,syl=m==5;
  if(sub && timing){name=times[sub-1];unsigned values[]={syl?v->syl_settle_ms:v->settle_ms,syl?v->syl_window_ms:v->window_ms,syl?v->syl_hang_ms:v->auto_hang_ms,syl?v->syl_zero_s:v->auto_zero_s,syl?v->syl_evidence:v->evidence};n=values[sub-1];width=4;}
  else if(sub&&m==8){name=norms[(sub-1)];n=(sub-1)%2?v->norm_offset[(sub-1)/2]:v->norm_gain[(sub-1)/2];width=4;}
  else if(m==11&&sub){name=short_led[sub-1];n=sub==1?v->led_mode:sub==2?v->led_pulse:v->led_cycle;}
  else if(m==13&&sub){name=short_display[sub-1];n=sub==1?v->signal_light:sub==2?v->light_time:v->language;}
  else if(m==10&&sub){name=sub==1?tr_l(en,"PE\203\205M","DIAG MODE"):tr_l(en,"CKOPOCT\221","BAUD RATE");n=sub==1?v->diag_mode:v->baud_index;}
  else if(m==12)n=v->mic_level;
  else if(timing||m>=8)value=tr_l(en,"BXO\202","OPEN");
  else if(m==1)n=v->sql_default;
  else if(m==2)n=v->syl;
  else if(m==3){static const uint32_t steps[]={2500,5000,6250,10000,12500,25000,50000,100000};while(n<7&&steps[n]!=v->step_hz)n++;width=6;}
  else if(m==6){n=v->tot_s;width=3;}
  else if(m==7)n=v->default_power;
  if(v->menu_edit)n=v->menu_value;
  if(m==11&&sub){const char *modes[]={tr_l(en,"B\220K\207","OFF"),tr_l(en,"HOPMA","NORMAL"),tr_l(en,"KO\202","CODE")};if(sub==1)value=modes[n>=0&&n<3?n:0];}
  else if(m==13&&sub==1)value=n?tr_l(en,"BK\207","ON"):tr_l(en,"B\220K\207","OFF");
  else if(m==13&&sub==3)value=n?"EN":"RU";
  else if(m==10&&sub){if(sub==1){const char *modes[]={tr_l(en,"B\220K\207","OFF"),tr_l(en,"CTAP\220\206","LEGACY"),tr_l(en,"OKHA","WINDOWS"),tr_l(en,"TA\206M\205H\201","TIMING")};value=modes[(unsigned)n<4u?(unsigned)n:0u];}else n=tr_uart_baud((unsigned)n);}
  if(!sub&&m==2)value=n?tr_l(en,"C\207O\201","SYLLABIC"):tr_l(en,"ABTO","AUTO");
  if(!sub&&m==7)value=n==2?tr_l(en,"B\220C","HIGH"):n==1?tr_l(en,"CPE\202","MID"):tr_l(en,"H\205\204","LOW");
  if(!sub&&m==3){static const uint32_t steps[]={2500,5000,6250,10000,12500,25000,50000,100000};n=steps[n>=0&&n<8?n:0];}
  if(!value){unsigned neg=n<0;unsigned mag=neg?-n:n;
   width=1;for(unsigned z=mag;z>=10;z/=10)width++;if(neg)buf[0]='-';digits(buf+neg,mag,width);value=buf;}

  /* Right field x=80..127; 48 drawable columns after divider. */
  unsigned nw=text_width(name,1);
  if(nw<=48)text(b,80+(48-nw)/2,12,name,1);
  else {char head[10];memcpy(head,name,9);head[9]=0;text(b,81,12,head,1);}
  unsigned sc=3;while(sc>1&&text_width(value,sc)>46)sc--;
  unsigned vw=text_width(value,sc);
  if(vw<=48)text(b,80+(48-vw)/2,29,value,sc);
  else{char short_value[10];memcpy(short_value,value,9);short_value[9]=0;text(b,81,29,short_value,1);}
  if(v->menu_edit)border(b,80,23,48,26,true,v->ants_phase);
  const char *unit=0;
  if(sub&&timing&&sub<5)unit=sub==4?tr_l(en,"C","S"):tr_l(en,"MC","MS");
  else if(m==11&&sub==2)unit=tr_l(en,"MC","MS");
  else if(m==13&&sub==2)unit=tr_l(en,"C","S");
  else if(!sub&&m==3)unit=tr_l(en,"\201\213","HZ");
  else if(!sub&&m==6)unit=tr_l(en,"C","S");
  if(unit)text(b,80+(48-text_width(unit,1))/2,49,unit,1);
  text(b,82,57,v->menu_edit?"M OK":tr_l(en,"M B\220\200OP","M SELECT"),1);
  return;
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
 if(tx)text(b,87,y+10,"TX",1);else if(rx){text(b,87,y+10,"RX",1);}else {if(!r->enabled)text(b,87,y+2,tr_l(en,"B\220K\207","OFF"),1);if(!r->signal&&r->age>=0&&r->age<60){char age[]="RX 00m";age[3]=(char)('0'+r->age/10);age[4]=(char)('0'+r->age%10);text(b,85,y+10,age,1);}}
 if(v->edit&&v->selected==i&&(v->edit==2||r->mode==TR_MEMORY)){
  for(unsigned yy=y+1;yy<y+17;yy++)for(unsigned x=1;x<127;x++)b[yy/8][x]&=(uint8_t)~(1u<<(yy%8));
  text(b,3,y+2,v->edit==2?tr_l(en,"\214ACTOTA","FREQ"):tr_l(en,"KAH","CH"),1);
  unsigned n=v->n>8?8:v->n;digits(num,v->digits,n);num[n]='-';num[n+1]=0;text(b,3,y+7,num,2);text(b,85,y+2,"M OK",1);text(b,85,y+10,"EXIT",1);
 }
 if(v->selected==i)border(b,0,y,128,18,v->station_control,v->ants_phase);
 if((tx&&v->menu_blink)||rx)for(unsigned yy=y;yy<y+18;yy++)for(unsigned x=0;x<128;x++)b[yy/8][x]^=(uint8_t)(1u<<(yy%8));
 }
}
void tr_display(uint8_t b[8][128],const TrDisplayView *v){uint8_t *pages[8];for(unsigned i=0;i<8;i++)pages[i]=b[i];render(pages,v);}
void tr_display_split(uint8_t status[128],uint8_t frame[7][128],const TrDisplayView *v){uint8_t *pages[8]={status};for(unsigned i=1;i<8;i++)pages[i]=frame[i-1];render(pages,v);}
void tr_display_view(TrDisplayView *v,const TrState *s,const TrSquelch q[3],uint32_t now,int rx,int tx,unsigned battery){
 memset(v,0,sizeof *v);v->language=s->language;v->diag_mode=s->diag_mode;v->mic_level=s->mic_level;v->led_mode=s->led_mode;v->light_time=s->light_time;v->led_pulse=s->led_pulse;v->led_cycle=s->led_cycle;v->signal_light=s->signal_light;v->baud_index=s->baud_index;v->selected=s->selected;v->sql_default=s->sql_level;v->auto_zero_s=s->auto_zero_s;v->syl_zero_s=s->syl_zero_s;v->syl=s->syl;v->power=s->power;v->rx=rx;v->tx=tx;v->battery=battery>4?4:battery;
 for(unsigned i=0;i<3;i++){const TrSlot *a=&s->slot[i];TrDisplayRow *r=&v->row[i];r->mode=a->mode;r->mod=tr_mod(a);if(a->mode==TR_MEMORY){memcpy(r->name,a->user.name,9);r->rx_type=a->user.rx_type;r->rx_code=a->user.rx_code;r->tx_type=a->user.tx_type;r->tx_code=a->user.tx_code;r->roger=a->user.roger;}r->channel=a->mode<3&&a->channel[a->mode]<s->plans[a->mode].count?s->plans[a->mode].entries[a->channel[a->mode]].number:0;r->hz=a->profile[a->mode].rx_hz;r->tx_hz=a->profile[a->mode].tx_hz;r->sql_level=a->sql;r->enabled=a->rx_enabled;r->age=tr_sq_age(&q[i],now);r->signal=q[i].signal&&now-q[i].last_signal_ms<3000u;r->strength=q[i].strength;}
}
