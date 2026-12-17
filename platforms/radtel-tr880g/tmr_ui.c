#include "tmr_ui.h"
#include "diagnostics/bsp_panel.h"
#include <stdio.h>
#include <string.h>
typedef struct {char line1[24],line2[20];uint16_t fg,bg;uint8_t strength,kind;} Ui;
_Static_assert(sizeof(Ui)<=LCDQ_MODEL,"native zone model");
static void pixel(uint8_t *out,unsigned i,uint16_t c){out[2*i]=c>>8;out[2*i+1]=(uint8_t)c;}
static void text(uint8_t *out,lcdq_rect r,unsigned y,unsigned x,unsigned top,unsigned scale,const char *s,uint16_t color){
 if(y<top||y>=top+7*scale)return;
 for(unsigned i=0;s[i]&&i<24;i++){
  unsigned bits=bsp_panel_glyph(s[i],(y-top)/scale);
  for(unsigned k=0;k<5;k++)if(bits&(16u>>k))for(unsigned j=0;j<scale;j++){
   unsigned xx=x+i*6*scale+k*scale+j;if(xx>=r.x&&xx<r.x+r.w)pixel(out,xx-r.x,color);
  }
 }
}
static void render(void *ctx,unsigned id,const uint8_t *data,lcdq_rect r,unsigned y,uint8_t *out){
 (void)ctx;
 if(!id){memset(out,0,r.w*2u);return;}
 if(id>=8&&id<=23){ /* core menu pages, compatibility view only */
  unsigned row=((y-56u)%16u)/2u;
  unsigned half=(id-8u)%2u;
  for(unsigned i=0;i<r.w;i++){unsigned x=r.x+i-(24u+half*96u);pixel(out,i,(data[x*2u/3u]&(1u<<row))?0xffff:0x10c4);}
  return;
 }
 Ui m;memcpy(&m,data,sizeof m);
 for(unsigned i=0;i<r.w;i++)pixel(out,i,m.bg);
 unsigned top=id==1?0:id>=2&&id<=4?24+68*(id-2):id==5?228:276;
 text(out,r,y,6,top+4,m.kind==1?3:2,m.line1,m.fg);
 text(out,r,y,6,top+(m.kind==1?32:22),2,m.line2,m.fg);
 if(m.kind==1&&y>=top+54&&y<top+62)for(unsigned i=0;i<r.w;i++){unsigned x=r.x+i;if(x>=6&&x<234)pixel(out,i,x<6u+228u*m.strength/100u?0x07e0:0x39e7);}
}
static int submit(unsigned id,lcdq_rect r,Ui *m){return bsp_panel_zone(id,r,m,sizeof *m);}
int rt_tmr_ui_update(RtTmrUi *u,const TrDisplayView *v,bool fault){
 bool menu=v->menu||v->channel_open||v->channel_list||v->edit||v->diagnostic||v->station_control;
 int scene=menu?2:1;
 if(u->scene!=scene){
  int e=bsp_panel_scene(render,0);if(e)return e<0?e:0;
  u->scene=scene;
  if(bsp_panel_zone(0,(lcdq_rect){0,0,240,320},0,0))return -1;
 }
 Ui m={0};m.fg=0xffff;m.bg=0x10c4;
 snprintf(m.line1,sizeof m.line1,"TMR %s %s",v->syl?"SYL":"AUTO",v->locked?"LOCK":"");
 if(submit(1,(lcdq_rect){0,0,240,24},&m))return -1;
 if(menu){
  uint8_t frame[8][128];tr_display(frame,v);
  for(unsigned i=0;i<8;i++)for(unsigned j=0;j<2;j++)
   if(bsp_panel_zone(8+i*2+j,(lcdq_rect){(uint16_t)(24+j*96),(uint16_t)(56+i*16),96,16},frame[i]+j*64,64))return -1;
 }else for(unsigned i=0;i<3;i++){
  const TrDisplayRow *a=&v->row[i];memset(&m,0,sizeof m);m.kind=1;m.bg=i==v->selected?0x2148:0x10c4;
  m.fg=!a->enabled?0x8410:v->rx==(int)i?0x07e0:0xffff;m.strength=a->enabled?a->strength:0;
  snprintf(m.line1,sizeof m.line1,"%c %lu.%05lu",(char)('A'+i),(unsigned long)(a->hz/1000000u),(unsigned long)((a->hz%1000000u)/10u));
  const char *name=a->mode==TR_MARINE?"MAR":a->mode==TR_RIVER?"RIV":a->mode==TR_AVIA?"AIR":a->mode==TR_MEMORY?a->name:"VFO";
  snprintf(m.line2,sizeof m.line2,"%.5s %u %s S%u",name,(unsigned)a->channel,a->mod==TR_AM?"AM":a->mod==TR_FMW?"WFM":"FM",(unsigned)a->sql_level);
  if(submit(i+2,(lcdq_rect){0,(uint16_t)(24+i*68),240,68},&m))return -1;
 }
 memset(&m,0,sizeof m);m.bg=0x0010;m.fg=fault?0xf800:0xffff;
 snprintf(m.line1,sizeof m.line1,"%s",fault?"RF ERROR":"RX BENCH TX OFF");
 snprintf(m.line2,sizeof m.line2,"%s",menu?"M OK EXIT BACK":"RAM SETTINGS");
 return submit(5,(lcdq_rect){0,228,240,48},&m);
}
