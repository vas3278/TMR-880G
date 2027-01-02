#include "tmr_ui.h"
#include "tmr_ui_geometry.h"
#ifdef RT_AIS_UNIFIED
#include "air_record.h"
#endif
#include "diagnostics/bsp_panel.h"
#include "../../triple/menu.h"
#include "../../dcs.h"
#include <stdio.h>
#include <string.h>
#ifdef RT_AIS_LIVE
#include <math.h>
#endif

#define BG 0x10c4u
#define SELECT_BG 0x2376u
#define LIST_SELECTED_BG 0x2b3au /* bright blue, distinct from normal row */
#define SELECT_EDGE 0x07ffu
#define EDIT_EDGE 0xffe0u
#define WHITE 0xffffu
#define MUTED 0xa514u
#define TX_RED 0xf800u
#define RX_GREEN 0x07e0u
#define RX_BG 0x0220u
#define TX_BG 0x5000u
#define AIS_Y RT_UI_AIS_Y
#define STATUS_ROW_H RT_UI_STATUS_ROW
#define STATUS_H (2u*STATUS_ROW_H)
#define CONTENT_Y (STATUS_H+4u) /* static separator, not part of status */
#define MENU_Y CONTENT_Y
#define MENU_H RT_UI_MENU_H
#define MENU_ROWS 8u
#define MENU_LEFT RT_UI_MENU_LEFT
#define MENU_RIGHT_X RT_UI_MENU_RIGHT_X
#define MENU_RIGHT_W (RT_UI_W-MENU_RIGHT_X)
enum { UI_ALL=12,UI_LEFT,UI_HEAD,UI_DBM,UI_FREQ,UI_META,UI_MENU_LEFT,UI_MENU_VALUE,UI_MENU_PREVIEW,UI_HEADER,UI_AIS_EMPTY,UI_HINTS,UI_NAV_STATUS,UI_BATTERY,UI_NOTICE,UI_MENU_CHANNEL,UI_AIS_ROW,UI_AIS_PLOT,UI_AIS_LABEL,UI_AIS_STATUS,UI_STATUS_BAR,UI_STATUS_ROW,UI_ALL_EDGE,UI_AIS_FOOT,UI_RESCUE_TITLE,UI_RESCUE_DIST,UI_RESCUE_ARROW,UI_HEAT,UI_HEAT_LEGEND };
#define KEY_MENU 0x46d6u /* turquoise, one continuous stroke */
#define KEY_EXIT 0xfd68u /* orange, two short strokes */
#define CARD_H RT_UI_CARD_H
#define RSSI_H 16u
#define RSSI_W 16u /* compact VRS */
#define RSSI_ALL_W 24u /* four 4px columns, 1px gaps, frame */
_Static_assert(CONTENT_Y+3u*CARD_H==AIS_Y && MENU_Y+MENU_ROWS*MENU_H==RT_UI_MENU_FOOT_Y,"fixed footer geometry");
_Static_assert(RT_UI_W+2u*RT_UI_INSET==LCDQ_W && RT_UI_H+2u*RT_UI_INSET==LCDQ_H,"physical safe-area geometry");
_Static_assert(STATUS_ROW_H<=LCDQ_ROWS && 36u*STATUS_ROW_H*2u<=LCDQ_BYTES,"independent TX and battery fit one DMA stripe");
_Static_assert(RSSI_H<=LCDQ_ROWS && RSSI_ALL_W*RSSI_H*2u<=LCDQ_BYTES,"RSSI must fit one DMA stripe");

typedef struct {
 char line1[24],line2[28];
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
 if(c==0x401||c==0x451){static const uint8_t yo[]={10,31,16,30,16,16,31};return yo[y];}
 if(c>=0x410&&c<=0x42f)return cy[c-0x410][y];
 if(c==0xb0){static const uint8_t deg[]={6,9,9,6,0,0,0};return deg[y];}
 if(c=='%'){static const uint8_t a[]={17,2,4,8,17,0,0};return a[y];}
 if(c=='>'){static const uint8_t a[]={8,4,2,1,2,4,8};return a[y];}
 if(c=='_')return y==6?31:0;
 if(c=='~')return y==2?10:y==3?21:y==4?10:0;
 if(c=='?'){static const uint8_t a[]={14,17,1,2,4,0,4};return a[y];}
 /* Unit suffixes must be legible and case-correct. The BSP font is
  * uppercase-only and its lowercase z previously disappeared entirely. */
 static const uint8_t lower[26][7]={
  {0,0,14,1,15,17,15},{16,16,30,17,17,17,30},{0,0,14,16,16,17,14},
  {1,1,15,17,17,17,15},{0,0,14,17,31,16,14},{6,9,8,28,8,8,8},
  {0,15,17,17,15,1,14},{16,16,30,17,17,17,17},{4,0,12,4,4,4,14},
  {2,0,6,2,2,18,12},{16,16,18,20,24,20,18},{12,4,4,4,4,4,14},
  {0,0,26,21,21,21,21},{0,0,30,17,17,17,17},{0,0,14,17,17,17,14},
  {0,30,17,17,30,16,16},{0,15,17,17,15,1,1},{0,0,22,25,16,16,16},
  {0,0,15,16,14,1,30},{8,8,28,8,8,9,6},{0,0,17,17,17,19,13},
  {0,0,17,17,17,10,4},{0,0,17,17,21,21,10},{0,0,17,10,4,10,17},
  {0,17,17,17,15,1,14},{0,0,31,2,4,8,31}};
 if(c>='a'&&c<='z')return lower[c-'a'][y];
 return c<128?bsp_panel_glyph((char)c,y):0;
}
static unsigned chars(const char *s){unsigned n=0;while(*s){(void)codepoint(&s);n++;}return n;}
static unsigned fit(const char *s,unsigned w,unsigned scale){while(scale>1&&chars(s)*6u*scale>w)scale--;return scale;}
#ifdef TMR_UI_VISUAL_TEST
void rt_tmr_ui_check_text(lcdq_rect,unsigned,unsigned,unsigned,unsigned,const char *);
void rt_tmr_ui_check_pixel(lcdq_rect,unsigned,unsigned,uint16_t);
#endif
static void text(uint8_t *out,lcdq_rect r,unsigned y,unsigned x,unsigned top,unsigned sx,unsigned sy,const char *s,uint16_t color){
#ifdef TMR_UI_VISUAL_TEST
 if(*s&&y==r.y)rt_tmr_ui_check_text(r,x,top,sx,sy,s);
#endif
 if(y<top||y>=top+7*sy)return;
 for(unsigned i=0;*s&&i<28;i++){
  unsigned bits=glyph(codepoint(&s),(y-top)/sy);
  for(unsigned k=0;k<5;k++)if(bits&(16u>>k))for(unsigned j=0;j<sx;j++){
   unsigned xx=x+i*6*sx+k*sx+j;
#ifdef TMR_UI_VISUAL_TEST
   rt_tmr_ui_check_pixel(r,xx,y,color);
#endif
   if(xx>=r.x&&xx<r.x+r.w)pixel(out,xx-r.x,color);
  }
 }
}
/* Standard 2x2 glyphs (10x14). One pixel between letters, eight letters per label. */
static void menu_label_step(uint8_t *out,lcdq_rect r,unsigned y,unsigned x,unsigned top,const char *s,uint16_t color,unsigned space){
#ifdef TMR_UI_VISUAL_TEST
 if(*s&&y==r.y)rt_tmr_ui_check_text(r,x,top,0,2,s);
#endif
 if(y<top||y>=top+14u)return;
 static const uint8_t masks[]={16,16,8,8,4,4,2,2,1,1};
 for(;*s;){
  unsigned c=codepoint(&s);if(c==' '){x+=space;continue;}
#ifdef RT_AIS_MONO
  /* Rate field: keep full-width digits, but give the decimal point only
     five columns of advance. The actual dot remains 2x2. */
  if(!space&&c=='.'){
   if(y>=top+12u)for(unsigned xx=x+1u;xx<x+3u;xx++){
#ifdef TMR_UI_VISUAL_TEST
    rt_tmr_ui_check_pixel(r,xx,y,color);
#endif
    if(xx>=r.x&&xx<r.x+r.w)pixel(out,xx-r.x,color);
   }
   x+=5u;continue;
  }
#endif
  unsigned bits=glyph(c,(y-top)/2u);
  for(unsigned k=0;k<10u;k++)if(bits&masks[k]){
#ifdef TMR_UI_VISUAL_TEST
   rt_tmr_ui_check_pixel(r,x+k,y,color);
#endif
   if(x+k>=r.x&&x+k<r.x+r.w)pixel(out,x+k-r.x,color);
  }
  x+=11u;
 }
}
static void menu_label(uint8_t *out,lcdq_rect r,unsigned y,unsigned x,unsigned top,const char *s,uint16_t color){
 menu_label_step(out,r,y,x,top,s,color,11u);
}
static __attribute__((noinline,noclone)) void copy(char dst[24],const char *src){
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
/* Centered text within a cell, leaving the full selected border clear. */
static void center(uint8_t *out,lcdq_rect r,unsigned y,unsigned top,unsigned sy,unsigned max,const char *s,uint16_t color){
 unsigned scale=fit(s,r.w>12u?r.w-12u:0u,max);
 unsigned width=chars(s)*6u*scale;
 if(width>r.w)return;
 text(out,r,y,r.x+(r.w-width)/2u,top,scale,sy,s,color);
}
static void compact_hints(uint8_t *out,lcdq_rect r,unsigned y,unsigned top,const Ui *m){
 unsigned x=r.x+8u,right=r.x+r.w/2u+2u;
 key_stroke(out,r,y,x,top+2u,24u,KEY_MENU);
 text(out,r,y,x+29u,top+1u,1,1,m->line1,WHITE);
 key_stroke(out,r,y,right,top+2u,10u,KEY_EXIT);
 key_stroke(out,r,y,right+14u,top+2u,10u,KEY_EXIT);
 text(out,r,y,right+29u,top+1u,1,1,m->line2,WHITE);
}
static void softkey_footer(uint8_t *out,lcdq_rect r,unsigned y,const Ui *m){
 unsigned left=r.x+r.w/4u,right=r.x+3u*r.w/4u;
 unsigned offset=m->cursor?8u:0u; /* optional compact TMR status above */
 if(m->cursor){
  const char *status=m->cursor==2?"RF ERROR":m->cursor==3?"TX UNAVAILABLE":m->cursor==4?"TX ACTIVE":"TMR RX TX";
  text(out,r,y,r.x+(r.w-chars(status)*6u)/2u,m->top+1u,1,1,status,m->cursor==2?TX_RED:0xbdf7);
 }
 unsigned top=m->top+6u+offset;
 if(m->line1[0])key_stroke(out,r,y,left-12u,top,24u,KEY_MENU);
 key_stroke(out,r,y,right-12u,top,10u,KEY_EXIT);
 key_stroke(out,r,y,right+2u,top,10u,KEY_EXIT);
 menu_label(out,r,y,left-chars(m->line1)*11u/2u,m->top+20u+offset,m->line1,WHITE);
 menu_label(out,r,y,right-chars(m->line2)*11u/2u,m->top+20u+offset,m->line2,WHITE);
}

#ifdef RT_AIS_LIVE
/* Dedicated AIS palette, RGB565. Preserve the existing voice/TMR palette. */
#define AIS_BG 0x31aau
#define AIS_SELECTED_BG LIST_SELECTED_BG
#define AIS_GRID 0x8c95u
#define AIS_MUTED 0xce7bu
#define AIS_ALARM 0xfc51u
/* Both maps lie inside x=0..223, y=55..245; endpoints are clipped before conversion. */
typedef struct {uint8_t x,y,ex,ey,flags,marker;bool path:1,stale:1;} PlotMark;
_Static_assert(sizeof(PlotMark)==7,"packed display-only mark");
static struct {PlotMark m[RT_NAV_CAP+1];uint8_t count,cx,cy,radius;uint32_t generation;} plot;
static const int8_t ax[16]={0,6,11,15,16,15,11,6,0,-6,-11,-15,-16,-15,-11,-6};
static const int8_t ay[16]={-16,-15,-11,-6,0,6,11,15,16,15,11,6,0,-6,-11,-15};
static void plotpixel(uint8_t*out,lcdq_rect r,unsigned y,int x,int py,uint16_t c){
 if(py==(int)y&&x>=(int)r.x&&x<(int)(r.x+r.w))pixel(out,(unsigned)x-r.x,c);
}
static void rowline(uint8_t*out,lcdq_rect r,unsigned y,int x0,int y0,int x1,int y1,uint16_t c){
 int dy=y1-y0,dx=x1-x0;
 if(!dy){if((int)y!=y0)return;if(x0>x1){int t=x0;x0=x1;x1=t;}for(int x=x0;x<=x1;x++)plotpixel(out,r,y,x,y0,c);return;}
 if(y0>y1){int t=x0;x0=x1;x1=t;t=y0;y0=y1;y1=t;dy=-dy;dx=-dx;}
 if((int)y<y0||(int)y>y1)return;
 int x=x0+dx*((int)y-y0)/dy,x2=(int)y==y1?x:x0+dx*((int)y+1-y0)/dy;
 if(x>x2){int t=x;x=x2;x2=t;}for(;x<=x2;x++)plotpixel(out,r,y,x,(int)y,c);
}
static uint16_t ais_color(unsigned flags){return flags&RT_AIS_ALARM?AIS_ALARM:flags&RT_AIS_XING?EDIT_EDGE:flags&RT_AIS_CPA?SELECT_EDGE:flags&RT_AIS_NEAR?RX_GREEN:WHITE;}
static void render_target(uint8_t*out,lcdq_rect r,unsigned y,const Ui*m){
 unsigned top=m->top;
 bool selected=m->bg==AIS_SELECTED_BG;
 if(selected&&(y-top<2u||y-top>=m->height-2u)){
  for(unsigned i=0;i<r.w;i++)pixel(out,i,SELECT_EDGE);
  return;
 }
 if(y==top)for(unsigned i=0;i<r.w;i++)pixel(out,i,m->bg==BG?0x39e7:AIS_GRID);
 /* The upper name occupies the safe width. The bearing
    arrow fits entirely in the lower half, beside the data line. */
 menu_label(out,r,y,2u,top+4u,m->line1,m->fg);
 /* Preserve the kn and distance units. Only blank spacing may contract
    for the longest summary; all glyphs stay 10x14. */
 menu_label_step(out,r,y,4u,top+24u,m->line2,m->fg,
  (m->cursor<16||m->strength==1)&&chars(m->line2)>16u?4u:11u);
 if(m->strength==1)menu_label(out,r,y,190u,top+24u,"OLD",EDIT_EDGE);
 if(m->cursor<16&&m->strength!=1){int cx=RT_UI_W-20,cy=(int)top+30,x=ax[m->cursor]*5/8,dy=ay[m->cursor]*5/8;
  rowline(out,r,y,cx-x/2,cy-dy/2,cx+x,cy+dy,m->fg);
  rowline(out,r,y,cx+x,cy+dy,cx+x/4-dy/2,cy+dy/4+x/2,m->fg);
  rowline(out,r,y,cx+x,cy+dy,cx+x/4+dy/2,cy+dy/4-x/2,m->fg);
 }
 if(selected){pixel(out,0,SELECT_EDGE);pixel(out,1,SELECT_EDGE);pixel(out,r.w-2u,SELECT_EDGE);pixel(out,r.w-1u,SELECT_EDGE);}
}
static void render_plot(uint8_t*out,lcdq_rect r,unsigned y){
 int dy=(int)y-plot.cy;
 for(unsigned i=0;i<r.w;i++){
  int x=(int)(r.x+i)-plot.cx,d=x*x+dy*dy;
  const int rad=plot.radius,half=rad/2;
  if((d>=rad*rad-rad&&d<=rad*rad+rad)||(d>=half*half-half&&d<=half*half+half)||(x==0&&dy>=-rad&&dy<=rad)||(dy==0&&x>=-rad&&x<=rad))pixel(out,i,AIS_GRID);
 }
 /* Draw the own ship's path below contacts but its marker above them. */
 if(plot.count&&plot.m[0].path)rowline(out,r,y,plot.m[0].x,plot.m[0].y,plot.m[0].ex,plot.m[0].ey,WHITE);
 for(unsigned j=0;j<plot.count;j++){
  unsigned i=j+1u==plot.count?0u:j+1u;
  const PlotMark*m=&plot.m[i];uint16_t c=i==0?WHITE:((m->marker&7)==3&&!(m->flags&RT_AIS_ALARM)?0x6fff:ais_color(m->flags));
  if(i&&m->path)rowline(out,r,y,m->x,m->y,m->ex,m->ey,c);
  if(!m->marker)continue;
  int yy=(int)y-m->y;
  if((m->marker&128)&&yy>=-6&&yy<=6)for(int xx=-6;xx<=6;xx++){
   if(((yy==-6||yy==6)&&(xx<=-4||xx>=4))||((xx==-6||xx==6)&&(yy<=-4||yy>=4)))plotpixel(out,r,y,m->x+xx,y,WHITE);
  }
  if(yy<-4||yy>4)continue;
  unsigned kind=m->marker&7,dir=m->flags>>4;
  if(kind==2){
   int dx=ax[dir],dy=ay[dir],x=m->x,y0=m->y;
   int tx=x+dx/4,ty=y0+dy/4,lx=x-dx/5-dy/5,ly=y0-dy/5+dx/5,rx=x-dx/5+dy/5,ry=y0-dy/5-dx/5;
   if(!m->stale||(y&1)==0){rowline(out,r,y,tx,ty,lx,ly,c);rowline(out,r,y,tx,ty,rx,ry,c);rowline(out,r,y,lx,ly,rx,ry,c);}
  }else for(int xx=-4;xx<=4;xx++){
   bool on=i==0?(xx==0||yy==0):kind==3?(xx*xx+yy*yy>=9&&xx*xx+yy*yy<=20):(xx==-4||xx==4||yy==-4||yy==4);
   if(m->stale)on=on&&((xx+yy)&1)==0;
   if(on)plotpixel(out,r,y,m->x+xx,y,c);
  }
  /* Every symbol preserves the exact coordinate, including OLD. */
  if(yy==0||yy==1){plotpixel(out,r,y,m->x,y,c);plotpixel(out,r,y,m->x+1,y,c);}
 }
}
#endif
#ifdef RT_AIS_UNIFIED
#define HEAT_COLS 25u
#define HEAT_ROWS 30u
#define HEAT_GROUP 4u
#define HEAT_X 12u
#define HEAT_Y (MENU_Y+MENU_H)
#define HEAT_CW 8u
#define HEAT_CH 6u
#define HEAT_LEGEND_Y (HEAT_Y+HEAT_ROWS*HEAT_CH)
_Static_assert(HEAT_COLS*HEAT_ROWS==RT_RX_ZONES_PER_MIN,"all AIS zones");
_Static_assert(HEAT_COLS*HEAT_GROUP/2u<=sizeof(((Ui*)0)->line1)+sizeof(((Ui*)0)->line2),"packed heat model");
_Static_assert(HEAT_LEGEND_Y+16u==RT_UI_MENU_FOOT_Y,"heat fits safe area");
/* RGB565 age anchors every two 33.55 s ticks. Red is never an age
 * color; black is reached at the overdue boundary. Fraction comes
 * from the same corrected monotonic clock, not a second age counter. */
static const uint16_t heat_anchor[5]={0x07e0u,0xffe0u,0x07ffu,0x001fu,0x0000u};
static uint16_t heat_age_color(unsigned age,unsigned fraction){
 if(age>=8u)return age==9u?0xf800u:0u;
 unsigned segment=age>>1,weight=(age&1u)*32u+fraction;
 unsigned a=heat_anchor[segment],b=heat_anchor[segment+1u],v=64u-weight;
 unsigned red=(((a>>11)*v+(b>>11)*weight+32u)>>6);
 unsigned green=((((a>>5)&63u)*v+((b>>5)&63u)*weight+32u)>>6);
 unsigned blue=(((a&31u)*v+(b&31u)*weight+32u)>>6);
 uint16_t color=(uint16_t)((red<<11)|(green<<5)|blue);
 return color?color:1u; /* only overdue/unknown is exactly black */
}
static void render_heat(uint8_t*out,lcdq_rect r,unsigned y,const Ui*m){
 unsigned dy=y-m->top,row=dy/HEAT_CH,sub=dy%HEAT_CH;
 if(sub==HEAT_CH-1u)return;
 const uint8_t*packed=(const uint8_t*)m;
 uint16_t palette[10];for(unsigned i=0;i<10u;i++)palette[i]=heat_age_color(i,m->strength&31u);
 for(unsigned col=0;col<HEAT_COLS;col++){
  unsigned k=row*HEAT_COLS+col,c=(packed[k>>1]>>(4u*(k&1u)))&15u;
  uint16_t color=palette[c<=9u?c:8u];
  for(unsigned x=0;x<HEAT_CW-1u;x++){
   unsigned xx=HEAT_X+col*HEAT_CW+x;
   if(xx>=r.x&&xx<r.x+r.w)pixel(out,xx-r.x,color);
  }
 }
}
static void render_heat_legend(uint8_t*out,lcdq_rect r,unsigned y,const Ui*m){
 unsigned dy=y-m->top;
 static const char *const labels[]={"0","67","134","201","AIS"};
 for(unsigned k=0;k<5;k++){
  unsigned x=HEAT_X+k*41u;
  uint16_t color=k==4u?0xf800u:heat_anchor[k];
  if(dy<7u)for(unsigned j=0;j<5u;j++)if(x+j>=r.x&&x+j<r.x+r.w)pixel(out,x+j-r.x,color);
  text(out,r,y,x+7u,m->top,1,1,labels[k],WHITE);
 }
 text(out,r,y,HEAT_X,m->top+8u,1,1,m->line1,MUTED);
}
#endif
static void render(void *ctx,unsigned id,const uint8_t *data,lcdq_rect r,unsigned y,uint8_t *out){
 (void)ctx;
 if(!id){memset(out,0,r.w*2u);return;}
 /* Every non-background rectangle was validated and translated at submission. */
 r.x-=RT_UI_INSET;r.y-=RT_UI_INSET;y-=RT_UI_INSET;
 if(id==25){
  /* Match the 10x14 glyph height. The last two rows retain the
     status background, separating the badge from the battery outline. */
  uint16_t bg=y<14u?(data[0]?TX_RED:RX_GREEN):BG;
  for(unsigned i=0;i<r.w;i++)pixel(out,i,bg);
  text(out,r,y,r.x+4,0,2,2,data[0]?"TX":"RX",data[0]?WHITE:BG);return;
 }
 Ui m;memcpy(&m,data,sizeof m);
 unsigned top=m.top,dy=y-top,h=m.height;
 for(unsigned i=0;i<r.w;i++)pixel(out,i,m.bg);
#ifdef RT_AIS_UNIFIED
 if(m.kind==UI_HEAT){render_heat(out,r,y,&m);return;}
 if(m.kind==UI_HEAT_LEGEND){render_heat_legend(out,r,y,&m);return;}
#endif
 /* r is a DMA stripe; all vertical geometry uses the WHOLE zone height. */
 #ifdef RT_AIS_LIVE
#ifdef RT_AIS_UNIFIED
 if(m.kind==UI_RESCUE_TITLE||m.kind==UI_RESCUE_DIST){
  unsigned sx=fit(m.line1,RT_UI_W-8u,m.kind==UI_RESCUE_DIST?4:3);
  text(out,r,y,(RT_UI_W-chars(m.line1)*6u*sx)/2u,top+2u,sx,sx,m.line1,m.fg);
  unsigned w=chars(m.line2)*12u;
  text(out,r,y,(RT_UI_W-w)/2u,top+(m.kind==UI_RESCUE_DIST?34u:25u),2,2,m.line2,WHITE);
  return;
 }
 if(m.kind==UI_RESCUE_ARROW){
  /* Immutable signed unit-vector components, scaled by 100. A filled
   * arrow is rasterized directly in the stripe, without a framebuffer. */
  int vx=(int)m.cursor-128,vy=(int)m.selected-128;
  if(m.strength){
   int yy=(int)y-(int)top-51;
   if(yy>=-49&&yy<=49)for(int x=63;x<=161;x++){
    int xx=x-112,along=xx*vx+yy*vy,across=xx*vy-yy*vx;
    if(across<0)across=-across;
    if((along>=-3900&&along<=800&&across<=750)||
       (along>=500&&along<=4700&&across<=(4700-along)*3/4))
      plotpixel(out,r,y,x,y,m.fg);
   }
  }else{
   text(out,r,y,100u,top+31u,4,4,"?",AIS_MUTED);
  }
  unsigned w=chars(m.line1)*12u;
  text(out,r,y,(RT_UI_W-w)/2u,top+102u,2,2,m.line1,WHITE);
  return;
 }
#endif
 if(m.kind==UI_AIS_ROW){render_target(out,r,y,&m);return;}
 if(m.kind==UI_AIS_PLOT){render_plot(out,r,y);return;}
 if(m.kind==UI_AIS_FOOT){
  menu_label_step(out,r,y,2,top+1,m.line1,m.fg,5);
  if(m.cursor){menu_label_step(out,r,y,m.cursor==1?86:64,top+1,m.line2,m.fg,5);
   menu_label_step(out,r,y,m.cursor==1?150:174,top+1,m.line2+14,m.fg,5);}
  return;
 }
 if(m.kind==UI_AIS_LABEL||m.kind==UI_AIS_STATUS){text(out,r,y,r.x+2,top+1,m.kind==UI_AIS_STATUS?2:1,2,m.line1,m.fg);return;}
 #endif
 if(m.kind==UI_HEADER&&m.cursor){
  text(out,r,y,0u,top,2,2,m.line1,m.fg);
 }else if(m.kind==UI_HEADER){
  /* Fixed-width fields: no shrinking to a 7-pixel font, even for an active warning. */
  text(out,r,y,0u,top,2,2,m.line1,WHITE);
  text(out,r,y,42u,top,2,2,m.line1+4,WHITE);
  text(out,r,y,84u,top,2,2,m.line1+9,WHITE);
 }else if(m.kind==UI_NOTICE){
#ifdef RT_AIS_MONO
  /* Keep the same glyph height, with a four-pixel break before RX/TX. */
  unsigned n=chars(m.line1);
  if(n)menu_label(out,r,y,r.x+r.w-3u-11u*n,top,m.line1,m.fg);
#else
  text(out,r,y,r.x+r.w+1u-12u*chars(m.line1),top,2,2,m.line1,m.fg);
#endif
 }else if(m.kind==UI_NAV_STATUS){
  /* 10x14 glyphs. Separate GPS, mode and AIS fields.
     Reserve the last 54 pixels for a full five-character CTCSS/DCS. */
  for(unsigned i=0;i<36u;i++)pixel(out,i,m.fg);
  text(out,r,y,1u,top+2u,2,2,m.line1,(m.fg==TX_RED||!m.fg)?WHITE:BG);
#ifdef RT_AIS_MONO
  /* Full 10x14 glyphs, four clear pixels between adjacent fields.
     GPS 0..35, mode 40..49, AIS 54..85, rate 90..126,
     CSS 131..184, battery begins at 188. Encode AIS state in its
     label rather than a separate pixel marker crowding the CSS. */
  if(m.cursor>=1u&&m.cursor<=3u){char mode[2]={(char)('0'+m.cursor),0};menu_label(out,r,y,40u,top+2u,mode,WHITE);}
  uint16_t ais_color=m.strength==2u?TX_RED:m.strength==3u?EDIT_EDGE:m.strength==1u?SELECT_EDGE:MUTED;
  menu_label(out,r,y,54u,top+2u,"AIS",ais_color);
  menu_label_step(out,r,y,90u,top+2u,m.line1+4,WHITE,0u);
  menu_label(out,r,y,131u,top+2u,m.line2,WHITE);
#else
#ifdef RT_AIS_UNIFIED
  if(m.cursor>=1u&&m.cursor<=3u){
   char mode[2]={(char)('0'+m.cursor),0};
   text(out,r,y,57u,top+2u,2,2,mode,WHITE);
  }
#endif
  text(out,r,y,77u,top+2u,2,2,"AIS",WHITE);
#ifdef RT_AIS_UNIFIED
  if(m.strength){
   if(dy>=5u&&dy<11u)for(unsigned i=114u;i<120u;i++)
    pixel(out,i,m.strength==2u?TX_RED:m.strength==3u?EDIT_EDGE:SELECT_EDGE);
  }else
#endif
  if(dy>=2u&&dy<14u)for(unsigned i=114u;i<120u;i++)
   if(i<116u||i>=118u)pixel(out,i,EDIT_EDGE);
  text(out,r,y,126u,top+2u,2,2,m.line2,WHITE);
#endif
 }else if(m.kind==UI_BATTERY){
  /* Always display a recognizable battery outline. Unknown != empty. */
  uint16_t edge=m.strength==255u?EDIT_EDGE:m.strength==0u?TX_RED:WHITE;
  if(dy<STATUS_ROW_H)for(unsigned i=1u;i<=30u;i++)
   if(dy==0u||dy==15u||i==1u||i==30u)pixel(out,i,edge);
  if(dy>=5u&&dy<=10u)for(unsigned i=31u;i<35u;i++)pixel(out,i,edge);
  if(m.strength==255u)text(out,r,y,r.x+11u,top+1u,2,2,"?",EDIT_EDGE);
  else if(dy>=3u&&dy<13u)for(unsigned i=0;i<m.strength;i++)
   for(unsigned j=0;j<4u;j++)pixel(out,4u+6u*i+j,m.strength==1u?TX_RED:RX_GREEN);
 }else if(m.kind==UI_ALL){
  /* Full-height left body: fixed header, four clear rows before identity.
     Separate right edge/RSSI zones keep signal-only updates 24x16. */
  char ident[2]={(char)m.cursor,0};
  text(out,r,y,r.x+8u,top+2u,2,2,ident,m.fg);
  text(out,r,y,r.x+28u,top+2u,2,2,m.line2,m.fg);
  unsigned type=m.strength&3u,a=fit(m.line1,162u,type==1u?4u:3u);
  text(out,r,y,r.x+8u,top+20u,a,a,m.line1,m.fg);
  if(type!=2u){
   text(out,r,y,r.x+116u,top+2u,2,2,m.line2+14,m.fg);
   text(out,r,y,r.x+168u,top+2u,2,2,m.line2+18,m.fg);
  }
  if(m.selected==2u){
   copy(m.line1,m.strength&4u?"OK":"ОК");
   copy(m.line2,m.strength&4u?"CANCEL":"ОТМЕНА");
   compact_hints(out,r,y,top+49u,&m);
  }
  if(m.selected){uint16_t edge=m.selected==2?EDIT_EDGE:SELECT_EDGE;
   for(unsigned i=0;i<r.w;i++)if(dy<2u||dy>=h-3u||i<4u)pixel(out,i,edge);
  }
  return;
 }else if(m.kind==UI_ALL_EDGE){
  if(m.selected){uint16_t edge=m.selected==2?EDIT_EDGE:SELECT_EDGE;
   for(unsigned i=0;i<r.w;i++)if(dy<2u||i>=r.w-3u)pixel(out,i,edge);
  }
  return;
 }else if(m.kind==UI_LEFT){
  char ident[2]={(char)m.cursor,0};
  text(out,r,y,r.x+6u,top+4u,2,2,ident,m.fg);
  text(out,r,y,r.x+22u,top+7u,1,1,m.line2,m.fg);
  center(out,r,y,top+25u,2,2,m.line1,m.fg);
 }else if(m.kind==UI_HEAD){
  text(out,r,y,r.x+6u,top+3u,2,2,m.line1,m.fg);
  text(out,r,y,r.x+6u,top+22u,2,2,m.line2,MUTED);
 }else if(m.kind==UI_DBM){
  unsigned width=chars(m.line1)*12u;
  text(out,r,y,r.x+(r.w-width)/2u,top+2u,2,2,m.line1,m.fg);
  center(out,r,y,top+18u,1,1,"dBm",MUTED);
  center(out,r,y,top+29u,1,1,m.line2,MUTED);
 }else if(m.kind==UI_FREQ){
  text(out,r,y,r.x+6u,top+3u,2,2,m.line2,m.fg);
  unsigned a=fit(m.line1,r.w-8u,m.selected?2u:3u);
  text(out,r,y,r.x+4u,top+(*m.line2?(a==3u?19u:20u):17u),a,a,m.line1,m.fg);
 }else if(m.kind==UI_META){
  if(*m.line2){
   text(out,r,y,r.x+6u,top+2u,fit(m.line1,r.w-12u,2),1,m.line1,m.fg);
   text(out,r,y,r.x+6u,top+13u,fit(m.line2,r.w-12u,2),1,m.line2,m.fg);
  }else text(out,r,y,r.x+6u,top+2u,2,2,m.line1,m.fg);
 }else if(m.kind==UI_MENU_LEFT){
  menu_label(out,r,y,r.x+5u,top+(*m.line2?3u:7u),m.line1,m.fg);
  if(*m.line2)text(out,r,y,r.x+6u,top+18u,fit(m.line2,r.w-12u,2),1,m.line2,MUTED);
 }else if(m.kind==UI_MENU_PREVIEW||m.kind==UI_MENU_VALUE){
  unsigned x=r.x+(r.w-chars(m.line2)*11u)/2u;
  menu_label(out,r,y,x,top+(h-14u)/2u,m.line2,m.fg);
  if(m.cursor&&y==top+h-4u){
   unsigned cx=x+(m.cursor-1u)*11u;
   for(unsigned i=0;i<10u&&cx+i<r.x+r.w-3u;i++)pixel(out,cx+i-r.x,WHITE);
  }
 }else if(m.kind==UI_MENU_CHANNEL){
  center(out,r,y,top+7u,3,3,m.line1,m.fg);
  center(out,r,y,top+34u,2,2,m.line2,m.selected?WHITE:MUTED);
 }else if(m.kind==UI_AIS_EMPTY){
  /* Each 44-px slot is a fixed AIS target row; missing data is not a target. */
  center(out,r,y,top+6u,2,2,m.line1,m.fg);
  center(out,r,y,top+26u,2,2,m.line2,MUTED);
  if(dy==0u)for(unsigned i=0;i<r.w;i++)pixel(out,i,
#ifdef RT_AIS_LIVE
   m.bg==AIS_BG?AIS_GRID:
#endif
   0x39e7);
 }else if(m.kind==UI_HINTS){
  compact_hints(out,r,y,top+6u,&m);
 }else if(m.kind==7){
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
 }else if(m.kind==UI_STATUS_ROW){ /* fixed 10x14 table */
  unsigned t=top+(h<24u?2u:3u);
  const char *label=chars(m.line1)>9u?"?":m.line1,*value=chars(m.line2)>10u?"OVF":m.line2;
  menu_label(out,r,y,r.x+4u,t,label,m.fg);
  menu_label(out,r,y,r.x+r.w-3u-chars(value)*11u,t,value,m.fg);
 }else if(m.kind==8){
  unsigned a=fit(m.line1,r.w/2u-12u,2),b=fit(m.line2,r.w/2u-12u,2);
  text(out,r,y,r.x+4,top+3,a,2,m.line1,m.fg);
  text(out,r,y,r.x+r.w-4-chars(m.line2)*6u*b,top+3,b,2,m.line2,m.fg);
 }else if(m.kind==9){
  text(out,r,y,r.x+6,top+1,fit(m.line1,r.w-12,2),2,m.line1,m.fg);
  text(out,r,y,r.x+6,top+16,fit(m.line2,r.w-12,2),2,m.line2,m.fg);
 }else if(m.kind==5){
  unsigned a=fit(m.line1,r.w-16,3),width=chars(m.line1)*6u*a;
  text(out,r,y,r.x+(r.w-width)/2,top+5,a,3,m.line1,m.fg);
 }else if(m.kind==6){
  unsigned a=fit(m.line1,r.w>12u?r.w-12u:0u,2);
  text(out,r,y,r.x+6,top+5,a,2,m.line1,m.fg);
 }else if(m.kind==10||m.kind==11){
  /* Footer fragments preserve card geometry and frame. Signal-only
     fragment: 24x16 in ALL, 16x16 in compact VRS. */
  unsigned row=y-top;
  if(m.kind==10&&*m.line1)compact_hints(out,r,y,top+2u,&m);
  if(m.kind==11&&row>=2u&&row<=12u&&(12u-row)%3u!=2u){
   /* Bottom aligned 4x2px segments, one-pixel separation; 3px
      bottom/right selection frame remains untouched. */
   unsigned segment=(12u-row)/3u;
   if(r.w==RSSI_ALL_W){
    for(unsigned col=0;col<m.strength;col++)if(segment<=col)
     for(unsigned x=1u+5u*col;x<5u+5u*col;x++)pixel(out,x,RX_GREEN);
   }else if(segment<m.strength)for(unsigned x=8u;x<12u;x++)pixel(out,x,RX_GREEN);
  }
  if(m.selected){
   uint16_t edge=m.selected==2?EDIT_EDGE:SELECT_EDGE;
   for(unsigned i=0;i<r.w;i++)
    if(row>=RSSI_H-3u||(m.kind==10?i<4u:i>=r.w-3u))pixel(out,i,edge);
  }
  return;
 }else{
  unsigned x=r.x+8;
  unsigned scale=fit(m.line1,r.w-(x-r.x)-4,m.kind==1||m.kind==3?3:2);
  unsigned second=fit(m.line2,r.w-(x-r.x)-4,2);
  text(out,r,y,x,top+4,scale,scale,m.line1,m.fg);
  text(out,r,y,x,top+(m.kind==1||m.kind==3?32:m.kind==2?29:22),second,second,m.line2,m.fg);
 }
 if(m.selected){
  uint16_t edge=m.selected==2?EDIT_EDGE:SELECT_EDGE;
  for(unsigned i=0;i<r.w;i++)if(dy<(m.kind==UI_ALL?2u:3u)||((m.kind!=UI_ALL&&m.kind!=UI_LEFT)&&dy>=h-3u)||i<4||i>=r.w-3u)pixel(out,i,edge);
 }else if((m.kind==4||m.kind==UI_MENU_LEFT)&&dy==h-1u)for(unsigned i=0;i<r.w;i++)pixel(out,i,0x39e7);
}
static int safe_zone(unsigned id,lcdq_rect r,const void *model,size_t n){
 if(!r.w||!r.h||r.x>=RT_UI_W||r.y>=RT_UI_H||r.w>RT_UI_W-r.x||r.h>RT_UI_H-r.y)return -1;
 r.x+=RT_UI_INSET;r.y+=RT_UI_INSET;
 return bsp_panel_zone(id,r,model,n);
}
static __attribute__((noinline,noclone)) int submit(unsigned id,lcdq_rect r,Ui *m){m->top=r.y;m->height=r.h;return safe_zone(id,r,m,sizeof *m);}
static int scene_background(bool first){
 /* Only the first application scene may touch the physical perimeter.
    Later pages clear their logical background, never the housing bands. */
 return first?bsp_panel_zone(0,(lcdq_rect){0,0,LCDQ_W,LCDQ_H},0,0):
              safe_zone(0,(lcdq_rect){0,0,RT_UI_W,RT_UI_H},0,0);
}
static const char *plan(const TrDisplayView *v,TrMode mode){
 return mode==TR_MARINE?lang(v,"MAR","МОР"):mode==TR_RIVER?lang(v,"RIV","РЕЧ"):mode==TR_AVIA?lang(v,"AIR","АВИА"):mode==TR_MEMORY?lang(v,"MEM","ПАМ"):lang(v,"VFO","ПРЧ");
}
static const char *mod(const TrDisplayRow *a){return a->mod==TR_AM?"AM":a->mod==TR_FMW?"FMW":"FMN";}
static void freq(char s[24],uint32_t hz){
 if(!hz||hz>=1000000000u){copy(s,"---");return;}
 snprintf(s,24,"%03lu.%05lu",(unsigned long)(hz/1000000u),(unsigned long)((hz%1000000u)/10u));
}
static void channel(char s[24],unsigned n){
 if(n&&n<=9999u)snprintf(s,24,"%02u",n);else copy(s,"--");
}
/* Native cards/lists show at most six characters, also for legacy snapshots. */
static void short_name(char s[24],const char *name){
 if(!*name){copy(s,"--");return;}
 const char *end=name;for(unsigned i=0;i<6u&&*end;i++)(void)codepoint(&end);
 size_t n=(size_t)(end-name);memcpy(s,name,n);s[n]=0;
}
static void source_label(char s[24],const TrDisplayView *v,const TrDisplayRow *a,bool tx){
 if(a->mode==TR_DIRECT)freq(s,tx?a->tx_hz:a->hz);
 else if(a->mode==TR_MEMORY)short_name(s,a->name);
 else {char n[24];channel(n,a->channel);snprintf(s,24,"%s%.4s",plan(v,a->mode),n);}
}
static void state(char s[6],const TrDisplayView *v,unsigned i,bool age){
 const TrDisplayRow *a=&v->row[i];s[0]=0;
 if(v->tx==(int)i)strcpy(s,"TX");
 else if(!a->enabled)strcpy(s,"OFF");
 else if(v->tx>=0)return; /* no parallel RX asserted during own TX */
 else if(v->rx==(int)i)strcpy(s,"RX");
 else if(a->tone_pending&&a->signal)strcpy(s,"C");
 else if(age&&a->age>=0&&a->age<60)snprintf(s,6,"%02us",(unsigned)a->age);
 else if(age&&a->age>=60&&a->age<3600)snprintf(s,6,"%02um",(unsigned)a->age/60u);
}
static void input_digits(char s[24],const TrDisplayView*v){
 unsigned n=v->n>8?8:v->n;
 if(n)snprintf(s,24,"%0*lu_",(int)n,(unsigned long)(v->digits%100000000u));else copy(s,"_");
}
static const char *root_label(const TrDisplayView *v,unsigned m){
 static const char *const en[]={"SQL","TYPE","STEP","AUTO","SYL","TX LIMIT","POWER","CALIB.","CHANNELS","TM","LED","MIC","DISPLAY","SERVICE"};
 static const char *const ru[]={"ШП","ТИП","ШАГ","AUTO","SYL","ЛИМИТ TX","МОЩНОСТЬ","КАЛИБР.","КАНАЛЫ","ТМ","LED","МИКРОФОН","ЭКРАН","СЕРВИС"};
 #ifdef RT_AIS_UNIFIED
 if(m==TR_MENU_STATUS)return lang(v,"STATUS","СТАТУС");
 if(m==TR_MENU_AIR)return lang(v,"AIR REC","ЗАПИСЬ");
#if TR_FEATURE_TELEMETRY || !defined(RT_AIS_UNIFIED)
 if(m==TR_MENU_EXPERIMENTAL)return lang(v,"EXPERIM.","ЭКСПЕР.");
#endif
 if(m==TR_MENU_SETTLE)return lang(v,"RF SET","ПЕРЕСТР.");
#if TR_FEATURE_TELEMETRY || !defined(RT_AIS_UNIFIED)
 if(m==TR_MENU_CAL)return lang(v,"SQL DET.","ДЕТ. ШП");
#endif
 if(m==TR_MENU_SQL)return lang(v,"RADIO RX","РАДИО RX");
 if(m==TR_MENU_TX)return lang(v,"RADIO TX","РАДИО TX");
#if TR_FEATURE_TELEMETRY || !defined(RT_AIS_UNIFIED)
 if(m==TR_MENU_UART)return lang(v,"TELEMET.","ТЕЛЕМ.");
#endif
 #endif
 return m==TR_MENU_AIS?"AIS":m>=1&&m<=14?lang(v,en[m-1],ru[m-1]):"";
}
static const char *sub_label(const TrDisplayView *v,unsigned m,unsigned i){
 i=tr_menu_setting_id(m,i+1u,v->engineering)-1u;
 static const char *const time_en[]={"SETTLE","WINDOW","HOLD","SQL 0","DEPTH"},*const time_ru[]={"ЗАДЕРЖКА","ОКНО","УДЕРЖ.","ШП 0","ГЛУБИНА"};
#if TR_FEATURE_TELEMETRY || !defined(RT_AIS_UNIFIED)
 static const char *const norm[]={"QBASE","QFAST","GAIN","STABN","STABG","HOLD","ADD","MUTE","UNMUTE","AFMIN","BONUS","AFTIME","RESET","VGAIN","VOFF","MGAIN","MOFF","UGAIN","UOFF","R-RESET"};
#endif
 static const char *const led_en[]={"MODE","PULSE","CYCLE"},*const led_ru[]={"РЕЖИМ","ИМПУЛЬС","ЦИКЛ"};
 static const char *const disp_en[]={"LIGHT","TIME","LANG"},*const disp_ru[]={"СВЕТ","ВРЕМЯ","ЯЗЫК"};
 static const char *const ch_en[]={"NEW","EDIT","DELETE"},*const ch_ru[]={"НОВЫЙ","ПРАВИТЬ","УДАЛИТЬ"};
 switch(m){
 #ifdef RT_AIS_UNIFIED
 case TR_MENU_STATUS:{
#ifdef RT_AIS_MONO
  static const char *const en[]={"DISPATCH","SCAN","AIS","GPS","TIME","SYSTEM","AIS MAP"},*const ru[]={"ДИСПЕТЧ.","РАЗВЕДКА","AIS","GPS","ВРЕМЯ","СИСТЕМА","КАРТА AIS"};
#else
  static const char *const en[]={"DISPATCH","SCAN","AIS","GPS","TIME","RF MS","SYSTEM","AIS A MAP","AIS B MAP"},*const ru[]={"ДИСПЕТЧ.","РАЗВЕДКА","AIS","GPS","ВРЕМЯ","RF МС","СИСТЕМА","КАРТА A","КАРТА B"};
#endif
  return i<TR_STATUS_PAGES?lang(v,en[i],ru[i]):"";}
 case TR_MENU_AIR:{
  static const char *const names[]={"START","FREQ MHz","BLOCKS","ADC HZ","AF MODE","AF GAIN","AF1 GAIN","DAC GAIN","ALC","RF BW","WEAK BW","BW MODE","FM GAIN","HPF 300","LPF 3K","DEEMPH","COMPAND","SETTLE"};
  static const char *const ru[]={"СТАРТ","ЧАСТОТА","БЛОКИ","АЦП ГЦ","РЕЖИМ НЧ","УСИЛ. НЧ","УСИЛ.НЧ1","УС. ЦАП","ALC","ПОЛОСА","ПОЛ.СЛАБ","ШИР. КАН","УСИЛ. ЧМ","ФВЧ 300","ФНЧ 3К","ДЕЭМФАЗА","КОМПАНД.","ЗАДЕРЖКА"};
  _Static_assert(sizeof ru/sizeof *ru==TR_AIR_LAST&&sizeof names/sizeof *names==TR_AIR_LAST,"AIR menu");
  return i<TR_AIR_LAST?lang(v,names[i],ru[i]):"";
 }
 #endif
 #ifdef RT_AIS_LIVE
 case TR_MENU_AIS:{static const char *const en[]={
#ifdef RT_AIS_UNIFIED
 "CH",
#else
 "RX MODE",
#endif
 "SQL (2)","RANGE","AF GAIN"},*const ru[]={
#ifdef RT_AIS_UNIFIED
 "КАНАЛ",
#else
 "ПРИЁМ",
#endif
 "ШП (2)","МАСШТАБ","УСИЛ. НЧ"};return lang(v,en[i],ru[i]);}
#else
 case TR_MENU_AIS:{static const char *const en[]={"BAND","NOISE","FILTER","K-2","K-1","K0","K+1","K+2","RESET"},*const ru[]={"ПОЛОСА","ШУМ","ФИЛЬТР","K-2","K-1","K0","K+1","K+2","СБРОС"};return lang(v,en[i],ru[i]);}
#endif
#if TR_FEATURE_TELEMETRY || !defined(RT_AIS_UNIFIED)
 case TR_MENU_CAL:{
  static const char *const ru[]={"БАЗА ШП","БЫСТР.ШП","УСИЛ. G","СТАБ. N","СТАБ. G","УДЕРЖ.","ДОБАВКА","ЗАКРЫТИЕ","ОТКРЫТИЕ","МИН. НЧ","ДОБ. НЧ","ВРЕМЯ НЧ","СБРОС ШП","V НАКЛОН","V СДВИГ","M НАКЛОН","M СДВИГ","U НАКЛОН","U СДВИГ","СБР.RSSI"};
  return lang(v,norm[i],ru[i]);}
#endif
 case TR_MENU_LED:return lang(v,led_en[i],led_ru[i]);
 case TR_MENU_DISPLAY:return lang(v,disp_en[i],disp_ru[i]);
 case TR_MENU_CHANNELS:return i==3?lang(v,"STEP","ШАГ"):lang(v,ch_en[i],ch_ru[i]);
 case TR_MENU_TX:return root_label(v,tr_menu_field(m,i+1u));
#if TR_FEATURE_TELEMETRY || !defined(RT_AIS_UNIFIED)
 case TR_MENU_UART:
#ifdef RT_AIS_UNIFIED
  if(v->engineering)return i==0?lang(v,"BAUD","СКОРОСТЬ"):i==1?lang(v,"RAD LOG","ОКНА РАД"):i==2?lang(v,"AIS LOG","ОКНА AIS"):lang(v,"AIR REC","ЗАПИСЬ");
#endif
  return i?"UART":lang(v,"MODE","РЕЖИМ");
#endif
 case TR_MENU_SQL:
#ifdef RT_AIS_UNIFIED
 return i==2?lang(v,"AF GAIN","УСИЛ. НЧ"):i?lang(v,"MODE (3)","РЕЖ (3)"):lang(v,"LEVEL","ПОРОГ ШП");
#else
 return i?lang(v,"MODE","РЕЖИМ"):lang(v,"LEVEL","ПОРОГ ШП");
#endif
 default:return lang(v,time_en[i],time_ru[i]);
 }
}
static void value(char b[24],const TrDisplayView *v,unsigned m,unsigned sub,bool edit){
 static const uint32_t steps[]={2500,5000,6250,10000,12500,25000,50000,100000};
 sub=tr_menu_setting_id(m,sub,v->engineering);
 unsigned field=tr_menu_field(m,sub);if(field!=m){m=field;sub=0;}
 int32_t n=0;const char *unit="",*word=0;
 bool syl=m==TR_MENU_SYL;
#ifdef RT_AIS_UNIFIED
 if(m==TR_MENU_SETTLE){snprintf(b,24,"%ld ms",(long)(edit?v->menu_value:v->settle_ms));return;}
#if TR_FEATURE_TELEMETRY || !defined(RT_AIS_UNIFIED)
 if(m==TR_MENU_UART&&v->engineering&&sub){
  if(sub==1)snprintf(b,24,"%lu",(unsigned long)tr_uart_baud(edit?(unsigned)v->menu_value:v->baud_index));
  else if(sub==4)copy(b,">");
  else {
   bool on=edit?v->menu_value!=0:sub==2?v->diag_mode==TR_DIAG_WINDOWS:v->ais_log;
   copy(b,on?lang(v,"ON","ВКЛ"):lang(v,"OFF","ВЫКЛ"));
  }
  return;
 }
#endif
 if(m==TR_MENU_AIR&&sub){
  n=edit?v->menu_value:tr_air_get(&v->air,sub);
  if(sub==TR_AIR_START){
   static const char *const st[]={"START","WAIT","REC","DUMP","DONE","ERROR"};
   unsigned status=v->air_status<=AIR_ERROR?v->air_status:AIR_ERROR;
   if(status==AIR_ERROR&&v->air_error)snprintf(b,24,"E%03X",(unsigned)v->air_error);
   else if(status)snprintf(b,24,"%s %u",st[status],v->air_sent);
   else snprintf(b,24,"%u %s",v->air_capacity,lang(v,"SAMP","ОТСЧ"));
   return;
  }
  if(sub==TR_AIR_FREQ){if(edit&&v->n)input_digits(b,v);else freq(b,(uint32_t)n);return;}
  if(sub==TR_AIR_RATE&&n>=1&&n<=5){unsigned d=(75000000u+4800u*(unsigned)n)/(9600u*(unsigned)n);snprintf(b,24,"%ux %u",(unsigned)n,(75000000u+d/2u)/d);return;}
  if(sub==TR_AIR_MODE&&n>=0&&n<=2){copy(b,((const char*[]){"DISC","FM AF","AM AF"})[n]);return;}
  if(sub==TR_AIR_GAIN1){snprintf(b,24,"%ld dB",-6L*n);return;}
  if(sub==TR_AIR_GAIN||sub==TR_AIR_FMGAIN){snprintf(b,24,"%+ld dB",(long)n*(sub==TR_AIR_FMGAIN?6:1));return;}
  if(sub==TR_AIR_BW||sub==TR_AIR_WEAK){
   static const unsigned hz[]={1700,2000,2500,3000,3750,4000,4250,4500};
   if(n>=0&&n<=7){unsigned z=hz[n]*(v->air.bwmode==2?2u:1u);snprintf(b,24,"%u.%02u kHz",z/1000u,z%1000u/10u);return;}
  }
  if(sub==TR_AIR_BWMODE&&n>=0&&n<=2){copy(b,((const char*[]){"12.5 kHz","6.25 kHz","25 kHz"})[n]);return;}
  if(sub==TR_AIR_ALC||sub==TR_AIR_HPF||sub==TR_AIR_LPF||sub==TR_AIR_DEEMPH||sub==TR_AIR_COMP){copy(b,n?"ON":"OFF");return;}
  if(sub==TR_AIR_SETTLE)unit="ms";
  snprintf(b,24,"%ld%s%s",(long)n,*unit?" ":"",unit);return;
 }
#endif
 if(sub&&(m==TR_MENU_AUTO||syl)){
  unsigned a[]={syl?v->syl_settle_ms:v->settle_ms,syl?v->syl_window_ms:v->window_ms,syl?v->syl_hang_ms:v->auto_hang_ms,syl?v->syl_zero_s:v->auto_zero_s,syl?v->syl_evidence:v->evidence};
  n=(int32_t)a[sub-1];unit=sub==4?"s":sub==5?"":"ms";
 }else if(sub&&m==TR_MENU_AIS){
#ifdef RT_AIS_LIVE
 n=tr_ais_live_setting(&v->ais,sub);
#else
 n=tr_ais_setting(&v->ais,sub);
#endif
 }
#if TR_FEATURE_TELEMETRY || !defined(RT_AIS_UNIFIED)
else if(sub&&m==TR_MENU_CAL){
  if(sub>=14&&sub<=19){unsigned j=(sub-14)/2;n=sub%2?v->rssi_cal[j].anchor:v->rssi_cal[j].slope;}
  else if(sub!=13&&sub!=20)n=tr_sql_cal_get(&v->sql_cal,sub-1);
 }
#endif
else if(sub&&m==TR_MENU_LED){n=sub==1?v->led_mode:sub==2?v->led_pulse:v->led_cycle;unit=sub==2?"ms":"";}
 else if(sub&&m==TR_MENU_DISPLAY){n=sub==1?v->signal_light:sub==2?v->light_time:v->language;unit=sub==2?"s":"";}
#if TR_FEATURE_TELEMETRY || !defined(RT_AIS_UNIFIED)
 else if(sub&&m==TR_MENU_UART)n=sub==1?v->diag_mode:v->baud_index;
#endif
 else if(m==TR_MENU_SQL)n=sub==TR_SQL_MENU_DAC?v->rx_dac_gain:sub==TR_SQL_MENU_MODE?v->syl:v->sql_default;
 else if(!sub&&m==TR_MENU_TYPE)n=v->syl;
 else if(!sub&&m==TR_MENU_STEP){while(n<7&&steps[n]!=v->step_hz)n++;unit="Hz";}
 else if(!sub&&m==TR_MENU_TOT){n=v->tot_s;unit="s";}
 else if(!sub&&m==TR_MENU_POWER)n=v->default_power;
 else if(!sub&&m==TR_MENU_MIC)n=v->mic_level;
 else {copy(b,">");return;}
 if(edit)n=v->menu_value;
#ifdef RT_AIS_LIVE
 if(m==TR_MENU_AIS&&sub){
  static const char *const modes[]={"A","B"
#ifndef RT_AIS_MONO
  ,"SMART"
#endif
  };
  static const char *const ranges[]={"0.25 NM","0.5 NM","1 NM","2 NM","3 NM","4 NM","5 NM","10 NM","20 NM","AUTO"};
  if(sub==TR_AIS_LIVE_MENU_RX)word=modes[tr_ais_rx_normalize((unsigned)n)];
  else if(sub==TR_AIS_LIVE_MENU_GAIN){static const char *const gain[]={"+0 dB","+6 dB","+12 dB","+18 dB","+24 dB"};word=gain[(unsigned)n<=TR_AIS_GAIN_24?(unsigned)n:TR_AIS_GAIN_DEFAULT];}
  else if(sub==TR_AIS_LIVE_MENU_RANGE)word=ranges[(unsigned)n<=TR_AIS_RANGE_AUTO?(unsigned)n:TR_AIS_RANGE_AUTO];
 }
#else
 if(m==TR_MENU_AIS&&sub){if(sub==TR_AIS_MENU_BAND)word=n?"WIDE":"NARROW";else if(sub==TR_AIS_MENU_FILTER)word=n?"ON":"OFF";else if(sub==TR_AIS_MENU_NOISE&&!n)word="OFF";else if(sub==TR_AIS_MENU_RESET)word=n?"YES":"NO";}
#endif
#if TR_FEATURE_TELEMETRY || !defined(RT_AIS_UNIFIED)
 if(sub&&m==TR_MENU_CAL){if(sub>=3&&sub<=5){n*=5;unit="%";}else if(sub==6)unit="%";else if(sub==8||sub==9)unit="ms";else if(sub==12){n*=50;unit="ms";}else if(sub==13||sub==20)word=n?"YES":"NO";else if(sub>=14&&sub<=19)unit=sub%2?"dBm":"0.01dB";}
#endif
 if(sub==1&&m==TR_MENU_LED)word=n==1?"NORMAL":n==2?"CODE":"OFF";
 if(sub==1&&m==TR_MENU_DISPLAY)word=n?"ON":"OFF";
 if(sub==3&&m==TR_MENU_DISPLAY)word=n?"EN":"RU";
#if TR_FEATURE_TELEMETRY || !defined(RT_AIS_UNIFIED)
 if(sub&&m==TR_MENU_UART){if(sub==1)word=(edit?n==1:n==TR_DIAG_WINDOWS)?"WINDOWS":"OFF";else n=(int32_t)tr_uart_baud((unsigned)n);}
#endif
 if((m==TR_MENU_SQL&&sub==TR_SQL_MENU_MODE)||(!sub&&m==TR_MENU_TYPE))word=n?"SYL":"AUTO";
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
 if(i==0){if(active){memcpy(b,e->field,TR_USER_NAME_MAX);b[TR_USER_NAME_MAX]=0;if(e->stage==2&&e->pos<TR_USER_NAME_MAX)b[e->pos]=(char)e->symbol;}else short_name(b,e->draft.name);}
 else if(i<=2){if(active){char n[9];memcpy(n,e->field,8);n[8]=0;if(e->stage==2&&e->pos<8)n[e->pos]=(char)e->symbol;snprintf(b,24,"%.3s.%.5s",n,n+3);}else freq(b,i==1?e->draft.rx_hz:e->draft.tx_hz);}
 else if(i==3){unsigned m=active?e->value:e->draft.mod;copy(b,mods[m<3?m:0]);}
 else if(i==4||i==5){unsigned t=active?e->type:i==4?e->draft.rx_type:e->draft.tx_type;unsigned c=active?e->code:i==4?e->draft.rx_code:e->draft.tx_code;
  if(active&&e->stage==1)copy(b,t==1?"CTCSS":t==2?"DCS-N":t==3?"DCS-I":"OFF");else css(b,t,c);}
 else if(i==6){unsigned n=active?e->value:e->draft.roger;if(n)snprintf(b,24,"%u",n);else copy(b,"OFF");}
 else copy(b,active&&!e->value?"NO":"YES");
}
static unsigned visible_top(unsigned top,unsigned index,unsigned count,unsigned page){
 unsigned max=count>page?count-page:0;
 if(top>max)top=max;
 if(index<top)top=index;
 if(index>=top+page)top=index-page+1u;
 return top>max?max:top;
}
static void menu_model(Ui *a,unsigned kind){
 memset(a,0,sizeof *a);a->kind=(uint8_t)kind;a->bg=BG;a->fg=WHITE;
}
static void select_model(Ui *a,unsigned sel){
 a->selected=(uint8_t)sel;
 if(sel)a->bg=(a->kind==UI_MENU_LEFT||a->kind==UI_MENU_VALUE||a->kind==UI_MENU_PREVIEW||a->kind==UI_MENU_CHANNEL)?LIST_SELECTED_BG:SELECT_BG;
}
static int menu_rows(const TrDisplayView *v){
 static const char *const fields_en[]={"NAME","RX","TX","MOD","RX CODE","TX CODE","ROGER","SAVE"},*const fields_ru[]={"ИМЯ","RX","TX","MOD","КОД RX","КОД TX","ROGER","СОХРАН."};
 unsigned m=v->menu,sub=v->submenu,total=tr_menu_children_context(m,v->engineering);
 if(sub>total)sub=0;
 unsigned count;const uint8_t *order=tr_menu_order(v->engineering,&count);
 unsigned index=tr_menu_index((uint8_t)m,order,count);
 unsigned top=sub?visible_top(0,sub-1u,total,MENU_ROWS-1u):visible_top(0,index,count,MENU_ROWS);
 const TrChannelEditor *e=&v->channel_editor;
 unsigned field=e->item<8?e->item:0u,editor_top=0;
 for(unsigned row=0;row<MENU_ROWS;row++){
  Ui l,r;menu_model(&l,UI_MENU_LEFT);menu_model(&r,UI_MENU_PREVIEW);
  if(v->engineering_warning){
   if(!row){copy(l.line1,root_label(v,TR_MENU_ENGINEERING));l.fg=SELECT_EDGE;}
   if(row==1){r.fg=EDIT_EDGE;copy(r.line2,lang(v,"CAUTION","ВНИМАНИЕ"));}
   if(row==2){copy(r.line2,lang(v,"RX SETUP","ПРИЁМНИК"));}
  }else if(v->channel_open){
   unsigned item=editor_top+row;
   copy(l.line1,lang(v,fields_en[item],fields_ru[item]));
   bool selected=item==field;
   if(selected)select_model(&l,1);
   /* All visible fields have the corresponding value on the same row. */
   r.kind=UI_MENU_VALUE;editor_value(r.line2,e,item);
   if(item==2){
    int32_t shift=tr_ce_shift(e);
    if(!shift)copy(l.line2,"SIMPLEX");else snprintf(l.line2,24,"%+ld kHz",(long)(shift/1000));
   }
   if(selected&&e->stage){
    select_model(&r,2);
    if(field<=2&&e->pos<tr_ce_width(e))r.cursor=(uint8_t)(1u+e->pos+(field&&e->pos>=3));
    if(item==0)copy(l.line2,lang(v,"HOLD M","M ДОЛГО"));
   }
  }else if(sub){
   if(!row){copy(l.line1,root_label(v,m));l.fg=SELECT_EDGE;
#ifdef RT_AIS_UNIFIED
    if(m==TR_MENU_AUTO||m==TR_MENU_SYL)snprintf(r.line2,24,"FR %u ms",5u+v->settle_ms+(m==TR_MENU_AUTO?v->window_ms:v->syl_window_ms));
    if(m==TR_MENU_AIR){
     if(v->air_status>=AIR_WAIT&&v->air_status<=AIR_EXPORT)copy(l.line2,"RX OFF");
     if(v->air.rate)snprintf(r.line2,24,"%u ms",((unsigned)v->air_capacity*1000u)/(9600u*v->air.rate));
    }
#endif
   }
   else if(top+row-1u<total){
    unsigned child=top+row;copy(l.line1,sub_label(v,m,child-1u));
    if(child==sub)select_model(&l,1);
    /* Channels is an action list, not three copies of the active label. */
    if(m!=TR_MENU_CHANNELS||child==4){
     r.kind=UI_MENU_VALUE;value(r.line2,v,m,child,v->menu_edit&&child==sub);
     if(child==sub&&v->menu_edit)select_model(&r,2);
    }
   }
   if(m==TR_MENU_CHANNELS){
    if(sub==4&&row){}
    else if(!row){r.kind=UI_MENU_VALUE;snprintf(r.line2,24,"%u/%u",(unsigned)v->user_count,(unsigned)TR_USER_MAX);}
    else if(v->channel_delete){
     if(row==sub){r.kind=UI_MENU_VALUE;copy(r.line2,lang(v,"DELETE?","УДАЛИТЬ?"));select_model(&r,2);}
     else if(row==sub+1u){r.kind=UI_MENU_VALUE;short_name(r.line2,v->list_name);select_model(&r,2);}
    }else if(sub==1){
     if(row==1&&v->user_count>=TR_USER_MAX){copy(r.line2,lang(v,"FULL","ПОЛНО"));r.fg=EDIT_EDGE;}
    }else if((row-1u)/2u<v->list_count){
     unsigned i=(row-1u)/2u;
     if(row%2u){r.kind=UI_MENU_VALUE;short_name(r.line2,v->list_names[i]);}
     else {r.kind=UI_MENU_PREVIEW;freq(r.line2,v->list_hz[i]);}
     if(v->channel_list&&v->channel_cursor==v->list_top+i+1u)select_model(&r,1);
    }else if(row==sub&&!v->list_count)copy(r.line2,lang(v,"EMPTY","ПУСТО"));
   }
  }else{
   if(top+row<count){
    unsigned item=order[top+row];copy(l.line1,root_label(v,item));if(item==m)select_model(&l,1);
   }
   if(total||m==TR_MENU_ENGINEERING||m==TR_MENU_EXPERIMENTAL){
    /* Root previews are the children, each once, before entering them. */
    unsigned n=total;const uint8_t *preview=0;
    if(m==TR_MENU_ENGINEERING)preview=tr_menu_order(1,&n);
    if(m==TR_MENU_EXPERIMENTAL)preview=tr_menu_order(2,&n);
    if(row<n){
     copy(r.line2,preview?root_label(v,preview[row]):sub_label(v,m,row));
     if(row==MENU_ROWS-1u&&n>MENU_ROWS)snprintf(r.line2,24,"+%u",n-row);
    }
   }else if(top+row==index){
    r.kind=UI_MENU_VALUE;value(r.line2,v,m,0,v->menu_edit);
    if(v->menu_edit)select_model(&r,2);
   }
  }
  uint16_t y=(uint16_t)(MENU_Y+row*MENU_H);
  if(submit(6+row,(lcdq_rect){4,y,MENU_LEFT,MENU_H},&l)||
     submit(14+row,(lcdq_rect){MENU_RIGHT_X,y,MENU_RIGHT_W,MENU_H},&r))return -1;
 }
 return 0;
}
static void received(char out[8],const TrDisplayView*v){
 unsigned i=v->selected<3?v->selected:0;
 if(!v->diagnostic)for(unsigned j=0;j<3;j++)if(v->row[j].tone_pending&&v->row[j].signal){i=j;break;}
 const TrDisplayRow*a=&v->row[i];out[0]=0;
 if(v->tx>=0||v->notice||v->locked)return;
 if(a->received_type==1&&a->received_code<50){
  unsigned hz=CTCSS_Options[a->received_code];snprintf(out,8,"%u.%u",hz/10,hz%10);
 }else if(a->received_type>=2&&a->received_type<=3&&a->received_code<104)
  snprintf(out,8,"D%03o%c",(unsigned)DCS_Options[a->received_code]&0777u,a->received_type==2?'N':'I');
}
int rt_tmr_ui_tx_status(RtTmrUi *u,bool active){
 if(!u->scene||(u->tx_known&&u->tx_active==active))return 0;
 uint8_t state=active?1:0;
 if(safe_zone(25,(lcdq_rect){RT_UI_TX_X,0,32,STATUS_ROW_H},&state,1))return -1;
 bsp_panel_priority(25);u->tx_known=true;u->tx_active=active;return 0;
}
static uint8_t rssi_level(const TrDisplayView*v,unsigned i){
 unsigned strength=v->row[i].enabled&&v->tx<0?v->row[i].strength:0u;
 if(strength>100u)strength=100u;
 return (uint8_t)((strength+24u)/25u); /* V3 thresholds >0,25,50,75 */
}
static int voice_card(const TrDisplayView*v,bool detail,unsigned i){
 const TrDisplayRow*a=&v->row[i];
 Ui m={0};m.kind=detail?UI_LEFT:UI_ALL;m.fg=WHITE;m.bg=BG;
 bool tx=v->tx==(int)i,rx=v->tx<0&&a->enabled&&v->rx==(int)i;
 if(tx){m.fg=v->menu_blink?WHITE:0xfbcdu;m.bg=v->menu_blink?TX_BG:BG;}
 else if(rx){m.fg=RX_GREEN;m.bg=RX_BG;}
 else if(!a->enabled)m.fg=MUTED;
 if(i==v->selected)select_model(&m,v->station_control||v->edit?2u:1u);
 m.cursor=(uint8_t)('A'+i);
 if(detail){
  if(a->mode==TR_DIRECT)copy(m.line1,plan(v,a->mode));
  else if(a->mode==TR_MEMORY){short_name(m.line1,a->name);const char *end=m.line1;for(unsigned k=0;k<3u&&*end;k++)(void)codepoint(&end);m.line1[end-m.line1]=0;}
  else snprintf(m.line1,24,"%c%u",a->mode==TR_MARINE?'M':a->mode==TR_RIVER?'R':'A',(unsigned)a->channel%10000u);
  state(m.line2,v,i,true);
 }else{
  source_label(m.line1,v,a,tx);
  if(a->mode!=TR_DIRECT)m.strength=1; /* same full 4x4 plan/name font */
  copy(m.line2,mod(a));
  state(m.line2+14,v,i,true);
  snprintf(m.line2+18,6,"S%u",a->sql_level>9?9u:(unsigned)a->sql_level);
  if(v->edit&&i==v->selected){
   input_digits(m.line1,v);memset(m.line2,0,sizeof m.line2);
   copy(m.line2,lang(v,v->edit==2?"FREQUENCY":"CHANNEL",v->edit==2?"ЧАСТОТА":"КАНАЛ"));
   m.strength=2;select_model(&m,2);
  }
 }
 const uint16_t y=CONTENT_Y+i*CARD_H,w=detail?RT_UI_DETAIL_X-8u:RT_UI_W-8u;
 const unsigned rssi_w=detail?RSSI_W:RSSI_ALL_W;
 m.top=y;m.height=CARD_H;
 Ui f={0};f.bg=m.bg;f.selected=m.selected;
 if(detail){
  if(safe_zone(i+2,(lcdq_rect){4,y,w,CARD_H-RSSI_H},&m,sizeof m))return -1;
  f.kind=10;
  if(submit(19+i,(lcdq_rect){4,y+CARD_H-RSSI_H,w-rssi_w,RSSI_H},&f))return -1;
 }else{
  if(v->language)m.strength|=4u;
  if(safe_zone(i+2,(lcdq_rect){4,y,w-rssi_w,CARD_H},&m,sizeof m))return -1;
  f.kind=UI_ALL_EDGE;
  if(submit(19+i,(lcdq_rect){4+w-rssi_w,y,rssi_w,CARD_H-RSSI_H},&f))return -1;
 }
 f.kind=11;f.strength=rssi_level(v,i);
 return submit(16+i,(lcdq_rect){4+w-rssi_w,y+CARD_H-RSSI_H,rssi_w,RSSI_H},&f);
}
static int detail_right(const TrDisplayView*v,bool tx_available){
 unsigned i=v->tx>=0&&v->tx<3?(unsigned)v->tx:v->selected<3?v->selected:0;
 const TrDisplayRow*a=&v->row[i];Ui m={0};m.bg=BG;m.fg=WHITE;m.kind=UI_HEAD;
 if(a->mode==TR_DIRECT)copy(m.line1,plan(v,a->mode)); /* frequency is large in the next row */
 else source_label(m.line1,v,a,v->tx==(int)i);
 snprintf(m.line2,24,"%c %s",(char)('A'+i),v->tx==(int)i?"TX":v->rx==(int)i?"RX":"");
 if(submit(6,(lcdq_rect){RT_UI_DETAIL_X,CONTENT_Y,RT_UI_W-RT_UI_DETAIL_X-60u,36},&m))return -1;
 memset(&m,0,sizeof m);m.bg=BG;m.fg=WHITE;m.kind=UI_DBM;
 if(v->tx<0&&a->enabled&&a->dbm_valid&&a->dbm>=-999&&a->dbm<=0)snprintf(m.line1,24,"~%d",(int)a->dbm);
 else copy(m.line1,"----");
 if(v->tx<0&&a->enabled&&a->rssi_valid)snprintf(m.line2,24,"RAW %u",a->rssi_raw);else copy(m.line2,"RAW --");
 if(submit(26,(lcdq_rect){RT_UI_W-60u,CONTENT_Y,60,36},&m))return -1;
 bool duplex=a->tx_hz&&a->tx_hz!=a->hz&&a->mod!=TR_AM;
 memset(&m,0,sizeof m);m.bg=BG;m.fg=WHITE;m.kind=UI_FREQ;
 if(v->edit){input_digits(m.line1,v);copy(m.line2,lang(v,v->edit==2?"FREQUENCY":"CHANNEL",v->edit==2?"ЧАСТОТА":"КАНАЛ"));select_model(&m,2);}
 else{freq(m.line1,a->hz);copy(m.line2,duplex?"RX":"");if(v->station_control)select_model(&m,2);}
 if(submit(7,(lcdq_rect){RT_UI_DETAIL_X,72,RT_UI_W-RT_UI_DETAIL_X,40},&m))return -1;
 memset(&m,0,sizeof m);m.bg=BG;m.fg=WHITE;m.kind=UI_FREQ;
 if(!v->edit){
  if(duplex){freq(m.line1,a->tx_hz);copy(m.line2,v->tx==(int)i?"TX ACTIVE":tx_available?"TX":"TX LOCK");if(v->tx==(int)i)m.fg=0xfbcdu;}
  else copy(m.line1,a->mod==TR_AM||!a->tx_hz?"RX ONLY":"SIMPLEX");
 }
 if(submit(24,(lcdq_rect){RT_UI_DETAIL_X,112,RT_UI_W-RT_UI_DETAIL_X,40},&m))return -1;
 memset(&m,0,sizeof m);m.kind=UI_META;m.bg=BG;m.fg=WHITE;char st[6];state(st,v,i,true);
 snprintf(m.line1,24,"%s S%u %s",mod(a),a->sql_level>9?9u:(unsigned)a->sql_level,st);
 if(submit(12,(lcdq_rect){RT_UI_DETAIL_X,152,RT_UI_W-RT_UI_DETAIL_X,18},&m))return -1;
 memset(m.line1,0,sizeof m.line1);
 if(a->mode==TR_MEMORY){
  char code[24];css(code,a->rx_type,a->rx_code);snprintf(m.line1,24,"R: %.18s",code);
  if(v->edit||v->station_control){css(code,a->tx_type,a->tx_code);snprintf(m.line2,24,"T: %.18s",code);}
 }
 if(submit(13,(lcdq_rect){RT_UI_DETAIL_X,170,RT_UI_W-RT_UI_DETAIL_X,22},&m))return -1;
 memset(m.line1,0,sizeof m.line1);memset(m.line2,0,sizeof m.line2);
 if(v->edit||v->station_control){m.kind=UI_HINTS;copy(m.line1,lang(v,"OK","ОК"));copy(m.line2,lang(v,"CANCEL","ОТМЕНА"));}
 else if(a->mode==TR_MEMORY){char code[24];css(code,a->tx_type,a->tx_code);snprintf(m.line1,24,"T: %.18s",code);}
 return submit(14,(lcdq_rect){RT_UI_DETAIL_X,192,RT_UI_W-RT_UI_DETAIL_X,24},&m);
}
#ifdef RT_AIS_LIVE
static int live_footer(RtTmrUi*,RtTmrAis*,bool);
#endif
static int status_rows(RtTmrUi*u,const TrDisplayView*v,bool fault,bool tx_available,bool menu,bool ais_page){
 Ui m={0};m.bg=BG;m.kind=UI_HEADER;
 bool ais_only=false;
#ifdef RT_AIS_UNIFIED
 ais_only=u->tmr_rx_off&&!u->ais_rx_off;
#endif
 unsigned count=0;for(unsigned i=0;i<3;i++)count+=v->row[i].enabled?1u:0u;
 const char*notice=fault?"RFERR":
 #ifdef RT_AIS_UNIFIED
 u->tmr_rx_off&&u->ais_rx_off?"RXOFF":
 #endif
 v->notice==1?"SAVED":v->notice==2?"ERR":!tx_available&&!ais_only?"NO TX":v->locked?"LOCK":
 #ifdef RT_AIS_UNIFIED
 !u->ais_rx_off&&u->ais_fault?"A ERR":!u->ais_rx_off&&u->ais_diag?"A DBG":
 u->ais_store&&u->ais_store->survival.mode==RT_SURV_WATCH?"SURV":

 #endif
 "";
 snprintf(m.line1,4,"%u/3",count%4u);
 snprintf(m.line1+4,5,"%s",v->power==TR_HIGH?"HI":v->power==TR_MID?"MID":"LOW");
 snprintf(m.line1+9,5,"%s",v->syl?"SYL":"AUTO");
#ifdef RT_AIS_LIVE
 if((ais_page||ais_only)&&u->ais_store){
  const RtTmrAis*a=u->ais_store;
  const char*rx=tr_ais_rx_normalize(a->settings.rx_mode)==TR_AIS_RX_A?"A":tr_ais_rx_normalize(a->settings.rx_mode)==TR_AIS_RX_B?"B":a->smart.active?"SM":"SM?";
  m.cursor=1;m.fg=WHITE;
  #ifdef RT_AIS_UNIFIED
  if(u->ais_rx_off)snprintf(m.line1,24,"AIS RX OFF");
  else
#endif
  if(a->fault){snprintf(m.line1,24,"AIS ERR%u",a->fault_code);m.fg=TX_RED;}
#ifdef RT_AIS_UNIFIED
  else if(ais_only){snprintf(m.line1,24,"TMR RX OFF");}
  else {
   const char *power=v->power==TR_HIGH?"H":v->power==TR_MID?"M":"L";
   char slot=(char)('A'+(v->rx>=0&&v->rx<3?(unsigned)v->rx:v->selected%3u));
   const char *state=u->ais_diag?"DBG":u->ais_paused?"PAUS":rx;
   snprintf(m.line1,24,"%s%c %s %s",v->rx>=0&&v->rx<3?"RX":"S",slot,power,state);
  }
#else
  else if(a->capture)snprintf(m.line1,24,"%c %s S%u",a->schedule.channel?'B':'A',a->settings.rx_mode==TR_AIS_RX_SMART?rx:"FIX",a->settings.sql%10u);
  else snprintf(m.line1,24,"%s SCAN S%u",rx,a->settings.sql%10u);
#endif
 }
#else
 (void)ais_page;
#endif
 if(submit(1,(lcdq_rect){0,0,RT_UI_NOTICE_X,STATUS_ROW_H},&m))return -1;
 memset(&m,0,sizeof m);m.bg=BG;m.kind=UI_NOTICE;
 copy(m.line1,notice);
 m.fg=fault?TX_RED:v->notice==1?RX_GREEN:v->notice==2?TX_RED:!tx_available&&!ais_only?EDIT_EDGE:v->locked?EDIT_EDGE:WHITE;
 if(!*notice&&u->battery_valid&&u->battery_dv>=40u&&u->battery_dv<=90u){
  unsigned dv=u->battery_dv;
  snprintf(m.line1,24,"%s%u.%uV",v->tx>=0?"~":"",dv/10u,dv%10u);
  m.fg=dv<69u?EDIT_EDGE:WHITE;
 }
 if(submit(22,(lcdq_rect){RT_UI_NOTICE_X,0,60,STATUS_ROW_H},&m))return -1;
 memset(&m,0,sizeof m);m.bg=BG;m.kind=UI_NAV_STATUS;
 copy(m.line1,"GPS");
 m.fg=u->gps_state==3?RX_GREEN:u->gps_state==1?EDIT_EDGE:u->gps_state==2?TX_RED:0;
 if(ais_only)copy(m.line2,"RXOFF");
 else if(!menu)received(m.line2,v);
 #ifdef RT_AIS_UNIFIED
 m.cursor=u->rx_shared?u->rx_shared->mode:ais_only?2u:u->ais_rx_off?3u:1u;
 m.strength=u->ais_rx_off?0u:(u->ais_fault||(u->ais_store&&u->ais_store->fault)?2u:u->ais_paused||u->ais_diag?3u:1u);
 #ifdef RT_AIS_MONO
 if(u->ais_rx_off||!u->ais_store){rt_ais_rate_reset(&u->ais_rate);memcpy(m.line1+4,"--",3);}
 else {
  const RtTmrAis*a=u->ais_store;
  rt_ais_rate_format(m.line1+4,rt_ais_rate_update(&u->ais_rate,u->now,a->frames[0]+a->frames[1]));
 }
 #endif
 #endif
 if(submit(30,(lcdq_rect){0,STATUS_ROW_H,RT_UI_BATT_X,STATUS_ROW_H},&m))return -1;
 memset(&m,0,sizeof m);m.bg=BG;m.kind=UI_BATTERY;
 m.strength=u->battery_valid?(v->battery>4?4:v->battery):255u;
 if(submit(31,(lcdq_rect){RT_UI_BATT_X,STATUS_ROW_H,36,STATUS_ROW_H},&m))return -1;
 if(!u->tx_known&&rt_tmr_ui_tx_status(u,v->tx>=0))return -1;
 return 0;
}
#ifdef RT_AIS_UNIFIED
/* Read-only native TFT screen; all text is copied into bounded stripe models.
 * No pointer to scratch analysis survives rendering. */
static __attribute__((noinline,noclone)) void status_count(char *b,size_t n,uint64_t v){
 const char *suffix="";
 if(v>=1000000000u){v/=1000000000u;suffix="G";}
 else if(v>=1000000u){v/=1000000u;suffix="M";}
 else if(v>=10000u){v/=1000u;suffix="k";}
 if(!n)return;
 char rev[10];unsigned k=0,u=(unsigned)v;
 do{rev[k++]=(char)('0'+u%10u);u/=10u;}while(u);
 size_t used=0;while(k&&used+1u<n)b[used++]=rev[--k];
 if(!k&&*suffix&&used+1u<n)b[used++]=*suffix;
 b[used]=0;
}
static __attribute__((noinline,noclone)) void status_signed(char*b,size_t n,int32_t value){
 if(!n)return;
 if(value<0){if(n==1){*b=0;return;}*b++='-';--n;}
 status_count(b,n,(uint32_t)(value<0?-(int64_t)value:value));
}
static __attribute__((noinline,noclone)) void status_join(char*b,size_t n,const char*x,const char*sep,const char*y){
 if(!n)return;
 size_t u=0;
 const char*parts[3]={x,sep,y};
 for(unsigned i=0;i<3;i++)for(const char*p=parts[i];*p&&u+1u<n;p++)b[u++]=*p;
 b[u]=0;
}
static __attribute__((noinline,noclone)) void status_pair(char *b,size_t n,uint32_t a,uint32_t c){
 char x[12],y[12];status_count(x,sizeof x,a);status_count(y,sizeof y,c);
 status_join(b,n,x,"/",y);
}
static __attribute__((noinline,noclone)) void status_phase_pair(char*b,size_t n,int32_t signed_value,uint32_t unsigned_value){
 char x[12],y[12];status_signed(x,sizeof x,signed_value);status_count(y,sizeof y,unsigned_value);
 status_join(b,n,x,"/",y);
}
static __attribute__((noinline,noclone)) void status_seconds(char*b,size_t n,uint32_t ms){
 char x[12];status_count(x,sizeof x,ms/1000u);status_join(b,n,x," s","");
}
static __attribute__((noinline,noclone)) void status_ms(char*b,size_t n,uint32_t us){
 if(us<99950u){unsigned d=(us+50u)/100u;snprintf(b,n,"%u.%u",d/10u,d%10u);}
 else status_count(b,n,us/1000u);
}
static __attribute__((noinline,noclone)) int status_scene(RtTmrUi*u,const TrDisplayView*v,bool fault,bool tx_available,int scene){
 if(u->scene!=scene){int e=bsp_panel_scene(render,0);if(e)return e;
  bool first=!u->scene;u->scene=scene;u->tx_known=false;
  if(first&&scene_background(true))return -1;
  Ui blank={0};blank.kind=6;
  if(submit(23,(lcdq_rect){0,STATUS_H,RT_UI_W,4},&blank))return -1;
 }
 if(status_rows(u,v,fault,tx_available,false,!u->ais_rx_off))return -1;
 return 0;
}
static int heat_screen(RtTmrUi*u,const TrDisplayView*v,bool fault,bool tx_available){
 int ready=status_scene(u,v,fault,tx_available,17);if(ready)return ready<0?ready:0;
 const RtRxUnified*r=u->rx_shared;
#ifdef RT_AIS_MONO
 unsigned q=rt_rx_scan_selected(r);
#else
 unsigned q=v->submenu==TR_STATUS_HEAT_B;
#endif
 const RtTimeSync*ts=u->ais_store?u->ais_store->smart.time:0;
 unsigned fraction=ts?(unsigned)(ts->mono>>(RT_RX_AGE_SHIFT-5u))&31u:0u;
 Ui head={0};head.kind=UI_STATUS_ROW;head.bg=BG;head.fg=SELECT_EDGE;
#ifdef RT_AIS_MONO
 copy(head.line1,q?lang(v,"AIS B MAP","КАРТА B"):lang(v,"AIS A MAP","КАРТА A"));
#else
 copy(head.line1,sub_label(v,TR_MENU_STATUS,v->submenu-1u));
#endif
 snprintf(head.line2,sizeof head.line2,"%u/%u",v->submenu,TR_STATUS_PAGES);
 if(submit(14,(lcdq_rect){0,MENU_Y,RT_UI_W,MENU_H},&head))return -1;
 /* Ephemeral 94-byte bitmap, one pass over MMSI records per frame. */
 uint8_t live[(RT_RX_ZONES_PER_MIN+7u)/8u]={0};
 bool active=r&&r->mode!=RT_RX_MODE_TMR&&r->scan_active;
 if(active&&u->ais_store){
  unsigned first=1u+q*RT_RX_ZONES_PER_MIN;
  for(unsigned i=0;i<RT_NAV_CAP;i++){
   const RtAisRecord*a=&u->ais_store->store.records[i];
   if(!a->mmsi||u->now-a->last_rx_ms>RT_TARGET_AGE_MS||a->last_zone<first)continue;
   unsigned k=a->last_zone-first;
   if(k<RT_RX_ZONES_PER_MIN)live[k>>3]|=(uint8_t)(1u<<(k&7u));
  }
 }
 for(unsigned row=0;row<HEAT_ROWS;row+=HEAT_GROUP){
  Ui m={0};m.kind=UI_HEAT;m.bg=BG;m.strength=(uint8_t)fraction;uint8_t *packed=(uint8_t*)&m;
  unsigned rows=HEAT_ROWS-row;if(rows>HEAT_GROUP)rows=HEAT_GROUP;
  for(unsigned k=0;k<rows*HEAT_COLS;k++){
   unsigned zone=row*HEAT_COLS+k,slot=zone*RT_RX_ZONE_SLOTS,color=8u;
   if(live[zone>>3]&(1u<<(zone&7u)))color=9u;
   else if(active&&r->age_valid){
    unsigned age=rt_rx_zone_age_local(r,q,slot);
    if(rt_rx_zone_rank_local(r,q,slot,age)<4u)color=age;
   }
   packed[k>>1]|=(uint8_t)(color<<(4u*(k&1u)));
  }
  if(submit(6u+row/HEAT_GROUP,(lcdq_rect){0,(uint16_t)(HEAT_Y+row*HEAT_CH),RT_UI_W,(uint16_t)(rows*HEAT_CH)},&m))return -1;
 }
 Ui legend={0};legend.kind=UI_HEAT_LEGEND;legend.bg=BG;
 copy(legend.line1,lang(v,"BLACK: 268+/UNSEEN","ЧЕРН: 268+/НЕТ"));
 if(submit(15,(lcdq_rect){0,HEAT_LEGEND_Y,RT_UI_W,16},&legend))return -1;
 Ui foot={0};foot.kind=7;foot.bg=BG;foot.fg=WHITE;
 copy(foot.line1,"UP/DN");copy(foot.line2,lang(v,"BACK","НАЗАД"));
 int e=submit(24,(lcdq_rect){0,RT_UI_MENU_FOOT_Y,RT_UI_W,44},&foot);
 if(!e)u->ais_drawn=true;
 return e;
}
static int status_screen(RtTmrUi*u,const TrDisplayView*v,bool fault,bool tx_available){
 int ready=status_scene(u,v,fault,tx_available,16);if(ready)return ready<0?ready:0;
 const RtStatus*s=u->status;const RtTmrAis*a=u->ais_store;
 const RtRxUnified*r=u->rx_shared;const RtTimeSync*ts=a?a->smart.time:0;
 unsigned page=v->submenu;uint64_t t[RT_STATUS_N]={0},duration=0;
 uint8_t pc[RT_STATUS_N]={0};
 if(s&&page==TR_STATUS_DISPATCH){duration=rt_status_times(s,v->menu_value!=0,t);rt_status_percent(t,duration,pc);}
 const RtFix*own=a?&a->store.own:0;
 bool fix=rt_fix_valid(own)&&u->now-own->ms<=RT_FIX_AGE_MS;
 unsigned stored=0,fresh=0,coords=0,important=0,named=0;
 if(page==TR_STATUS_AIS&&a)for(unsigned j=0;j<RT_NAV_CAP;j++){
  const RtAisRecord*z=&a->store.records[j];if(!z->mmsi)continue;
  stored++;if(z->name[0])named++;
  if(u->now-z->last_rx_ms<=RT_TARGET_AGE_MS){fresh++;if(rt_ais_monitor_class(z)>=RT_MONITOR_NEAR)important++;}
  if(rt_fix_valid(&z->fix)&&u->now-z->fix.ms<=RT_TARGET_AGE_MS)coords++;
 }
 static const char*const labels[][7]={
#ifdef RT_AIS_MONO
  {"RX/TX %","AIS/SW %","IDLE %","VRS A/M","VRS >300","GRANT/NEW","ABORT/CHS"},
  {"AIS","NOW/LST S","PAD MS","AVG/MAX S","ROUNDS","",""},
  {"TARGETS","FRESH/POS","NAMED/IMP","FRM TOTAL","FAST/RES","FAST BAD","LOST/OVF"},
#else
  {"RX/TX %","AIS A/B %","SW/IDLE %","VRS A/M","VRS >300","GRANT/NEW","ABORT/CHS"},
  {"TOTAL","AIS A","AIS B","NOW/LST S","PAD MS","AVG/MAX S","ROUNDS"},
  {"TARGETS","FRESH/POS","NAMED/IMP","FRM A/B","FAST/RES","FAST BAD","LOST/OVF"},
#endif
  {"FIX AGE","LAT","LON","SAT/HDOP","H RMS GST","GPS FIFO","UART/FIFO"},
  {"LOCK","PPM/UNC","ERR/RES","AGE S","ACQ/HITS","GPS PPM","GPS US"},
#ifndef RT_AIS_MONO
  {"WARM RF","COLD RF","AIS READY","AIS BACK","VOICE VIS","SETTLE","SWITCH"}
#endif
 };
 for(unsigned i=0;i<8;i++){
  Ui m={0};m.kind=UI_STATUS_ROW;m.bg=BG;m.fg=i?WHITE:SELECT_EDGE;
  if(i&&page<=sizeof labels/sizeof labels[0]){copy(m.line1,labels[page-1][i-1]);if(m.line1[0])copy(m.line2,"--");}
  if(!i){
   if(page==TR_STATUS_DISPATCH){
    if(v->menu_value)copy(m.line1,lang(v,"DISP ALL","ДИСП ВСЕ"));
    else snprintf(m.line1,sizeof m.line1,lang(v,"DISP %us","ДИСП %uс"),(unsigned)(duration/1000000u));
   }else copy(m.line1,sub_label(v,TR_MENU_STATUS,page-1));
   snprintf(m.line2,sizeof m.line2,"%u/%u",page,TR_STATUS_PAGES);
  }
  else if(page==TR_STATUS_DISPATCH){

#ifdef RT_AIS_MONO
   if(i==1&&duration)snprintf(m.line2,sizeof m.line2,"%u/%u",pc[RT_STATUS_RX],pc[RT_STATUS_TX]);
   else if(i==2&&duration)snprintf(m.line2,sizeof m.line2,"%u/%u",pc[RT_STATUS_A]+pc[RT_STATUS_B],pc[RT_STATUS_SWITCH]);
   else if(i==3&&duration)status_count(m.line2,sizeof m.line2,pc[RT_STATUS_IDLE]);
#else
   if(i<=3&&duration)snprintf(m.line2,sizeof m.line2,"%u/%u",pc[2u*(i-1)],pc[2u*(i-1)+1u]);
#endif
   else if(i>=4&&r&&r->mode==RT_RX_MODE_SHARED){
    uint32_t avg,max;
    if(i==4&&r->enabled&&rt_rx_unified_stats(r,&avg,&max))status_pair(m.line2,sizeof m.line2,avg,max);
    else if(i==5&&r->enabled)status_count(m.line2,sizeof m.line2,r->deadline_misses);
    else if(i==6)status_pair(m.line2,sizeof m.line2,r->grants,r->scan_new_grants);
    else if(i==7)status_pair(m.line2,sizeof m.line2,r->preemptions,r->chase_grants);
   }
  }else if(page==TR_STATUS_SCAN){

   if(r&&r->mode!=RT_RX_MODE_TMR){
#ifdef RT_AIS_MONO
    if(i==1){unsigned q=rt_rx_scan_selected(r);copy(m.line1,q?"AIS B":"AIS A");if(r->scan_active){unsigned p=rt_rx_scan_permille(r,q);snprintf(m.line2,sizeof m.line2,"%u.%u%%",p/10u,p%10u);}}
    else if(i==2&&r->scan_active){unsigned elapsed=(r->scan_clock_ms-r->scan_at_ms)/1000u;if(r->scan_rounds)status_pair(m.line2,sizeof m.line2,elapsed,r->scan_last_ms/1000u);else{char x[12];status_count(x,sizeof x,elapsed);snprintf(m.line2,sizeof m.line2,"%s/--",x);}}
    else if(i==3&&r->scan_active){status_ms(m.line2,sizeof m.line2,rt_rx_scan_padding(r));if(rt_rx_scan_error_us(r)>RT_RX_SCAN_PAD_CAP_US){size_t n=strlen(m.line2);if(n+1u<sizeof m.line2){m.line2[n]='+';m.line2[n+1u]=0;}}}
    else if(i==4&&r->scan_rounds){uint32_t avg,max;rt_rx_unified_scan_stats(r,&avg,&max);status_pair(m.line2,sizeof m.line2,avg/1000u,max/1000u);}
    else if(i==5)status_count(m.line2,sizeof m.line2,r->scan_rounds);
#else
    if(i==1){copy(m.line1,r->scan_active?"TOTAL CLK":"TOTAL --");}
    if(i<=3&&(i==1||(rt_rx_scan_bands(r)&(1u<<(i-2u))))){unsigned p=rt_rx_scan_permille(r,i==1?2u:i-2u);snprintf(m.line2,sizeof m.line2,"%u.%u%%",p/10u,p%10u);}
    else if(i==4&&r->scan_active){
     unsigned elapsed=(r->scan_clock_ms-r->scan_at_ms)/1000u;
     if(r->scan_rounds)status_pair(m.line2,sizeof m.line2,elapsed,r->scan_last_ms/1000u);
     else{char x[12];status_count(x,sizeof x,elapsed);snprintf(m.line2,sizeof m.line2,"%s/--",x);}
    }else if(i==5&&r->scan_active){
     status_ms(m.line2,sizeof m.line2,rt_rx_scan_padding(r));
     if(rt_rx_scan_error_us(r)>RT_RX_SCAN_PAD_CAP_US){size_t n=strlen(m.line2);if(n+1u<sizeof m.line2){m.line2[n]='+';m.line2[n+1u]=0;}}
    }
    else if(i==6&&r->scan_rounds){uint32_t avg,max;rt_rx_unified_scan_stats(r,&avg,&max);status_pair(m.line2,sizeof m.line2,avg/1000u,max/1000u);}
    else if(i==7)status_count(m.line2,sizeof m.line2,r->scan_rounds);
#endif
   }
  }else if(page==TR_STATUS_AIS){
   if(a)switch(i){
    case 1:status_pair(m.line2,sizeof m.line2,stored,RT_NAV_CAP);break;
    case 2:status_pair(m.line2,sizeof m.line2,fresh,coords);break;
    case 3:status_pair(m.line2,sizeof m.line2,named,important);break;
    case 4:
#ifdef RT_AIS_MONO
     status_count(m.line2,sizeof m.line2,(uint64_t)a->frames[0]+a->frames[1]);
#else
     status_pair(m.line2,sizeof m.line2,a->frames[0],a->frames[1]);
#endif
     break;
    case 5:status_pair(m.line2,sizeof m.line2,a->fast_ok,a->fast_rescued);break;
    case 6:status_count(m.line2,sizeof m.line2,a->fast_bad);break;
    case 7:status_pair(m.line2,sizeof m.line2,a->lost_samples,a->overflow);break;
   }
  }else if(page==TR_STATUS_GPS){
   bool gga=fix&&s&&s->gga_ok&&u->now-s->gps_at<=5000u,gst=fix&&s&&s->gst_ok&&u->now-s->gst_at<=5000u;
   switch(i){
    case 1:if(rt_fix_valid(own))status_seconds(m.line2,sizeof m.line2,u->now-own->ms);break;
    case 2:case 3:{if(fix){int32_t q=i==2?own->lat_e7:own->lon_e7;uint32_t mag=(uint32_t)(q<0?-(int64_t)q:q);snprintf(m.line2,sizeof m.line2,"%s%lu.%05lu",q<0?"-":"",(unsigned long)(mag/10000000u),(unsigned long)(mag%10000000u/100u));}break;}
    case 4:if(gga)snprintf(m.line2,sizeof m.line2,"%u/%u.%02u",s->sats,s->hdop100/100,s->hdop100%100);break;
    case 5:if(gst){unsigned cm=(unsigned)sqrtf((float)s->lat_sd_cm*s->lat_sd_cm+(float)s->lon_sd_cm*s->lon_sd_cm);snprintf(m.line2,sizeof m.line2,"%u.%u m",cm/100,cm%100/10);}break;
    case 6:snprintf(m.line2,sizeof m.line2,"%u/24",u->gps_fifo_peak);break;
    case 7:status_pair(m.line2,sizeof m.line2,u->gps_uart_errors>=u->gps_stage_overruns?u->gps_uart_errors-u->gps_stage_overruns:0,u->gps_stage_overruns);break;
   }
  }else if(page==TR_STATUS_TIME){

   if(ts){
    if(i==1)copy(m.line2,rt_time_qualified(ts)?"OK":ts->locked?"HOLD":ts->acq_reason==RT_ACQ_SPAN?"ACQ SPAN":ts->acq_reason==RT_ACQ_FIT?"ACQ FIT":ts->acq_reason==RT_ACQ_AMBIG?"ACQ AMB":"ACQ");
    else if(i==2)status_phase_pair(m.line2,sizeof m.line2,ts->ppm,ts->uncertainty_ppm);
    else if(i==3){char x[12]="--",y[12]="--";uint32_t e=rt_time_error(ts);if(ts->phase_rate&&e!=UINT32_MAX)status_count(x,sizeof x,e);if(ts->residual_valid)status_signed(y,sizeof y,ts->residual_us);snprintf(m.line2,sizeof m.line2,"%s/%s",x,y);}
    else if(i==4&&ts->hits&&ts->raw>=ts->phase_last)status_count(m.line2,sizeof m.line2,(ts->raw-ts->phase_last)/1000000u);
    else if(i==5)status_pair(m.line2,sizeof m.line2,ts->acquire_count,ts->hits);
    else if(i==6&&ts->gps_rate)status_phase_pair(m.line2,sizeof m.line2,ts->gps_ppm,ts->gps_uncertainty_ppm);
   }
   if(i==7&&u->timing_valid)status_pair(m.line2,sizeof m.line2,u->gps_cap_max_us,u->gps_parse_max_us);
 #ifndef RT_AIS_MONO
  }else if(page==TR_STATUS_RF){

   if(u->timing_valid){
    if(r&&i<=RT_RX_SW_COUNT){
     const RtRxSwitchStats*z=&r->switch_stats[i-1];
     if(z->count){uint32_t avg=(uint32_t)(z->total/z->count),max=z->max;
      if(max<99950u){char x[12],y[12];status_ms(x,sizeof x,avg);status_ms(y,sizeof y,max);snprintf(m.line2,sizeof m.line2,"%s/%s",x,y);}
      else status_pair(m.line2,sizeof m.line2,avg/1000u,max/1000u);
     }
    }else if(i>RT_RX_SW_COUNT){
     uint32_t us=i==5?(r?r->voice_visit_us:0):i==6?u->settle_max_us:u->switch_max_us;
     if(us)status_ms(m.line2,sizeof m.line2,us);
    }
   }
 #endif
  }else if(page==TR_STATUS_SYSTEM){
   switch(i){
    case 1:copy(m.line1,lang(v,"VOLTAGE","НАПРЯЖ."));if(u->battery_valid)snprintf(m.line2,sizeof m.line2,"%u.%u V",u->battery_dv/10,u->battery_dv%10);else copy(m.line2,"--");break;
    case 2:
#ifdef RT_AIS_MONO
     copy(m.line1,"RF MAX MS");if(u->timing_valid){char x[12],y[12];status_ms(x,sizeof x,u->switch_max_us);status_ms(y,sizeof y,u->settle_max_us);status_join(m.line2,sizeof m.line2,x,"/",y);}else copy(m.line2,"--");
#else
     copy(m.line1,lang(v,"LAST RX V","ПОСЛ. RX"));if(s&&s->batt_ok)snprintf(m.line2,sizeof m.line2,"%u.%u V",s->batt_dv/10,s->batt_dv%10);else copy(m.line2,"--");
#endif
     break;
    case 3:copy(m.line1,lang(v,"BAT AGE","АКБ ВОЗР."));if(s&&s->batt_ok)status_seconds(m.line2,sizeof m.line2,u->now-s->batt_at);else copy(m.line2,"--");break;
    case 4:copy(m.line1,lang(v,"UPTIME","РАБОТА"));{uint64_t sec=s?rt_status_times(s,true,t)/1000000u:0;
      if(sec<3600000u)snprintf(m.line2,sizeof m.line2,"%02u:%02u:%02u",(unsigned)(sec/3600u),(unsigned)(sec/60u%60u),(unsigned)(sec%60u));
      else{char days[12];status_count(days,sizeof days,sec/86400u);snprintf(m.line2,sizeof m.line2,"%s d",days);}}break;
    case 5:copy(m.line1,"STACK");copy(m.line2,u->stack_guard_ok?"OK":"ERR");break;
     case 6:case 7:{
      /* avg/min of time remaining at first completed foreground pass. */
      copy(m.line1,i==6?"V FREE MS":"A FREE MS");
      const RtSettleFree*f=&u->settle_free[i-6u];
      if(f->count){char x[12],y[12];status_ms(x,sizeof x,(uint32_t)(f->total/f->count));status_ms(y,sizeof y,f->min);status_join(m.line2,sizeof m.line2,x,"/",y);}
      else copy(m.line2,"--");
      break;
     }
    default:break;
   }
  }
  if(submit(6+i,(lcdq_rect){0,(uint16_t)(MENU_Y+i*MENU_H),RT_UI_W,MENU_H},&m))return -1;
 }
 Ui m={0};m.kind=7;m.bg=BG;m.fg=WHITE;
 copy(m.line1,page==TR_STATUS_DISPATCH?lang(v,"PERIOD","ПЕРИОД"):"UP/DN");
 copy(m.line2,lang(v,"BACK","НАЗАД"));
 int e=submit(24,(lcdq_rect){0,RT_UI_MENU_FOOT_Y,RT_UI_W,44},&m);
 if(!e)u->ais_drawn=true;
 return e;
}
#endif
int rt_tmr_ui_update(RtTmrUi *u,const TrDisplayView *v,bool fault,bool tx_available){
#ifdef RT_AIS_UNIFIED
 if(v->menu==TR_MENU_STATUS&&v->submenu>=TR_STATUS_HEAT_A&&v->submenu<=TR_STATUS_PAGES)return heat_screen(u,v,fault,tx_available);
 if(v->menu==TR_MENU_STATUS&&v->submenu>=1&&v->submenu<=TR_STATUS_PAGES)return status_screen(u,v,fault,tx_available);
#endif
 bool menu=v->menu||v->channel_open||v->channel_list||v->channel_delete;
 bool detail=!menu&&v->diagnostic;
 int scene=menu?2:detail?3:1;
 if(u->scene!=scene){
  int e=bsp_panel_scene(render,0);if(e)return e<0?e:0;
  bool first=!u->scene;u->scene=scene;u->tx_known=false;
  if(first&&scene_background(true))return -1;
  Ui blank={0};blank.kind=6;
  if(submit(23,(lcdq_rect){0,STATUS_H,RT_UI_W,4},&blank))return -1;
  if(menu){
   if(submit(27,(lcdq_rect){0,CONTENT_Y,4,MENU_ROWS*MENU_H},&blank)||submit(28,(lcdq_rect){MENU_RIGHT_X-4u,CONTENT_Y,4,MENU_ROWS*MENU_H},&blank))return -1;
  }else{
   if(submit(27,(lcdq_rect){0,CONTENT_Y,4,3u*CARD_H},&blank)||
      submit(28,(lcdq_rect){detail?RT_UI_DETAIL_X-4u:RT_UI_W-4u,CONTENT_Y,4,3u*CARD_H},&blank))return -1;
  }
 }
 if(status_rows(u,v,fault,tx_available,menu,false))return -1;
 Ui m={0};
 if(menu){
  if(menu_rows(v))return -1;
  memset(&m,0,sizeof m);m.bg=0x0010;m.fg=WHITE;m.kind=7;
  copy(m.line1,v->menu_edit||v->engineering_warning||v->channel_delete||(v->channel_open&&v->channel_editor.stage)||v->edit?lang(v,"OK","ОК"):lang(v,"SELECT","ВЫБОР"));
  copy(m.line2,v->menu_edit||v->channel_delete||(v->channel_open&&v->channel_editor.stage)?lang(v,"CANCEL","ОТМЕНА"):lang(v,"BACK","НАЗАД"));
#ifdef RT_AIS_UNIFIED
  if(v->menu==TR_MENU_AIR&&v->air_status>=AIR_WAIT&&v->air_status<=AIR_EXPORT){copy(m.line1,"RX OFF");copy(m.line2,"STOP");}
#endif
  return submit(5,(lcdq_rect){0,RT_UI_MENU_FOOT_Y,RT_UI_W,44},&m);
 }
 for(unsigned i=0;i<3;i++)if(voice_card(v,detail,i))return -1;
 if(detail&&detail_right(v,tx_available))return -1;
 #ifdef RT_AIS_LIVE
 return live_footer(u,u->ais_store,true);
 #else
 /* Voice mode does not own the experimental primary AIS receive path.
    Reserve both 44-px target rows; never present a fictitious live target. */
 memset(&m,0,sizeof m);m.kind=UI_AIS_EMPTY;m.bg=BG;m.fg=MUTED;
 copy(m.line1,"AIS PAUSE");copy(m.line2,lang(v,"VOICE RX/TX","ГОЛОС RX/TX"));
 if(submit(5,(lcdq_rect){0,AIS_Y,RT_UI_W,RT_UI_TARGET_H},&m))return -1;
 memset(m.line1,0,sizeof m.line1);memset(m.line2,0,sizeof m.line2);
 if(u->ais_saved)snprintf(m.line1,24,"%u STORED TARGETS",(unsigned)u->ais_saved);
 else copy(m.line1,lang(v,"NO LIVE AIS","НЕТ ДАННЫХ AIS"));
 return submit(29,(lcdq_rect){0,AIS_Y+RT_UI_TARGET_H,RT_UI_W,RT_UI_TARGET_H},&m);
 #endif
}

#ifndef RT_AIS_LIVE
static void coord(char *s,const char *label,int32_t e7){
 unsigned long mag=(unsigned long)(e7<0?-(int64_t)e7:e7)/1000u;
 snprintf(s,24,"%s %s%lu.%04lu",label,e7<0?"-":"",mag/10000u,mag%10000u);
}
static unsigned long count_ui(uint32_t n){return (unsigned long)(n>99999u?99999u:n);}
static void ais_percent(Ui*m,const RtTmrAis*a){
 uint64_t total=(uint64_t)a->sql_ok+a->sql_bad;
 if(!total){copy(m->line1,"OK --%");copy(m->line2,"FAIL --%");return;}
 unsigned ok=(unsigned)(((uint64_t)a->sql_ok*100u+total/2u)/total);
 snprintf(m->line1,24,"OK %u%%",ok);snprintf(m->line2,24,"FAIL %u%%",100u-ok);
}
static int sql_page(const RtTmrAis*a){
 Ui m={0};m.bg=BG;m.fg=WHITE;m.kind=6;
 copy(m.line1,"AIS SETTINGS");if(submit(1,(lcdq_rect){4,0,RT_UI_W-8u,24},&m))return -1;
 m.kind=5;m.fg=0x07ff;snprintf(m.line1,24,"SQL %u",a->settings.sql);
 if(submit(2,(lcdq_rect){4,24,RT_UI_W-8u,40},&m))return -1;
 m.kind=6;m.fg=WHITE;
 copy(m.line1,a->settings.sql==0?"OPEN":a->settings.sql==3?"OPTIMUM":a->settings.sql==9?"STRONG ONLY":"SIGNAL FILTER");
 if(submit(3,(lcdq_rect){4,64,RT_UI_W-8u,24},&m))return -1;
 m.kind=8;
 if(a->settings.sql){snprintf(m.line1,24,"N MAX %u",rt_tmr_ais_sql_noise(a->settings.sql));if(a->settings.sql<9)snprintf(m.line2,24,"DN MIN %u",rt_tmr_ais_sql_delta(a->settings.sql));else copy(m.line2,"ABS ONLY");}
 else {copy(m.line1,"NO GATE");copy(m.line2,"");}
 if(submit(4,(lcdq_rect){4,88,RT_UI_W-8u,24},&m))return -1;
 m.fg=0xffe0;ais_percent(&m,a);
 if(submit(5,(lcdq_rect){4,112,RT_UI_W-8u,24},&m))return -1;
 m.fg=WHITE;snprintf(m.line1,24,"OK %lu",count_ui(a->sql_ok));snprintf(m.line2,24,"BAD %lu",count_ui(a->sql_bad));
 if(submit(6,(lcdq_rect){4,136,RT_UI_W-8u,24},&m))return -1;
 snprintf(m.line1,24,"SKIP %lu",count_ui(a->sql_skip));snprintf(m.line2,24,"N? %lu",count_ui(a->sql_unknown));
 if(submit(7,(lcdq_rect){4,160,RT_UI_W-8u,24},&m))return -1;
 m.kind=6;m.fg=MUTED;copy(m.line1,"SKIP NOT IN %");
 if(submit(8,(lcdq_rect){4,184,RT_UI_W-8u,24},&m))return -1;
 copy(m.line1,"7 CLR ON RX PAGE");
 if(submit(9,(lcdq_rect){4,208,RT_UI_W-8u,24},&m))return -1;
 copy(m.line1,"RX CONTINUES");
 if(submit(10,(lcdq_rect){4,232,RT_UI_W-8u,24},&m))return -1;
 copy(m.line1,"0-9 OR UP/DN");
 if(submit(11,(lcdq_rect){4,256,RT_UI_W-8u,20},&m))return -1;
 m.kind=UI_HINTS;m.bg=0x0010;m.fg=WHITE;copy(m.line1,"BACK");copy(m.line2,"BACK");
 return submit(24,(lcdq_rect){0,276,RT_UI_W,28},&m);
}
static int compare_result(unsigned zone,unsigned y,const RtAisBenchResult*r,const char*title,uint16_t fg){
 Ui m={0};m.kind=8;m.bg=BG;m.fg=fg;
 copy(m.line1,title);snprintf(m.line2,24,"A%lu B%lu",count_ui(r->ok[0]),count_ui(r->ok[1]));
 if(submit(zone,(lcdq_rect){4,y,RT_UI_W-8u,20},&m))return -1;
 m.fg=WHITE;
 if(r->valid){snprintf(m.line1,24,"A%u T%u %c",r->channel+1u,r->last.type,r->path<=4u?" BSFD"[r->path]:' ');snprintf(m.line2,24,"%09lu",(unsigned long)r->last.mmsi);}
 else {copy(m.line1,"NO CRC OK");copy(m.line2,"");}
 if(submit(zone+1,(lcdq_rect){4,y+20,RT_UI_W-8u,20},&m))return -1;
 if(r->valid&&r->last.position&&r->last.fix.valid){coord(m.line1,"LAT",r->last.fix.lat_e7);coord(m.line2,"LON",r->last.fix.lon_e7);}
 else{copy(m.line1,"LAT --");copy(m.line2,"LON --");}
 if(submit(zone+2,(lcdq_rect){4,y+40,RT_UI_W-8u,20},&m))return -1;
 if(r->valid&&r->last.sog_valid)snprintf(m.line1,24,"S %u.%u KN",r->last.fix.sog_ckn/100u,(r->last.fix.sog_ckn/10u)%10u);else copy(m.line1,"S --");
 if(r->valid&&r->last.cog_valid)snprintf(m.line2,24,"C %u.%u DEG",r->last.fix.cog_cdeg/100u,(r->last.fix.cog_cdeg/10u)%10u);else copy(m.line2,"C --");
 if(submit(zone+3,(lcdq_rect){4,y+60,RT_UI_W-8u,20},&m))return -1;
 m.kind=6;copy(m.line1,r->valid&&r->last.named&&r->last.name[0]?r->last.name:" ");
 return submit(zone+4,(lcdq_rect){4,y+80,RT_UI_W-8u,20},&m);
}
static int compare_page(const RtTmrAis*a){
 Ui m={0};m.bg=BG;m.fg=WHITE;m.kind=6;
 const char *profile=a->profile==RT_AIS_RAW?"RAW":"DISC";
 if(a->fault)snprintf(m.line1,24,"AIS ERR %u",a->fault_code);
 else snprintf(m.line1,24,"AIS%u %s %c PA5 %s",a->schedule.channel+1u,profile,a->wide_rf?'W':'N',a->capture?"RX":"TUNE");
 if(submit(1,(lcdq_rect){4,0,RT_UI_W-8u,24},&m))return -1;
 if(compare_result(2,24,&a->corr_result,a->baseline_enabled?"PA5 CRC":"CORR CRC",0x07ff))return -1;
 m.kind=8;m.fg=0xffe0;ais_percent(&m,a);
 if(submit(7,(lcdq_rect){4,124,RT_UI_W-8u,20},&m))return -1;
 m.fg=WHITE;
 snprintf(m.line1,24,"FLAG %lu",count_ui(a->bit_stats.flags));snprintf(m.line2,24,"END %lu",count_ui(a->bit_stats.closed));
 if(submit(8,(lcdq_rect){4,144,RT_UI_W-8u,20},&m))return -1;
 snprintf(m.line1,24,"FMT %lu",count_ui(a->bit_stats.format_bad));snprintf(m.line2,24,"FCS- %lu",count_ui(a->bit_stats.fcs_bad));
 if(submit(9,(lcdq_rect){4,164,RT_UI_W-8u,20},&m))return -1;
 snprintf(m.line1,24,"FCS+ %lu",count_ui(a->bit_stats.fcs_ok));snprintf(m.line2,24,"PARSE- %lu",count_ui(a->bit_stats.payload_bad));
 if(submit(10,(lcdq_rect){4,184,RT_UI_W-8u,20},&m))return -1;
 snprintf(m.line1,24,"SQL %u",a->settings.sql);snprintf(m.line2,24,"SKIP %lu",count_ui(a->sql_skip));
 if(submit(11,(lcdq_rect){4,204,RT_UI_W-8u,20},&m))return -1;
 m.fg=MUTED;
 snprintf(m.line1,24,"NOFLAG %lu",count_ui(a->bit_stats.no_flag));
 char nb[4]="--",nc[4]="--";
 if(a->noise.stat[0].count)snprintf(nb,sizeof nb,"%u",a->noise.stat[0].mean);
 if(a->noise.stat[1].count)snprintf(nc,sizeof nc,"%u",a->noise.stat[1].mean);
 snprintf(m.line2,24,"N%s/%s",nb,nc);
 if(submit(12,(lcdq_rect){4,224,RT_UI_W-8u,20},&m))return -1;
 snprintf(m.line1,24,"ADC G%lu",count_ui(a->gaps));
 if(a->trace.error)copy(m.line2,"REC ERR");else if(a->trace.armed)snprintf(m.line2,24,"%s %lu",a->trace.ready?"DUMP":"REC",count_ui(a->trace.sent));else copy(m.line2,"REC OFF");
 if(submit(13,(lcdq_rect){4,244,RT_UI_W-8u,20},&m))return -1;
 memset(&m,0,sizeof m);m.kind=9;m.bg=0x0010;m.fg=WHITE;
 copy(m.line1,"1TMR 2A 3B *CAL");copy(m.line2,"M SQL 7CLR 8L #REC");
 return submit(24,(lcdq_rect){0,272,RT_UI_W,32},&m);
}
static int crc_page(const RtTmrAis*a){
 Ui m={0};m.bg=BG;m.fg=WHITE;m.kind=6;
 const RtAisCrcScan*r=&a->cal.crc;
 if(a->fault)snprintf(m.line1,24,"CRC DIAG ERR %u",a->fault_code);
 else snprintf(m.line1,24,"CRC AIS%u DISC W",a->schedule.channel+1u);
 if(submit(1,(lcdq_rect){4,0,RT_UI_W-8u,24},&m))return -1;
 m.kind=8;
 for(unsigned row=0;row<12;row++){
  memset(m.line1,0,sizeof m.line1);memset(m.line2,0,sizeof m.line2);m.fg=WHITE;
  switch(row){
   case 0:snprintf(m.line1,24,"TX -%u",60u+a->cal.level);copy(m.line2,"dB LABEL");m.fg=0xffe0;break;
   case 1:copy(m.line1,"SCANS");snprintf(m.line2,24,"%lu",count_ui(r->completed));break;
   case 2:copy(m.line1,"CRC ANY");snprintf(m.line2,24,"%lu",count_ui(r->either_ok));m.fg=0x07ff;break;
   case 3:copy(m.line1,"RAW CRC");snprintf(m.line2,24,"%lu",count_ui(r->raw_ok));break;
   case 4:copy(m.line1,"FIR CRC");snprintf(m.line2,24,"%lu",count_ui(r->fir_ok));break;
   case 5:copy(m.line1,"CAL BASE");if(r->completed)snprintf(m.line2,24,"%u E%lu",r->wins[14],(unsigned long)(1000u*r->errors[14]/(r->completed*RT_AIS_CRC_BITS)));else copy(m.line2,"--");break;
   case 6:copy(m.line1,"BLIND CRC");snprintf(m.line2,24,"%lu",count_ui(r->blind_ok));break;
   case 7:copy(m.line1,"BEST RAW");if(r->completed)snprintf(m.line2,24,"%u E%lu",r->wins[r->best[0]],(unsigned long)(1000u*r->errors[r->best[0]]/(r->completed*RT_AIS_CRC_BITS)));else copy(m.line2,"--");break;
   case 8:copy(m.line1,"BEST FIR");if(r->completed)snprintf(m.line2,24,"%u E%lu",r->wins[r->best[1]],(unsigned long)(1000u*r->errors[r->best[1]]/(r->completed*RT_AIS_CRC_BITS)));else copy(m.line2,"--");break;
   case 9:copy(m.line1,"REJECTED");snprintf(m.line2,24,"%lu",count_ui(r->rejected));break;
   case 10:snprintf(m.line1,24,"ADC G%lu",count_ui(a->gaps));snprintf(m.line2,24,"T%lus",(unsigned long)(r->samples/48000u));break;
   case 11:snprintf(m.line1,24,"Amax %u",r->anchor_max);snprintf(m.line2,24,"%luus",(unsigned long)r->max_block_us);break;
  }
  if(submit(2u+row,(lcdq_rect){4,(uint16_t)(24u+20u*row),RT_UI_W-8u,20},&m))return -1;
 }
 memset(&m,0,sizeof m);m.kind=9;m.bg=0x0010;m.fg=WHITE;
 copy(m.line1,"7CLR 9CAL 0CSV");copy(m.line2,"*BACK 1TMR");
 return submit(24,(lcdq_rect){0,272,RT_UI_W,32},&m);
}
static int cal_page(const RtTmrAis*a){
 Ui m={0};m.bg=BG;m.fg=WHITE;m.kind=6;
 const RtAisCal*c=&a->cal;const RtAisCalRow*r=&c->row[c->level];
 unsigned long n=r->count;unsigned long div=n?n:1;
 if(a->fault)snprintf(m.line1,24,"CAL ERR %u",a->fault_code);
 else snprintf(m.line1,24,"CAL AIS%u %s %c",a->schedule.channel+1u,a->profile==RT_AIS_RAW?"RAW":"DISC",a->wide_rf?'W':'N');
 if(submit(1,(lcdq_rect){4,0,RT_UI_W-8u,24},&m))return -1;
 m.kind=8;
 for(unsigned row=0;row<12;row++){
  memset(m.line1,0,sizeof m.line1);memset(m.line2,0,sizeof m.line2);m.fg=WHITE;
  if(c->table){
   unsigned level=(c->level/10u)*10u+row-1u;
   if(row==0){copy(m.line1,"TX / N");copy(m.line2,"R2 / ERR");m.fg=0x07ff;}
   else if(row<=10){
    const RtAisCalRow*t=&c->row[level];
    if(level==c->level)m.fg=0xffe0;
    snprintf(m.line1,24,"-%u N%lu",60u+level,count_ui(t->count));
    if(t->count)snprintf(m.line2,24,"%lu E%lu",(unsigned long)(t->score_sum/t->count),count_ui((uint32_t)(1000ull*t->bit_errors/(t->bits?t->bits:1u))));
    else copy(m.line2,"--");
   }else{copy(m.line1,"ADC G");snprintf(m.line2,24,"%lu",count_ui(a->gaps));}
  }else{
   switch(row){
    case 0:snprintf(m.line1,24,"TX -%u",60u+c->level);copy(m.line2,"dB LABEL");m.fg=0xffe0;break;
    case 1:snprintf(m.line1,24,"N%lu",count_ui(r->count));snprintf(m.line2,24,"REJ %lu",count_ui(r->rejected));break;
    case 2:if(n){snprintf(m.line1,24,"R2 %lu",(unsigned long)(r->score_sum/div));snprintf(m.line2,24,"E%lu/1000",count_ui((uint32_t)(1000ull*r->bit_errors/(r->bits?r->bits:1u))));}else{copy(m.line1,"R2 --");copy(m.line2,"E --");}m.fg=0x07ff;break;
    case 3:if(n){snprintf(m.line1,24,"PH %+ld",(long)r->phase_sum/(long)div);snprintf(m.line2,24,"PPM %+ld",(long)r->ppm_sum/(long)div);}else{copy(m.line1,"PH --");copy(m.line2,"PPM --");}break;
    case 4:if(n){snprintf(m.line1,24,"DC %lu",(unsigned long)(r->dc_sum/div));snprintf(m.line2,24,"AMP %lu",(unsigned long)(r->amp_sum/div));}else{copy(m.line1,"DC --");copy(m.line2,"AMP --");}break;
    case 5:copy(m.line1,"TAPS x1000");copy(m.line2,"-2..+2");m.fg=0x07ff;break;
    case 6:case 7:{unsigned i=(row-6u)*2u;if(n){snprintf(m.line1,24,"%+d %+ld",(int)i-2,(long)r->tap_sum[i]/(long)div);snprintf(m.line2,24,"%+d %+ld",(int)i-1,(long)r->tap_sum[i+1u]/(long)div);}else{copy(m.line1,"--");copy(m.line2,"--");}break;}
    case 8:if(n)snprintf(m.line1,24,"+2 %+ld",(long)r->tap_sum[4]/(long)div);else copy(m.line1,"+2 --");if(r->hold_symbols)snprintf(m.line2,24,"H E%lu",count_ui((uint32_t)(1000ull*r->hold_errors/r->hold_symbols)));else copy(m.line2,"H E--");break;
    case 9:{char b[4]="--",v[4]="--";if(r->bg_n)snprintf(b,sizeof b,"%u",(unsigned)(r->bg_sum/r->bg_n));if(r->noise_n)snprintf(v,sizeof v,"%u",(unsigned)(r->noise_sum/r->noise_n));copy(m.line1,"N B/C");snprintf(m.line2,24,"%s/%s",b,v);break;}
    case 10:snprintf(m.line1,24,"T%lus",(unsigned long)(r->samples/48000u));snprintf(m.line2,24,"ADC G%lu",count_ui(a->gaps));break;
    case 11:snprintf(m.line1,24,"Amax %u",r->anchor_max);copy(m.line2,a->capture?"RX 01":"TUNE");break;
   }
  }
  if(submit(2u+row,(lcdq_rect){4,(uint16_t)(24u+20u*row),RT_UI_W-8u,20},&m))return -1;
 }
 memset(&m,0,sizeof m);m.kind=9;m.bg=0x0010;m.fg=WHITE;
 copy(m.line1,"UP/DN DB 7CLR 8TABLE");copy(m.line2,"0CSV *BACK 9CRC");
 return submit(24,(lcdq_rect){0,272,RT_UI_W,32},&m);
}
static int record_page(const RtTmrAis*a){
 const RtPa5Record*r=&a->record;
 Ui m={0};m.bg=BG;m.fg=WHITE;m.kind=6;copy(m.line1,"PA5 + BK REC AIS1");
 if(submit(1,(lcdq_rect){4,0,RT_UI_W-8u,24},&m))return -1;
 m.kind=8;
 static const char *const states[]={"READY","WAIT","CAPTURE","EXPORT","DONE","ERROR","SEARCH"};
 for(unsigned row=0;row<12;row++){
  memset(m.line1,0,sizeof m.line1);memset(m.line2,0,sizeof m.line2);m.fg=WHITE;
  switch(row){
   case 0:copy(m.line1,"STATUS");copy(m.line2,states[r->state<=RT_REC_SEARCH?r->state:RT_REC_ERROR]);m.fg=0x07ff;break;
   case 1:copy(m.line1,"SAMPLES");snprintf(m.line2,24,"%u/%u",r->count,r->capacity);break;
   case 2:copy(m.line1,"WINDOW");snprintf(m.line2,24,"%lu ms",(unsigned long)r->capacity*1000u/47985u);break;
   case 3:copy(m.line1,"RATE");copy(m.line2,"47985 Hz");break;
   case 4:copy(m.line1,"BK RATE");copy(m.line2,"1 ms");break;
   case 5:copy(m.line1,"0x67");copy(m.line2,"RSSI");break;
   case 6:copy(m.line1,"0x65");copy(m.line2,"NOISE");break;
   case 7:copy(m.line1,"0x63");copy(m.line2,"GLITCH");break;
   case 8:copy(m.line1,"0x64");copy(m.line2,"VOICE");break;
   case 9:copy(m.line1,"RECORDS");snprintf(m.line2,24,"%u/%u",r->sent,RT_REC_BATCH);break;
   case 10:copy(m.line1,"FLAGS");snprintf(m.line2,24,"%u",r->flags);break;
   case 11:copy(m.line1,"UART");copy(m.line2,"115200");break;
  }
  if(submit(2u+row,(lcdq_rect){4,(uint16_t)(24u+20u*row),RT_UI_W-8u,20},&m))return -1;
 }
 memset(&m,0,sizeof m);m.kind=9;m.bg=0x0010;m.fg=WHITE;copy(m.line1,"0REC 7STOP");copy(m.line2,"*BACK 1TMR");
 return submit(24,(lcdq_rect){0,272,RT_UI_W,32},&m);
}
int rt_tmr_ui_ais(RtTmrUi *u,const RtTmrAis *a,unsigned first){
 int scene=a->record.enabled?9:a->cal.enabled?(a->cal.crc_mode?8:a->cal.table?7:6):a->sql_menu?10:(a->compare?5:4);
 if(u->scene!=scene){
  int e=bsp_panel_scene(render,0);if(e)return e<0?e:0;
  bool initial=!u->scene;u->scene=scene;u->tx_known=false;
  if(scene_background(initial))return -1;
 }
 if(a->record.enabled)return record_page(a);
 if(a->cal.enabled)return a->cal.crc_mode?crc_page(a):cal_page(a);
 if(a->sql_menu)return sql_page(a);
 if(a->compare)return compare_page(a);
 Ui m={0};m.bg=BG;m.fg=WHITE;m.kind=6;
 const char *profile=a->profile==RT_AIS_RAW?"RAW":"DISC";
 if(a->trace.error)snprintf(m.line1,24,"AIS %s %c REC ERR",profile,a->wide_rf?'W':'N');
 else if(a->trace.armed)snprintf(m.line1,24,"AIS %s %c %s %lu",profile,a->wide_rf?'W':'N',a->trace.ready?"DUMP":"REC",count_ui(a->trace.sent));
 else snprintf(m.line1,24,"AIS %s %c PA5",profile,a->wide_rf?'W':'N');
 if(submit(1,(lcdq_rect){4,0,RT_UI_W-8u,24},&m))return -1;
 m.kind=4;snprintf(m.line1,24,"AIS%u%s",a->schedule.channel+1u,a->config.mode==RT_AIS_ALTERNATE?" ALT":"");if(a->fault)snprintf(m.line2,24,"ERR %u",a->fault_code);else copy(m.line2,a->capture?"CAPTURE":"TUNE");
 if(submit(2,(lcdq_rect){4,24,RT_UI_W-8u,28},&m))return -1;
 copy(m.line1,"N B/C/P");char nv[3][4]={"--","--","--"};
 for(unsigned i=0;i<3;i++)if(a->noise.stat[i].count)snprintf(nv[i],sizeof nv[i],"%u",a->noise.stat[i].mean);
 snprintf(m.line2,24,"%s/%s/%s",nv[0],nv[1],nv[2]);
 if(submit(3,(lcdq_rect){4,52,RT_UI_W-8u,28},&m))return -1;
 ais_percent(&m,a);
 if(submit(4,(lcdq_rect){4,80,RT_UI_W-8u,28},&m))return -1;
 copy(m.line1,"RMS/RSSI");char rms[8]="--",rssi[8]="--";
 if(a->stats_valid)snprintf(rms,sizeof rms,"%u",a->rms);
 if(a->rssi_valid)snprintf(rssi,sizeof rssi,"%u",a->rssi);
 snprintf(m.line2,24,"%s/%s",rms,rssi);
 if(submit(5,(lcdq_rect){4,108,RT_UI_W-8u,28},&m))return -1;
 snprintf(m.line1,24,"SQL %u",a->settings.sql);snprintf(m.line2,24,"SKIP %lu",count_ui(a->sql_skip));
 if(submit(6,(lcdq_rect){4,136,RT_UI_W-8u,28},&m))return -1;
 unsigned count=0;for(unsigned i=0;i<RT_NAV_CAP;i++)if(a->store.records[i].mmsi)count++;
 for(unsigned row=0;row<RT_AIS_VISIBLE_TARGETS;row++){
  memset(&m,0,sizeof m);m.kind=9;m.bg=BG;m.fg=WHITE;
  unsigned index=0;
  for(unsigned i=0;i<RT_NAV_CAP;i++)if(a->store.records[i].mmsi){
   const RtAisRecord *r=&a->store.records[i];if(index++!=first+row)continue;
   snprintf(m.line1,24,"%.20s",r->name[0]?r->name:r->emergency?"ALARM":"SHIP");snprintf(m.line2,24,"%09lu",(unsigned long)r->mmsi);
   if(r->emergency)m.fg=0xffe0;
   break;
  }
  if(!count&&!row)copy(m.line1,"NO PACKETS");
  if(submit(8+row,(lcdq_rect){4,(uint16_t)(164+row*32),RT_UI_W-8u,32},&m))return -1;
 }
 memset(&m,0,sizeof m);m.bg=0x0010;m.fg=WHITE;copy(m.line1,"1TMR 2A 3B UP/DN");copy(m.line2,"M SQL 7CLR 8C #REC");
 return submit(24,(lcdq_rect){0,RT_UI_MENU_FOOT_Y,RT_UI_W,44},&m);
}



#else
#include "tmr_ais_ui_live.inc"
#endif


