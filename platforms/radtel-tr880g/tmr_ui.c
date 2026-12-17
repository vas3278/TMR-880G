#include "tmr_ui.h"
#include "diagnostics/bsp_panel.h"
#include <stdio.h>
#include <string.h>
typedef struct {char line1[24],line2[24];uint16_t fg,bg,top;uint8_t strength,kind;} Ui;
_Static_assert(sizeof(Ui)<=LCDQ_MODEL,"native zone model");
static void pixel(uint8_t *out,unsigned i,uint16_t c){out[2*i]=c>>8;out[2*i+1]=(uint8_t)c;}
static void text(uint8_t *out,lcdq_rect r,unsigned y,unsigned x,unsigned top,unsigned scale,const char *s,uint16_t color){
 if(y<top||y>=top+7*scale)return;
 for(unsigned i=0;i<24&&s[i];i++){
  unsigned bits=bsp_panel_glyph(s[i],(y-top)/scale);
  for(unsigned k=0;k<5;k++)if(bits&(16u>>k))for(unsigned j=0;j<scale;j++){
   unsigned xx=x+i*6*scale+k*scale+j;if(xx>=r.x&&xx<r.x+r.w)pixel(out,xx-r.x,color);
  }
 }
}
static void render(void *ctx,unsigned id,const uint8_t *data,lcdq_rect r,unsigned y,uint8_t *out){
 (void)ctx;
 if(!id){memset(out,0,r.w*2u);return;}
 if(id==25){
  uint16_t bg=data[0]?0xf800:0x10c4;
  for(unsigned i=0;i<r.w;i++)pixel(out,i,bg);
  text(out,r,y,r.x+8,2,1,data[0]?"TX":"RX",0xffff);return;
 }
 if(id>=8&&id<=23){ /* core menu pages, compatibility view only */
  unsigned row=((y-56u)%16u)/2u,half=(id-8u)%2u;
  for(unsigned i=0;i<r.w;i++){unsigned x=r.x+i-(24u+half*96u);pixel(out,i,(data[x*2u/3u]&(1u<<row))?0xffff:0x10c4);}
  return;
 }
 Ui m;memcpy(&m,data,sizeof m);
 for(unsigned i=0;i<r.w;i++)pixel(out,i,m.bg);
 unsigned x=r.x+4,top=m.top,scale=m.kind==1||m.kind==3?3:m.kind==2?1:2;
 text(out,r,y,x,top+4,scale,m.line1,m.fg);
 text(out,r,y,x,top+(m.kind==1||m.kind==3?32:m.kind==2?20:22),m.kind==2?1:2,m.line2,m.fg);
 if((m.kind==1||m.kind==2)&&y>=top+54&&y<top+62)for(unsigned i=0;i<r.w;i++)
  if(i>=4&&i<r.w-4u)pixel(out,i,i<4u+(r.w-8u)*m.strength/100u?0x07e0:0x39e7);
}
static int submit(unsigned id,lcdq_rect r,Ui *m){m->top=r.y;return bsp_panel_zone(id,r,m,sizeof *m);}
static const char *name(const TrDisplayRow *a){return a->mode==TR_MARINE?"MAR":a->mode==TR_RIVER?"RIV":a->mode==TR_AVIA?"AIR":a->mode==TR_MEMORY?a->name:"VFO";}
static const char *mod(const TrDisplayRow *a){return a->mod==TR_AM?"AM":a->mod==TR_FMW?"WFM":"FM";}
static void freq(char s[24],uint32_t hz){snprintf(s,24,"%03lu.%05lu",(unsigned long)(hz/1000000u),(unsigned long)((hz%1000000u)/10u));}
int rt_tmr_ui_tx_status(RtTmrUi *u,bool active){
 if(!u->scene||(u->tx_known&&u->tx_active==active))return 0;
 uint8_t state=active?1:0;
 if(bsp_panel_zone(25,(lcdq_rect){184,0,56,12},&state,1))return -1;
 bsp_panel_priority(25);u->tx_known=true;u->tx_active=active;return 0;
}
int rt_tmr_ui_update(RtTmrUi *u,const TrDisplayView *v,bool fault,bool tx_available){
 bool menu=v->menu||v->channel_open||v->channel_list||v->edit;
 bool detail=!menu&&(v->diagnostic||v->station_control);
 int scene=menu?2:detail?3:1;
 if(u->scene!=scene){
  int e=bsp_panel_scene(render,0);if(e)return e<0?e:0;
  u->scene=scene;u->tx_known=false;
  if(bsp_panel_zone(0,(lcdq_rect){0,0,240,320},0,0))return -1;
 }
 Ui m={0};m.fg=0xffff;m.bg=0x10c4;
 unsigned count=0;for(unsigned i=0;i<3;i++)count+=v->row[i].enabled?1u:0u;
 snprintf(m.line1,sizeof m.line1,"%u/3 %s %s",count%4u,v->syl?"SYL":"AUTO",v->locked?"LOCK":v->power==TR_HIGH?"HIGH":v->power==TR_MID?"MID":"LOW");
 if(submit(1,(lcdq_rect){0,0,184,24},&m))return -1;
 if(!u->tx_known&&rt_tmr_ui_tx_status(u,v->tx>=0))return -1;
 if(menu){
  uint8_t frame[8][128];tr_display(frame,v);
  for(unsigned i=0;i<8;i++)for(unsigned j=0;j<2;j++)
   if(bsp_panel_zone(8+i*2+j,(lcdq_rect){(uint16_t)(24+j*96),(uint16_t)(56+i*16),96,16},frame[i]+j*64,64))return -1;
 }else{
  for(unsigned i=0;i<3;i++){
   const TrDisplayRow *a=&v->row[i];memset(&m,0,sizeof m);m.kind=detail?2:1;m.bg=i==v->selected?0x2148:0x10c4;
   m.fg=v->tx==(int)i?0xf800:!a->enabled?0x8410:v->rx==(int)i?0x07e0:0xffff;m.strength=a->enabled&&v->tx!=(int)i?a->strength:0;
   if(detail){
    snprintf(m.line1,sizeof m.line1,"%c %.3s",(char)('A'+i),name(a));
    snprintf(m.line2,sizeof m.line2,"%u %s",(unsigned)a->channel,v->tx==(int)i?"TX":!a->enabled?"OFF":v->rx==(int)i?"RX":"");
   }else{
    snprintf(m.line1,sizeof m.line1,"%c %lu.%05lu",(char)('A'+i),(unsigned long)((v->tx==(int)i?a->tx_hz:a->hz)/1000000u),(unsigned long)(((v->tx==(int)i?a->tx_hz:a->hz)%1000000u)/10u));
    char state[6]="";if(v->tx==(int)i)strcpy(state,"TX");else if(!a->enabled)strcpy(state,"OFF");else if(v->rx==(int)i)strcpy(state,"RX");else if(a->age>=0&&a->age<3600)snprintf(state,sizeof state,"%um",(unsigned)a->age/60u);
    snprintf(m.line2,sizeof m.line2,"%.4s %u %.3s S%u %.3s",name(a),(unsigned)a->channel%10000u,mod(a),(unsigned)a->sql_level%10u,state);
   }
   if(submit(i+2,(lcdq_rect){0,(uint16_t)(24+i*68),(uint16_t)(detail?60:240),68},&m))return -1;
  }
  if(detail){
   unsigned selected=v->tx>=0&&v->tx<3?(unsigned)v->tx:v->selected<3?v->selected:0;
   const TrDisplayRow *a=&v->row[selected];
   memset(&m,0,sizeof m);m.fg=0xffff;m.bg=0x10c4;
   snprintf(m.line1,sizeof m.line1,"%.8s %u",name(a),(unsigned)a->channel);
   snprintf(m.line2,sizeof m.line2,"%s S%u",mod(a),(unsigned)a->sql_level);
   if(submit(6,(lcdq_rect){60,24,180,48},&m))return -1;
   m.kind=3;freq(m.line1,a->hz);strcpy(m.line2,"RX");
   if(submit(7,(lcdq_rect){60,72,180,68},&m))return -1;
   if(a->tx_hz&&a->tx_hz!=a->hz){freq(m.line1,a->tx_hz);strcpy(m.line2,v->tx==(int)selected?"TX ACTIVE":tx_available?"TX":"TX LOCK");if(v->tx==(int)selected)m.fg=0xf800;}
   else{strcpy(m.line1,a->mod==TR_AM||!a->tx_hz?"RX ONLY":"SIMPLEX");m.line2[0]=0;}
   if(submit(24,(lcdq_rect){60,140,180,88},&m))return -1;
  }
 }
 memset(&m,0,sizeof m);m.bg=0x0010;m.fg=fault?0xf800:0xffff;
 snprintf(m.line1,sizeof m.line1,"%s",fault?"RF ERROR":v->tx>=0?"TX ACTIVE":tx_available?"TMR RX TX":"TX UNAVAILABLE");
 snprintf(m.line2,sizeof m.line2,"%s",menu?"M OK EXIT BACK":"RAM SETTINGS");
 return submit(5,(lcdq_rect){0,228,240,48},&m);
}
