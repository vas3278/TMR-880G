#include "ui_native.h"
#include <stdio.h>
#include <math.h>
#define PI 3.14159265358979323846
#define WHITE 0xffffu
#define BG 0x10c4u
#define GRID 0x39e7u
static uint16_t color(unsigned f){return f&1?0xf986:f&2?0xfe00:f&4?0x5dff:f&8?0x47e8:0x9cf3;}
static void text(const RtUiCanvas*c,int x,int y,int w,int h,const char*s,uint16_t col,unsigned font){c->text(c->ctx,x,y,w,h,s,col,font);}
static void arrow(const RtUiCanvas*c,int x,int y,float deg,int len,uint16_t col){
 float a=deg*PI/180;int dx=(int)lroundf(sinf(a)*len/2),dy=(int)lroundf(-cosf(a)*len/2);
 c->line(c->ctx,x-dx,y-dy,x+dx,y+dy,col);
 for(int k=-1;k<=1;k+=2){float h=a+k*.55f;c->line(c->ctx,x+dx,y+dy,x+dx-(int)lroundf(sinf(h)*len*.42f),y+dy+(int)lroundf(cosf(h)*len*.42f),col);}
}
static void row(const RtUiCanvas*c,const RtAisStore*s,const RtAisView*v,unsigned ix,int y){
 c->rect(c->ctx,4,y,232,44,BG);
 if(ix>=v->count)return;
 const RtAisRow*r=&v->rows[ix];const RtAisRecord*a=&s->records[r->slot];uint16_t col=color(r->flags);
 char b[32];snprintf(b,sizeof b,"%09lu",(unsigned long)r->mmsi);text(c,8,y+2,184,18,a->name[0]?a->name:b,WHITE,18);
 const char*tag=r->flags&1?(r->mmsi/1000000==970?"SART":r->mmsi/1000000==972?"MOB":"EPIRB"):r->flags&2?"XING":r->flags&4?"CPA":r->flags&8?"NEAR":"";
 text(c,8,y+24,39,12,tag,col,12);
 b[0]=0;
 if(r->flags&1){unsigned long sec=r->first_age_ms/1000;snprintf(b,sizeof b,"%lum%02lus",sec/60,sec%60);}
 else if(r->flags&2)snprintf(b,sizeof b,"%.0fmin",(double)r->xing_min);
 else if(r->flags&4)snprintf(b,sizeof b,"%.0fm",(double)r->cpa_m);
 text(c,49,y+24,50,12,b,WHITE,12);
 if(r->sog_valid)snprintf(b,sizeof b,"%u.%ukn",r->sog_ckn/100,(r->sog_ckn%100)/10);else snprintf(b,sizeof b,"--.-kn");
 text(c,101,y+24,44,12,b,WHITE,12);
 if(r->distance_m==UINT32_MAX)snprintf(b,sizeof b,"--");
 else if(r->distance_m<1000)snprintf(b,sizeof b,"%lum",(unsigned long)r->distance_m);
 else snprintf(b,sizeof b,"%.1fNM",r->distance_m/1852.0);
 text(c,147,y+24,49,12,b,WHITE,12);
 if(r->stale)text(c,200,y+2,32,12,"OLD",col,10);
 if(r->bearing_valid){const RtFix*f=&s->own;float brg=r->bearing_cdeg/100.f;if(v->own_motion&&f->sog_ckn>=100&&f->cog_cdeg<36000)brg-=f->cog_cdeg/100.f;arrow(c,216,y+26,brg,r->stale?18:26,col);}
}
void rt_ui_footer(const RtUiCanvas*c,const RtAisStore*s,const RtAisView*v){for(unsigned i=0;i<2;i++)row(c,s,v,v->top[i],228+46*(int)i);}
void rt_ui_list(const RtUiCanvas*c,const RtAisStore*s,const RtAisView*v,unsigned first){for(unsigned i=0;i<6;i++){unsigned j=first+i;row(c,s,v,j<v->count?v->order[j]:255,42+46*(int)i);}}
static void point(float x,float y,float a,float scale,int*px,int*py){float e=x*cosf(a)-y*sinf(a),n=x*sinf(a)+y*cosf(a);*px=148+(int)lroundf(e*scale);*py=132-(int)lroundf(n*scale);}
static void track(const RtUiCanvas*c,float r,float x,float y,float vx,float vy,float t,float a,uint16_t col){
 float ex=x+vx*t,ey=y+vy*t;if(!rt_ais_clip(r,&x,&y,&ex,&ey))return;
 int x0,y0,x1,y1;point(x,y,a,84/r,&x0,&y0);point(ex,ey,a,84/r,&x1,&y1);c->line(c->ctx,x0,y0,x1,y1,col);
}
void rt_ui_plot(const RtUiCanvas*c,const RtAisStore*s,const RtAisView*v,float r,bool cog_up){
 if(!(r>0)||!isfinite(r))return;
 c->rect(c->ctx,60,24,176,196,BG);char b[32];snprintf(b,sizeof b,"R %.1gNM",(double)r);text(c,60,24,64,16,b,WHITE,12);
 float t=rt_ais_horizon(v,r*80/84);if(!isfinite(t))snprintf(b,sizeof b,"T --");else if(t<1)snprintf(b,sizeof b,"T %.0fs",(double)t*60);else snprintf(b,sizeof b,"T %.0fmin",(double)t);
 text(c,124,24,64,16,b,WHITE,12);
 bool relative=cog_up&&v->own_motion&&s->own.sog_ckn>=100&&s->own.cog_cdeg<36000;
 text(c,188,24,48,16,relative?"COG UP":"N UP",WHITE,12);
 if(!v->own_fix){text(c,60,100,176,18,"NO GPS",WHITE,18);return;}
 float a=relative?(float)(s->own.cog_cdeg*PI/18000):0;
 for(int ring=28;ring<=84;ring+=28)for(int j=0;j<36;j++){float q=j*PI/18,z=(j+1)*PI/18;c->line(c->ctx,148+(int)lroundf(ring*cosf(q)),132+(int)lroundf(ring*sinf(q)),148+(int)lroundf(ring*cosf(z)),132+(int)lroundf(ring*sinf(z)),GRID);}
 if(isfinite(t)&&v->own_motion)track(c,r,0,0,v->own_vx,v->own_vy,t,a,WHITE);
 c->rect(c->ctx,146,130,5,5,WHITE);
 for(unsigned i=0;i<v->count;i++){const RtAisRow*q=&v->rows[i];if(!q->position)continue;uint16_t col=color(q->flags);
  if(isfinite(t)&&q->motion&&!q->stale)track(c,r,q->x,q->y,q->vx,q->vy,t,a,col);
  if(hypotf(q->x,q->y)>r)continue;
  int x,y;point(q->x,q->y,a,84/r,&x,&y);c->rect(c->ctx,x-2,y-2,5,5,col);
  if(q->flags&1){c->line(c->ctx,x-3,y,x+3,y,col);c->line(c->ctx,x,y-3,x,y+3,col);}
  if(q->motion&&hypotf(q->vx,q->vy)>0)arrow(c,x,y,atan2f(q->vx,q->vy)*180/PI-a*180/PI,6,col);
 }
}
static const char *mod(TrMod m){return m==TR_AM?"AM":m==TR_FMW?"FMW":"FMN";}
static void freq(char*b,uint32_t hz){snprintf(b,24,"%lu.%05lu",(unsigned long)(hz/1000000),(unsigned long)((hz%1000000)/10));}
void rt_ui_tmr(const RtUiCanvas*c,const TrDisplayView*v,bool detail){
 char b[32];c->rect(c->ctx,0,0,240,228,BG);unsigned count=0;for(unsigned i=0;i<3;i++)count+=v->row[i].enabled;
 snprintf(b,sizeof b,"%u/3",count);text(c,4,4,24,16,b,WHITE,12);text(c,32,4,40,16,v->notice?(v->notice==1?"SAVED":"ERR"):v->locked?"LOCK":v->power==TR_HIGH?"HIGH":v->power==TR_MID?"MID":"LOW",WHITE,12);text(c,76,4,32,16,v->syl?"SYL":"AUTO",WHITE,12);
 for(unsigned i=0;i<3;i++){const TrDisplayRow*r=&v->row[i];int y=24+68*(int)i;uint16_t col=v->rx==(int)i?0x07e0:v->tx==(int)i?0xf800:WHITE;
  snprintf(b,sizeof b,"%c",(char)('A'+i));text(c,4,y,16,16,b,col,12);
  if(r->mode==TR_MEMORY)snprintf(b,sizeof b,detail?"%.3s":"%.8s",r->name);else if(r->mode==TR_DIRECT){if(detail)snprintf(b,sizeof b,"PRCH");else freq(b,r->hz);}else snprintf(b,sizeof b,"%s %u",r->mode==TR_MARINE?"MOP":r->mode==TR_RIVER?"PEH":"AVIA",r->channel);
  text(c,detail?4:24,y+(detail?20:0),detail?48:172,detail?16:24,b,col,detail?12:24);
  if(v->tx==(int)i)snprintf(b,sizeof b,"TX");else if(v->rx==(int)i)snprintf(b,sizeof b,"RX");else if(!r->enabled)snprintf(b,sizeof b,"OFF");else if(r->signal&&r->tone_pending)snprintf(b,sizeof b,"C");else if(r->age>=0&&r->age<3600)snprintf(b,sizeof b,"%02d%c",r->age<60?r->age:r->age/60,r->age<60?'s':'m');else b[0]=0;
  text(c,detail?20:40,y+(detail?0:46),detail?32:152,16,b,col,12);
  if(!detail){snprintf(b,sizeof b,"S%u",r->sql_level);text(c,4,y+46,32,16,b,col,12);}
  if(r->enabled&&v->tx!=(int)i){for(unsigned j=0;j<4;j++)if(r->strength>j*25)c->rect(c->ctx,detail?5+10*(int)j:204+7*(int)j,y+63-5*(int)(j+1),5,5*(int)(j+1),col);}
 }
 if(detail){unsigned i=v->tx>=0&&v->tx<3?(unsigned)v->tx:v->selected;if(i>=3)return;const TrDisplayRow*r=&v->row[i];
  if(r->mode==TR_MEMORY)snprintf(b,sizeof b,"%.8s",r->name);else snprintf(b,sizeof b,"%s %u",r->mode==TR_MARINE?"MOP":r->mode==TR_RIVER?"PEH":r->mode==TR_AVIA?"AVIA":"PRCH",r->channel);text(c,64,26,112,16,b,WHITE,12);
  if(r->dbm_valid&&r->enabled&&v->tx<0)snprintf(b,sizeof b,"%ddBm",r->dbm);else snprintf(b,sizeof b,"----");text(c,180,26,56,16,b,WHITE,12);
  freq(b,r->hz);text(c,64,74,172,24,b,WHITE,24);
  if(r->tx_hz&&r->tx_hz!=r->hz){text(c,64,54,172,16,"RX",WHITE,12);text(c,64,110,172,16,"TX",WHITE,12);freq(b,r->tx_hz);text(c,64,130,172,24,b,WHITE,24);}else text(c,64,110,172,16,r->mod==TR_AM||!r->tx_hz?"RX ONLY":"SIMPLEX",WHITE,12);
  snprintf(b,sizeof b,"%s S%u",mod(r->mod),r->sql_level);text(c,64,158,172,16,b,WHITE,12);
 }
}
