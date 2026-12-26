#include "display.h"
#include "menu.h"
#include "fonts.h"
#include "locale.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {char text[40];unsigned x,y,w,h,scale,line;bool erased;} Cell;
static Cell cells[80];
static unsigned count,frames,known,errors,seen,self_errors;
static bool selftest;
static const char *screen;
static TrDisplayView state;
static const char *profile=TR_FEATURE_TELEMETRY?"V3-W83":"V1-no-TM";
static unsigned lo(unsigned a,unsigned b){return a<b?a:b;}
static unsigned hi(unsigned a,unsigned b){return a>b?a:b;}
static void quote(const char *s){
 putchar('"');for(;*s;s++){unsigned c=(unsigned char)*s;if(c=='"'||c=='\\')printf("\\%c",c);else if(c<32||c>=127)printf("\\u%04x",c);else putchar((int)c);}putchar('"');
}
static void element(const Cell *c){
 printf("{\"text\":");quote(c->text);printf(",\"rect\":[%u,%u,%u,%u],\"font\":%u,\"source\":\"triple/display.c:%u\"}",c->x,c->y,c->w,c->h,c->scale,c->line);
}
static void report(const char *kind,const Cell *a,const Cell *b,unsigned ch,unsigned x,unsigned y,unsigned w,unsigned h){
 unsigned id=0;const char *fix="Separate the fields without losing mandatory information.";
 if(!strcmp(kind,"CLIP")&&!strcmp(screen,"detail/input")&&a->x==24&&a->y==30&&a->w==105){id=1;fix="Move input left one pixel or use smaller font.";}
 if(!strcmp(kind,"OVERLAP")&&!strcmp(screen,"detail/off")&&b&&a->x==1&&b->x==4&&a->w==4&&!strcmp(b->text,"OFF")){id=2;fix="Move OFF from x4 to x5.";}
 if(!strcmp(kind,"GLYPH")&&ch=='z'&&!strcmp(a->text,"MHz")){id=4;fix="Use MHZ or add lowercase z glyph.";}
 if(!strcmp(kind,"GLYPH")&&ch=='%'&&!strcmp(a->text,"%")){id=8;fix="Add percent glyph or use PCT.";}
 if(selftest)self_errors++;else if(id){known++;seen|=id;}else errors++;
 printf("LCD %s %s: %s, %s",selftest?"SELFTEST":id?"XFAIL":"FAIL",kind,profile,screen);
 printf(" | '%s' x%u..%u y%u..%u",a->text,a->x,a->x+a->w-1,a->y,a->y+a->h-1);
 if(b)printf(" vs '%s' x%u..%u y%u..%u",b->text,b->x,b->x+b->w-1,b->y,b->y+b->h-1);
 printf(" | %s\n",fix);
 printf("LCD_AUDIT {\"status\":\"%s\",\"kind\":\"%s\",\"id\":%u,\"platform\":\"%s\",\"screen\":",selftest?"SELFTEST":id?"XFAIL":"FAIL",kind,id,profile);quote(screen);
 printf(",\"state\":{\"language\":%u,\"phase\":%u,\"menu\":%u,\"submenu\":%u,\"selected\":%u,\"rx\":%d,\"tx\":%d,\"edit\":%u,\"digits\":%u,\"field\":%u,\"stage\":%u,\"pos\":%u},\"a\":",state.language,state.ants_phase,state.menu,state.submenu,state.selected,state.rx,state.tx,state.edit,state.n,state.channel_editor.item,state.channel_editor.stage,state.channel_editor.pos);element(a);
 if(b){printf(",\"b\":");element(b);}
 printf(",\"region\":[%u,%u,%u,%u],\"glyph\":%u,\"suggestion\":",x,y,w,h,ch);quote(fix);puts("}");
}
void tr_audit_clear(unsigned x,unsigned y,unsigned w,unsigned h){
 for(unsigned i=0;i<count;i++){Cell *c=&cells[i];if(c->x>=x&&c->y>=y&&c->x+c->w<=x+w&&c->y+c->h<=y+h)c->erased=true;}
}
void tr_audit_text(const char *s,unsigned x,unsigned y,unsigned w,unsigned h,unsigned scale,unsigned line){
 assert(count<sizeof cells/sizeof cells[0]);Cell *c=&cells[count++];
 *c=(Cell){.x=x,.y=y,.w=w,.h=h,.scale=scale,.line=line};snprintf(c->text,sizeof c->text,"%s",s);
}
static void finish(void){
 for(unsigned i=0;i<count;i++){
  Cell *a=&cells[i];if(a->erased)continue;
  if(a->x+a->w>128||a->y+a->h>64)report("CLIP",a,NULL,0,a->x,a->y,a->w,a->h);
  unsigned pitch=a->scale==1?5:4*a->scale;
  for(unsigned k=0;a->text[k];k++){
   unsigned ch=(unsigned char)a->text[k];
   if(ch>=128?(ch-128>=sizeof tr_cyrillic/sizeof tr_cyrillic[0]||a->scale>2):!strchr(tr_font_chars,(int)ch))
    report("GLYPH",a,NULL,ch,a->x+k*pitch,a->y,pitch,a->h);
  }
  for(unsigned j=i+1;j<count;j++){
   Cell *b=&cells[j];if(b->erased)continue;
   unsigned x=hi(a->x,b->x),y=hi(a->y,b->y),r=lo(a->x+a->w,b->x+b->w),bot=lo(a->y+a->h,b->y+b->h);
   if(x<r&&y<bot)report("OVERLAP",a,b,0,x,y,r-x,bot-y);
  }
 }
}
static void check(const char *name,TrDisplayView *v){
 uint8_t frame[8][128];screen=name;state=*v;count=0;frames++;tr_display(frame,v);finish();
}
static TrDisplayView sample(unsigned lang,unsigned phase){
 TrDisplayView v={.selected=1,.rx=0,.tx=-1,.battery=4,.power=TR_HIGH,.default_power=TR_HIGH,.sql_default=9,.mic_level=4,.settle_ms=10,.window_ms=10,.auto_hang_ms=250,.auto_zero_s=5,.evidence=10,.syl_settle_ms=10,.syl_window_ms=10,.syl_hang_ms=250,.syl_zero_s=5,.syl_evidence=10,.tot_s=180,.step_hz=100000,.baud_index=6,.led_mode=2,.led_pulse=120,.led_cycle=12,.light_time=120,.diag_mode=TR_DIAG_WINDOWS};
 v.language=(uint8_t)lang;v.ants_phase=(uint8_t)phase;v.sql_cal=tr_sql_cal_default();for(unsigned i=0;i<3;i++)v.rssi_cal[i]=tr_rssi_default();
 v.row[0]=(TrDisplayRow){.mode=TR_DIRECT,.hz=336150000,.tx_hz=336150000,.enabled=true,.sql_level=9,.age=-1,.strength=100};
 v.row[1]=(TrDisplayRow){.mode=TR_MEMORY,.mod=TR_FMW,.name="REPEATER",.hz=145625000,.tx_hz=145025000,.enabled=true,.sql_level=9,.age=59,.signal=true,.tone_pending=true,.strength=100,.rx_type=1,.rx_code=49,.tx_type=3,.tx_code=103,.received_type=3,.received_code=103,.dbm=-129,.dbm_valid=true};
 v.row[2]=(TrDisplayRow){.mode=TR_RIVER,.channel=33,.enabled=true,.sql_level=9,.age=59,.strength=100};return v;
}
int main(int argc,char **argv){
 bool strict=argc==2&&!strcmp(argv[1],"--strict");
 selftest=true;screen="injected";count=0;tr_audit_text("ABC",0,0,14,6,1,1);tr_audit_text("X",5,0,4,6,1,2);finish();assert(self_errors==1);
 count=0;tr_audit_text("X",127,63,4,6,1,3);finish();assert(self_errors==2);
 count=0;tr_audit_text("%",0,0,4,6,1,4);finish();assert(self_errors==3);
 count=0;tr_audit_text("OLD",0,0,14,6,1,5);tr_audit_clear(0,0,14,6);tr_audit_text("NEW",0,0,14,6,1,6);finish();assert(self_errors==3);selftest=false;
 for(unsigned lang=0;lang<2;lang++)for(unsigned phase=0;phase<8;phase++){
  TrDisplayView v=sample(lang,phase);check("main/rx",&v);v.rx=-1;check("main/idle",&v);v.tx=0;check("main/tx",&v);
  v=sample(lang,phase);v.diagnostic=true;v.rx=1;check("detail/duplex",&v);v.row[1].tx_hz=v.row[1].hz;check("detail/simplex",&v);
  v.row[0].enabled=false;check("detail/off",&v);v.row[0].enabled=true;
  for(unsigned n=1;n<=8;n++){v.edit=2;v.n=(uint8_t)n;v.digits=12345678;check("detail/input",&v);}
  v=sample(lang,phase);v.rx=-1;
  for(unsigned i=0;i<TR_MENU_ROOT_COUNT;i++){
   v.menu=tr_menu_root[i];v.submenu=0;check("menu/root",&v);
   if(v.menu==TR_MENU_SQL)for(unsigned sub=1;sub<=tr_menu_children(v.menu);sub++){v.submenu=(uint8_t)sub;check("menu/sub",&v);}
  }
  v.engineering=true;
  for(unsigned i=0;i<sizeof tr_menu_engineering/sizeof tr_menu_engineering[0];i++){
   v.menu=tr_menu_engineering[i];v.submenu=0;check("menu/engineering",&v);
   if(v.menu==TR_MENU_AUTO||v.menu==TR_MENU_SYL||v.menu==TR_MENU_CAL)for(unsigned sub=1;sub<=tr_menu_children(v.menu);sub++){v.submenu=(uint8_t)sub;check("menu/sub",&v);}
  }
  v=sample(lang,phase);v.channel_open=true;tr_ce_begin(&v.channel_editor,145625000,TR_FMW);memcpy(v.channel_editor.draft.name,"REPEATER",9);v.channel_editor.draft.tx_hz=145025000;
  for(unsigned field=0;field<8;field++){TrChannelEditor *e=&v.channel_editor;e->item=(uint8_t)field;e->stage=0;check("editor",&v);tr_ce_open(e);if(field<3)for(unsigned pos=0;pos<8;pos++){e->pos=(uint8_t)pos;check("editor",&v);}else check("editor",&v);}
 }
 printf("LCD_AUDIT_SUMMARY {\"platform\":\"%s\",\"frames\":%u,\"known\":%u,\"new\":%u,\"known_mask\":%u}\n",profile,frames,known,errors,seen);
 return errors||(strict&&known)?1:0;
}

