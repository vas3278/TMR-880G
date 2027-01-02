/* Use production renderer, glyphs and LCD queue. The bus is an RGB565
 * framebuffer sink; scene switches deliberately do NOT clear pixels. */
#include "tmr_ui.h"
#include "tmr_ui_geometry.h"
#include "tmr_battery.h"
#include "diagnostics/bsp_panel.h"
#include "../../triple/menu.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static lcdq q;static lcdq_render renderer;static void *context;
static uint16_t pixels[320][240];static uint8_t coverage[320][240];
#define P(y,x) pixels[(y)+RT_UI_INSET][(x)+RT_UI_INSET]
#define B(y,x) before[(y)+RT_UI_INSET][(x)+RT_UI_INSET]
static unsigned margin_writes;
static const char *out_dir,*case_name;static unsigned frame_no;
static lcdq_rect last_transfer;
typedef struct { lcdq_rect zone;char text[32];unsigned x,top,sx,sy; } TextEvent;
static TextEvent event[512];static unsigned event_n;
static bool seen(unsigned zx,unsigned zy,const char *s){
 for(unsigned i=0;i<event_n;i++)if(event[i].zone.x==zx&&event[i].zone.y==zy&&!strcmp(event[i].text,s))return true;
 return false;
}
static unsigned occurrences(const char *s){
 unsigned n=0;for(unsigned i=0;i<event_n;i++)if(!strcmp(event[i].text,s))n++;return n;
}
static bool menu_face(unsigned zy,const char *s){
 for(unsigned i=0;i<event_n;i++)if(event[i].zone.x==104&&event[i].zone.y==zy&&
   !strcmp(event[i].text,s)&&event[i].sx==0&&event[i].sy==2)return true;
 return false;
}
static bool seen_large(unsigned zx,unsigned zy,const char *s,unsigned sx,unsigned sy){
 for(unsigned i=0;i<event_n;i++)if(event[i].zone.x==zx&&event[i].zone.y==zy&&
   !strcmp(event[i].text,s)&&event[i].sx>=sx&&event[i].sy>=sy)return true;
 return false;
}
#ifdef TMR_UI_VISUAL_TEST
static lcdq_rect whole;static uint8_t ink[240];static uint16_t ink_color[240];static unsigned issues;
static unsigned text_width(lcdq_rect rect,unsigned x,unsigned sx,const char*s){
 unsigned n=0;for(const unsigned char*p=(const unsigned char*)s;*p;p++)if((*p&0xc0)!=0x80)n++;
 if(!n)return 0;
 unsigned w=sx?(n*6u-1u)*sx:n*11u-1u;
#ifdef RT_AIS_MONO
 if(!sx&&rect.x==0u&&rect.y==16u&&x==90u&&strchr(s,'.'))w-=6u;
#else
 (void)rect;(void)x;
#endif
 return w;
}
void rt_tmr_ui_check_text(lcdq_rect r,unsigned x,unsigned top,unsigned sx,unsigned sy,const char *s){
 if(whole.y<32u&&(whole.x==0u||whole.x==132u||whole.x==188u||whole.x==192u))assert((sx>=2u||(whole.y<=16u&&(whole.x==0u||whole.x==132u)&&sx==0))&&sy>=2u);
 if(r.y==whole.y){assert(event_n<512);event[event_n].zone=whole;event[event_n].x=x;event[event_n].top=top;event[event_n].sx=sx;event[event_n].sy=sy;snprintf(event[event_n++].text,32,"%s",s);}
 unsigned n=0;for(const unsigned char *p=(const unsigned char *)s;*p;p++)if((*p&0xc0)!=0x80)n++;
 /* sx=0 marks the 10x14 menu face with an 11-pixel pitch. */
 if(!sx)assert(n<=(whole.w==224u?20u:whole.x==4u?8u:10u));
 if(x<whole.x||x+text_width(whole,x,sx,s)>whole.x+whole.w||top<whole.y||top+7u*sy>whole.y+whole.h){
  if(r.y==whole.y){fprintf(stderr,"frame %u zone %u,%u %ux%u text %s at %u,%u %ux%u\n",frame_no,whole.x,whole.y,whole.w,whole.h,s,x,top,sx,sy);issues++;}
 }
}
void rt_tmr_ui_check_pixel(lcdq_rect r,unsigned x,unsigned y,uint16_t color){
 (void)y;if(x<r.x||x>=r.x+r.w)return;
 ink_color[x]=color;
 if(ink[x]++){fprintf(stderr,"text overlap frame %u at %u,%u\n",frame_no,x,y);issues++;}
}
#endif
static void check_spacing(void){
#ifdef TMR_UI_VISUAL_TEST
 for(unsigned i=0;i<event_n;i++)for(unsigned j=i+1;j<event_n;j++){
  const TextEvent *a=&event[i],*b=&event[j];
  bool status=a->zone.y<32u&&b->zone.y<32u;
  bool card=a->zone.x==4u&&a->zone.w==192u&&a->zone.h==60u&&a->zone.y==b->zone.y&&b->zone.x==4u;
  if(!status&&!card)continue;
  if(a->x==b->x&&a->top==b->top)continue; /* redrawn model */
  unsigned na=0,nb=0;
  for(const unsigned char*p=(const unsigned char*)a->text;*p;p++)if((*p&0xc0)!=0x80)na++;
  for(const unsigned char*p=(const unsigned char*)b->text;*p;p++)if((*p&0xc0)!=0x80)nb++;
  if(!na||!nb)continue;
  unsigned wa=text_width(a->zone,a->x,a->sx,a->text),wb=text_width(b->zone,b->x,b->sx,b->text);
  unsigned gap=card&&a->top!=b->top?2u:status&&a->zone.y==0u&&b->zone.y==0u&&a->zone.x==0u&&b->zone.x==0u?6u:2u;
#ifdef RT_AIS_MONO
  if(a->zone.y==16u&&b->zone.y==16u&&a->zone.x==0u&&b->zone.x==0u)gap=4u;
#endif
  assert(a->x+wa+gap<=b->x||b->x+wb+gap<=a->x||a->top+7u*a->sy+gap<=b->top||b->top+7u*b->sy+gap<=a->top);
 }
#endif
}
static void snapshot(void){
 if(!out_dir||!case_name)return;
 char path[512];int n=case_name?snprintf(path,sizeof path,"%s/frame-%s.ppm",out_dir,case_name):snprintf(path,sizeof path,"%s/frame-%03u.ppm",out_dir,frame_no);frame_no++;
 assert(n>0&&(size_t)n<sizeof path);FILE *f=fopen(path,"wb");assert(f);
 fprintf(f,"P6\n240 320\n255\n");
 for(unsigned y=0;y<320;y++)for(unsigned x=0;x<240;x++){
  unsigned c=pixels[y][x];unsigned r=c>>11,g=(c>>5)&63,b=c&31;
  fputc(r*255/31,f);fputc(g*255/63,f);fputc(b*255/31,f);
 }
 assert(!fclose(f));
}
static int bus_start(void *ctx,lcdq_rect r,const uint8_t *b,size_t n,uint32_t now){
 (void)ctx;(void)now;assert(n==(size_t)r.w*r.h*2u&&n<=LCDQ_BYTES&&r.h<=LCDQ_ROWS);
 last_transfer=r;for(unsigned y=0;y<r.h;y++)for(unsigned x=0;x<r.w;x++){
  unsigned i=2u*(y*r.w+x);pixels[r.y+y][r.x+x]=(uint16_t)(b[i]<<8|b[i+1]);
  if(!rt_ui_inside(r.x+x,r.y+y)){assert(!pixels[r.y+y][r.x+x]);margin_writes++;}
 }
 return 0;
}
static int bus_poll(void *ctx,uint32_t now){(void)ctx;(void)now;return 1;}
static void guarded_render(void *ctx,unsigned id,const uint8_t *m,lcdq_rect r,unsigned y,uint8_t *out){
 (void)ctx;
#ifdef TMR_UI_VISUAL_TEST
 whole=q.zone[id].rect;if(id){whole.x-=RT_UI_INSET;whole.y-=RT_UI_INSET;}memset(ink,0,sizeof ink);
#endif
 uint8_t b[484];memset(b,0x5a,sizeof b);
 renderer(context,id,m,r,y,b+2);
#ifdef TMR_UI_VISUAL_TEST
 if(id)for(unsigned x=0;x<r.w;x++){unsigned lx=r.x-RT_UI_INSET+x;
  if(ink[lx]&&ink_color[lx]!=(uint16_t)((b[2+2*x]<<8)|b[3+2*x])){
   if(issues++<12)fprintf(stderr,"glyph overwritten frame %u zone %u at %u,%u\n",frame_no,id,lx,y-RT_UI_INSET);
  }
#ifdef RT_AIS_MONO
  if((id==22u&&lx>=188u)||(id==30u&&((lx>=36u&&lx<40u)||(lx>=50u&&lx<54u)||(lx>=86u&&lx<90u)||(lx>=127u&&lx<131u)||lx>=185u)))
   assert((uint16_t)((b[2+2*x]<<8)|b[3+2*x])==0x10c4u);
#endif
 }
#endif
 assert(b[0]==0x5a&&b[1]==0x5a&&b[2+2*r.w]==0x5a&&b[3+2*r.w]==0x5a);
 memcpy(out,b+2,2u*r.w);
}
static void drain(void){
 for(unsigned i=0;i<20000&&lcdq_pending(&q);i++)assert(!lcdq_service(&q,i));
 assert(!lcdq_pending(&q));
}
int bsp_panel_scene(lcdq_render r,void *c){
 renderer=r;context=c;memset(coverage,0,sizeof coverage);event_n=0;
 assert(!lcdq_pending(&q));lcdq_init(&q,(lcdq_bus){0,bus_start,bus_poll},guarded_render,0);return 0;
}
void bsp_panel_priority(unsigned id){assert(id<LCDQ_ZONES);lcdq_priority(&q,id);}
int bsp_panel_zone(unsigned id,lcdq_rect r,const void *model,size_t n){
 assert(id<LCDQ_ZONES&&r.w&&r.h&&r.x+r.w<=240&&r.y+r.h<=320&&n<=LCDQ_MODEL);
 if(id){assert(rt_ui_inside(r.x,r.y)&&rt_ui_inside(r.x+r.w-1,r.y+r.h-1));}
 if(!q.zone[id].gen&&id)for(unsigned y=r.y;y<r.y+r.h;y++)for(unsigned x=r.x;x<r.x+r.w;x++)
  assert(coverage[y][x]++==0);
 return lcdq_submit(&q,id,r,model,n);
}
static void key_marks(unsigned y){
 /* Centered long stroke; two distinct equal short strokes, no font. */
 for(unsigned x=0;x<224;x++){
  uint16_t want=x>=44&&x<68?0x46d6:x>=156&&x<166?0xfd68:x>=170&&x<180?0xfd68:0x0010;
  assert(P(y+2,x)==want);
 }
 assert(P(y,44)==0x0010&&P(y,45)==0x46d6);
 assert(P(y,156)==0x0010&&P(y,157)==0xfd68);
 assert(P(y+4,179)==0x0010&&P(y+4,178)==0xfd68);
}
static void fresh(RtTmrUi *u,TrDisplayView *v){
 unsigned old_margin=margin_writes;memset(u,0,sizeof *u);assert(!rt_tmr_ui_update(u,v,false,true));drain();check_spacing();snapshot();assert(margin_writes-old_margin==240u*320u-224u*304u);
 for(unsigned y=0;y<320;y++)for(unsigned x=0;x<240;x++){assert(coverage[y][x]==rt_ui_inside(x,y));if(!rt_ui_inside(x,y))assert(!pixels[y][x]);}
}
static void named(RtTmrUi *u,TrDisplayView *v,const char *label){case_name=label;fresh(u,v);case_name=0;}
static void transition(RtTmrUi *u,TrDisplayView *v){
 unsigned old_margin=margin_writes;bool first=!u->scene;event_n=0;assert(!rt_tmr_ui_update(u,v,false,true));drain();
 assert(margin_writes-old_margin==(first?RT_UI_PHYS_W*RT_UI_PHYS_H-RT_UI_W*RT_UI_H:0u));
 for(unsigned y=0;y<320;y++)for(unsigned x=0;x<240;x++){assert(coverage[y][x]==rt_ui_inside(x,y));if(!rt_ui_inside(x,y))assert(!pixels[y][x]);}
}
/* Check each discrete segment, including empty gaps and card frame. */
static void check_rssi(unsigned x,unsigned y,unsigned level,uint16_t bg,uint16_t edge){
 bool all=x==196u;unsigned width=all?24u:16u;
 for(unsigned row=0;row<16;row++)for(unsigned col=0;col<width;col++){
  uint16_t want=bg;
  if(row>=2u&&row<=12u&&(row-2u)%3u<2u){
   unsigned segment=(12u-row)/3u;
   if(all){for(unsigned c=0;c<level;c++)if(segment<=c&&col>=1u+c*5u&&col<5u+c*5u)want=0x07e0;}
   else if(segment<level&&col>=8u&&col<12u)want=0x07e0;
  }
  if(edge&&(row>=13u||col>=width-3u))want=edge;
  assert(P(y+row,x+col)==want);
 }
}
static unsigned top_of(unsigned top,unsigned idx,unsigned n,unsigned page){
 unsigned max=n>page?n-page:0;
 if(top>max)top=max;
 if(idx<top)top=idx;
 if(idx>=top+page)top=idx-page+1u;
 return top>max?max:top;
}
int main(int argc,char **argv){
 out_dir=argc>1?argv[1]:0;memset(pixels,0x7b,sizeof pixels);
 RtTmrUi u;TrDisplayView v={0};v.ais=tr_ais_defaults();v.rx=v.tx=-1;v.language=1;v.step_hz=12500;v.tot_s=60;
#ifdef RT_AIS_UNIFIED
 v.air=tr_air_defaults();v.air_capacity=6912;
#endif
 for(unsigned i=0;i<3;i++){v.row[i].enabled=true;v.row[i].mode=TR_DIRECT;v.row[i].hz=v.row[i].tx_hz=145620000;v.row[i].strength=70;}
 for(unsigned detail=0;detail<2;detail++)for(unsigned i=0;i<3;i++){
  v.diagnostic=detail;v.selected=i;fresh(&u,&v);
  assert(P(36+60*i,4)==0x07ff&&P(37+60*i,detail?51:219)==0x07ff);
  assert(P(36+60*i+4,8)!=0x07ff); /* no horizontal stripes */
  assert(P(36+60*((i+1)%3),4)!=0x07ff);
  v.station_control=true;fresh(&u,&v);assert(u.scene==(detail?3:1));assert(P(36+60*i,4)==0xffe0);unsigned mark_x=detail?64u:12u,mark_y=detail?202u:89u+60u*i;
  assert(P(mark_y,mark_x+1)==0x46d6);v.station_control=false;
 }
 /* Both screens: changing only strength repaints precisely one 16px high
    strip. Compare every pixel outside that rectangle and all signal levels. */
 static uint16_t before[320][240];
 for(unsigned detail=0;detail<2;detail++){
  v.diagnostic=detail;v.selected=0;v.station_control=false;
  for(unsigned which=0;which<3;which++){
   v.row[which].strength=0;fresh(&u,&v);
   unsigned x=detail?36u:196u,y=80u+60u*which,w=detail?16u:24u;
   uint16_t bg=which==0?0x2376:0x10c4,edge=which==0?0x07ff:0;
   check_rssi(x,y,0,bg,edge);
   uint32_t no_change=q.strips;v.row[which].strength=0;
   assert(!rt_tmr_ui_update(&u,&v,false,true));drain();
   assert(q.strips==no_change); /* same quantized level: no bus traffic */
   for(unsigned step=1;step<=8;step++){
    unsigned level=step<=4?step:8u-step;
    memcpy(before,pixels,sizeof pixels);
    uint32_t strips=q.strips,bytes=q.bytes;
    v.row[which].strength=(uint8_t)(level?1u+25u*(level-1u):0u);
    assert(!rt_tmr_ui_update(&u,&v,false,true));drain();
    assert(q.strips==strips+1u&&q.bytes==bytes+w*32u);
    assert(last_transfer.x==x+8u&&last_transfer.y==y+8u&&last_transfer.w==w&&last_transfer.h==16u);
    for(unsigned yy=0;yy<304;yy++)for(unsigned xx=0;xx<224;xx++)
     if(yy<y||yy>=y+16u||xx<x||xx>=x+w)assert(P(yy,xx)==B(yy,xx));
    check_rssi(x,y,level,bg,edge);
    if(level){unsigned same=q.strips;v.row[which].strength=(uint8_t)(25u*level);
     assert(!rt_tmr_ui_update(&u,&v,false,true));drain();assert(q.strips==same);}
   }
   snapshot();
  }
  for(unsigned y=0;y<320;y++)for(unsigned x=0;x<240;x++){assert(coverage[y][x]==rt_ui_inside(x,y));if(!rt_ui_inside(x,y))assert(!pixels[y][x]);}
  /* Background changes without a new scene must invalidate the RSSI too.
     All three cards use distinct strengths to expose stale fill or background. */
  unsigned x=detail?36u:196u;
  v.row[0].strength=100;v.row[1].strength=75;v.row[2].strength=50;
  v.rx=1;
  transition(&u,&v);
  check_rssi(x,80,4,0x2376,0x07ff);
  check_rssi(x,140,3,0x0220,0);
  check_rssi(x,200,2,0x10c4,0);
  case_name=detail?"RSSI-DETAIL":"RSSI-ALL";snapshot();case_name=0;
  v.station_control=true;v.selected=1;
  transition(&u,&v);
  check_rssi(x,80,4,0x10c4,0);
  check_rssi(x,140,3,0x2376,0xffe0);
  check_rssi(x,200,2,0x10c4,0);
  v.row[2].enabled=false;
  transition(&u,&v);
  check_rssi(x,200,0,0x10c4,0);
  v.row[2].enabled=true;v.station_control=false;v.rx=-1;v.tx=2;v.menu_blink=true;
  transition(&u,&v);
  check_rssi(x,80,0,0x10c4,0);
  check_rssi(x,140,0,0x2376,0x07ff);
  check_rssi(x,200,0,0x5000,0);
  v.menu_blink=false;transition(&u,&v);check_rssi(x,200,0,0x10c4,0);
  v.tx=-1;transition(&u,&v);
  check_rssi(x,80,4,0x10c4,0);
  check_rssi(x,140,3,0x2376,0x07ff);
  check_rssi(x,200,2,0x10c4,0);
 }
 /* Extreme labels and active/inactive VRS, in each voice layout. */
 TrDisplayView orig=v;
 for(unsigned detail=0;detail<2;detail++)for(unsigned mode=TR_MARINE;mode<=TR_MEMORY;mode++){
  v=orig;v.diagnostic=detail;v.selected=1;
  for(unsigned i=0;i<3;i++){
   v.row[i].mode=(TrMode)mode;v.row[i].channel=1999;
   v.row[i].hz=999999990u;v.row[i].tx_hz=145620000u;
   v.row[i].sql_level=9;v.row[i].mod=TR_FMW;
   strcpy(v.row[i].name,"ABCDEFGH");v.row[i].strength=100;v.row[i].age=3599;
   v.row[i].rx_type=1;v.row[i].tx_type=3;
  }
  v.row[0].enabled=false;v.row[1].tone_pending=v.row[1].signal=true;v.rx=2;
  fresh(&u,&v);
  assert(seen(4,36,"OFF")&&seen(4,96,"C")&&seen(4,156,"RX"));
  if(!detail)assert(seen(4,96,mode==TR_MEMORY?"ABCDEF":mode==TR_DIRECT?"999.99999":mode==TR_MARINE?"MAR1999":mode==TR_RIVER?"RIV1999":"AIR1999"));
  else{
   assert(seen(56,72,"999.99999")&&seen(56,112,"145.62000"));
   if(mode==TR_MEMORY)assert(seen_large(56,36,"ABCDEF",2,2)&&seen(56,170,"R: 67.0 Hz")&&seen(56,192,"T: D023I"));
  }
  v.rx=-1;v.tx=2;v.row[2].rssi_valid=true;fresh(&u,&v);
  assert(seen(4,156,"TX")&&!seen(4,96,"C"));
  if(detail)assert(seen(56,36,"C TX")&&seen(164,36,"----"));
  v.menu_blink=true;fresh(&u,&v);
  assert(seen(4,156,"TX")&&P(37+120+17,detail?9:10)==0x5000);

 }
 v=orig;
 /* Raw level and estimated dBm have an independent detail zone;
    disabled/stale levels still render placeholders in the same bounds. */
 v.diagnostic=true;v.selected=0;v.row[0].rssi_valid=v.row[0].dbm_valid=true;
 v.row[0].rssi_raw=160;v.row[0].dbm=-80;fresh(&u,&v);
 assert(seen(164,36,"~-80")&&seen(164,36,"RAW 160"));
 #ifdef RT_AIS_UNIFIED
 assert(seen(0,216,"NO AIS TARGETS")&&seen(0,216,"AUTO RX"));
 #else
 assert(seen(0,216,"AIS PAUSE")&&seen(0,216,"VOICE RX/TX"));
 #endif
 v.row[0].rssi_valid=v.row[0].dbm_valid=false;fresh(&u,&v);
 assert(seen(164,36,"----")&&seen(164,36,"RAW --"));
 v.diagnostic=false;
 unsigned cases=0;
 for(unsigned l=0;l<2;l++){
  v.language=l;
  for(unsigned eng=0;eng<
#if defined(RT_AIS_UNIFIED) && TR_FEATURE_TELEMETRY
  3
#else
  2
#endif
  ;eng++){
   unsigned count;const uint8_t*order=tr_menu_order(eng,&count);
   v.engineering=eng;
   for(unsigned idx=0;idx<count;idx++){
    unsigned m=idx==count?TR_MENU_AIR:order[idx];v.menu=m;v.submenu=0;v.menu_edit=false;v.menu_top=0;fresh(&u,&v);
    if(!idx&&(eng||!l))named(&u,&v,eng?(l?"SERVICE-EN":"SERVICE-RU"):"ROOT-RU");
    unsigned row=idx-top_of(0,idx,count,8);
    if(idx<count)assert(P(36+28*row,4)==0x07ff);
    for(unsigned i=0;i<8;i++){assert(q.zone[6+i].rect.w==96u&&q.zone[14+i].rect.x==112u);}
    key_marks(266);cases++;
    unsigned n=tr_menu_children_context(m,eng);
    if(!n&&m!=TR_MENU_ENGINEERING&&m!=TR_MENU_EXPERIMENTAL){
     v.menu_edit=true;v.menu_value=1;fresh(&u,&v);assert(P(36+28*row,104)==0xffe0);v.menu_edit=false;cases++;
    }
    for(unsigned sub=1;sub<=n;sub++){
     v.submenu=sub;v.submenu_top=0;v.menu_edit=false;fresh(&u,&v);
#ifdef RT_AIS_UNIFIED
     if(m==TR_MENU_STATUS){assert(u.scene==(sub>=TR_STATUS_HEAT_A?17:16));cases++;continue;}
#endif
     if(m==TR_MENU_AIR&&(sub==TR_AIR_START||sub==14||sub==TR_AIR_LAST)){
      char tag[32];snprintf(tag,sizeof tag,"AIR-%u-%u",l,sub);named(&u,&v,tag);
      if(sub==1)assert(menu_face(176,"DISC")&&menu_face(204,"+18 dB"));
     }
     row=1u+sub-1u-top_of(0,sub-1u,n,7);
     assert(P(36+28*row,4)==0x07ff&&P(36,4)!=0x07ff);
     if(m==TR_MENU_CHANNELS&&sub!=4){
      assert(occurrences(l?"NEW":"НОВЫЙ")==1&&occurrences(l?"EDIT":"ПРАВИТЬ")==1&&occurrences(l?"DELETE":"УДАЛИТЬ")==1);
      assert(seen(104,36,"0/64"));continue;
     }
#ifdef RT_AIS_UNIFIED
     
     if(m==TR_MENU_AIR&&sub==TR_AIR_START){assert(seen(104,64,l?"6912 SAMP":"6912 ОТСЧ"));continue;}
#endif
     v.menu_edit=true;v.menu_value=1;fresh(&u,&v);
     assert(P(36+28*row,104)==0xffe0&&P(36+28*row,4)==0x07ff);cases+=2;
    }
   }
  }
  v.engineering=false;v.menu=TR_MENU_ENGINEERING;v.submenu=0;v.engineering_warning=true;v.menu_edit=false;fresh(&u,&v);v.engineering_warning=false;
  v.menu=TR_MENU_CHANNELS;v.submenu=1;v.menu_edit=false;v.channel_open=true;
  tr_ce_begin(&v.channel_editor,156800000,TR_FMW);
  for(unsigned item=0;item<8;item++){
   v.channel_editor.item=item;v.channel_editor.stage=0;fresh(&u,&v);
   unsigned row=item-top_of(0,item,8,8);assert(P(36+28*row,4)==0x07ff);
   tr_ce_open(&v.channel_editor);fresh(&u,&v);assert(P(36+28*row,104)==0xffe0);cases+=2;
  }
  v.channel_open=false;v.submenu=2;v.channel_list=true;v.user_count=3;v.list_count=3;v.channel_cursor=2;
  strcpy(v.list_names[0],"CH001");strcpy(v.list_names[1],"CH002");strcpy(v.list_names[2],"CH003");fresh(&u,&v);
  assert(P(120,104)==0x07ff&&P(123,108)==0x2b3au&&seen(104,120,"CH002"));
  v.submenu=3;v.channel_delete=true;strcpy(v.list_name,"CH002");fresh(&u,&v);assert(P(120,104)==0xffe0);
  v.channel_list=v.channel_delete=false;v.user_count=v.list_count=0;v.channel_cursor=0;v.menu=0;v.submenu=0;v.edit=2;v.n=8;v.digits=33605000;fresh(&u,&v);
  assert(u.scene==1&&P(36+60*v.selected,4)==0xffe0&&seen(4,36+60*v.selected,"33605000_"));
  v.diagnostic=true;fresh(&u,&v);assert(u.scene==3&&P(72,56)==0xffe0&&seen(56,72,"33605000_"));v.diagnostic=false;v.edit=0;cases+=3;
 }
 /* Real status evidence: GPS data is not a GPS fix; battery unknown by
    default; received CSS uses the common table, never invented digits. */
 memset(&u,0,sizeof u);u.gps_state=1;u.ais_saved=2;u.battery_valid=true;u.battery_dv=82;v.battery=4;
 v.row[v.selected].received_type=1;v.row[v.selected].received_code=0;
 assert(!rt_tmr_ui_update(&u,&v,false,true));drain();snapshot();
 assert(seen(0,16,"GPS")&&!seen(0,16,"GPS RX")&&P(16,0)==0xffe0&&P(16,36)==0x10c4&&seen(0,16,"AIS")&&seen(0,16,"67.0")&&seen(132,0,"8.2V"));
 #ifdef RT_AIS_UNIFIED
 assert(seen(0,216,"NO AIS TARGETS"));
 #else
 assert(seen(0,216,"AIS PAUSE"));
 #endif
#ifdef RT_AIS_UNIFIED
 RtRxUnified shared={0};u.rx_shared=&shared;
 v.row[v.selected].received_type=2;
 for(unsigned mode=1;mode<=3;mode++){
  shared.mode=mode;u.ais_rx_off=mode==3;
  case_name=mode==1?"NAV1":mode==2?"NAV2":"NAV3";transition(&u,&v);snapshot();case_name=0;
  assert(seen(0,16,mode==1?"1":mode==2?"2":"3")&&seen(0,16,"AIS"));
#ifdef RT_AIS_MONO
  for(unsigned y=16;y<32;y++){
   for(unsigned x=36;x<40;x++)assert(P(y,x)==0x10c4);
   for(unsigned x=50;x<54;x++)assert(P(y,x)==0x10c4);
   for(unsigned x=86;x<90;x++)assert(P(y,x)==0x10c4);
   for(unsigned x=127;x<131;x++)assert(P(y,x)==0x10c4);
   for(unsigned x=185;x<188;x++)assert(P(y,x)==0x10c4);
  }
#else
  for(unsigned y=16;y<32;y++)for(unsigned dx=0;dx<7;dx++)
   assert(P(y,50+dx)==0x10c4&&P(y,67+dx)==0x10c4);
#endif
 }
 u.gps_state=3;transition(&u,&v);assert(seen(0,16,"GPS")&&P(16,35)==0x07e0&&P(16,36)==0x10c4);
 u.gps_state=1;u.rx_shared=NULL;u.ais_rx_off=false;v.row[v.selected].received_type=1;
 transition(&u,&v);
#ifdef RT_AIS_MONO
 static RtTmrAis rate_ais;
 u.ais_store=&rate_ais;u.now=1000u;v.row[v.selected].received_type=2;
 transition(&u,&v);assert(seen(0,16,"0.00"));
 for(unsigned i=1;i<=99u;i++){u.now=1000u+i*1000u;if(i==2u)rate_ais.frames[0]++;transition(&u,&v);check_spacing();}
 case_name="AIS-RATE-001";snapshot();case_name=0;
 assert(u.ais_rate.value==1u);
 u.now+=1000u;rate_ais.frames[1]+=99900u;transition(&u,&v);check_spacing();
 u.ais_rx_off=true;transition(&u,&v);assert(seen(0,16,"--"));check_spacing();
 u.ais_rx_off=false;u.now+=1000u;transition(&u,&v);
 rate_ais.frames[1]+=999u;u.now+=1000u;transition(&u,&v);assert(seen(0,16,"999"));check_spacing();
 case_name="AIS-RATE-999";snapshot();case_name=0;
 u.ais_store=NULL;v.row[v.selected].received_type=1;transition(&u,&v);
#endif
#endif
 /* Every battery level, plus an explicitly unknown state. The icon is always
    present; changing it only invalidates its own 36x16 pixel rectangle. */
 for(unsigned level=0;level<=4;level++){
  v.battery=(uint8_t)level;
  memcpy(before,pixels,sizeof pixels);uint32_t bytes=q.bytes,strips=q.strips;
  transition(&u,&v);assert(q.bytes==bytes+36u*16u*2u&&q.strips==strips+1u);
  for(unsigned y=0;y<304;y++)for(unsigned x=0;x<224;x++)
   if(y<16u||y>=32u||x<188u)assert(B(y,x)==P(y,x));
  uint16_t edge=level?0xffff:0xf800,fill=level==1?0xf800:0x07e0;
  assert(P(16,189)==edge&&P(31,218)==edge&&P(22,222)==edge);
  for(unsigned k=0;k<4;k++)for(unsigned j=0;j<6;j++)
   assert(P(19,192+6*k+j)==(k<level&&j<4?fill:0x10c4));
 }
 case_name="STATUS-BATTERY-FULL";snapshot();case_name=0;
 /* Voltage-only change stays in its own 60x16 stripe, not the header or cards. */
 memcpy(before,pixels,sizeof pixels);
 uint32_t voltage_bytes=q.bytes,voltage_strips=q.strips;
 u.battery_dv=81;transition(&u,&v);
 assert(q.bytes==voltage_bytes+1920u&&q.strips==voltage_strips+(16u+lcdq_strip_rows(60u)-1u)/lcdq_strip_rows(60u)&&seen(132,0,"8.1V"));
 for(unsigned y=0;y<304;y++)for(unsigned x=0;x<224;x++)
  if(y>=16u||x<132u||x>=192u)assert(B(y,x)==P(y,x));
 case_name="STATUS-BATTERY-VOLTAGE";snapshot();case_name=0;
 v.tx=0;transition(&u,&v);assert(seen(132,0,"~8.1V"));v.tx=-1;transition(&u,&v);
 u.battery_valid=false;transition(&u,&v);
 assert(!seen(132,0,"8.1V"));
 assert(P(16,189)==0xffe0&&P(31,218)==0xffe0&&P(17,201)==0xffe0);
 assert(seen(188,16,"?"));
 case_name="STATUS-BATTERY-UNKNOWN";snapshot();case_name=0;
 /* Status updates preserve all other fields even for the longest labels. */
 v.power=TR_HIGH;v.syl=false;v.notice=0;v.locked=false;u.gps_state=2;
 assert(!rt_tmr_ui_update(&u,&v,false,false));drain();
 assert(seen(0,0,"HI")&&seen(0,0,"AUTO")&&seen(132,0,"NO TX")&&seen(0,16,"GPS")&&P(16,0)==0xf800);
 case_name="STATUS-TX-LOCK";snapshot();case_name=0;
 assert(!rt_tmr_ui_update(&u,&v,true,false));drain();assert(seen(132,0,"RFERR"));
 v.locked=true;v.syl=true;transition(&u,&v);assert(seen(132,0,"LOCK")&&seen(0,0,"HI")&&seen(0,0,"SYL"));
 v.notice=1;transition(&u,&v);assert(seen(132,0,"SAVED")&&!seen(0,0,"HI"));
 v.notice=2;transition(&u,&v);assert(seen(132,0,"ERR"));
 v.notice=0;v.locked=false;v.power=TR_MID;u.gps_state=0;
 v.row[v.selected].received_type=3;v.row[v.selected].received_code=103;
 transition(&u,&v);assert(seen(0,0,"MID")&&seen(0,16,"GPS")&&P(16,0)==0);
 uint32_t tx_strips=q.strips,tx_bytes=q.bytes;
 assert(!rt_tmr_ui_tx_status(&u,true));drain();assert(P(0,223)==0xf800&&P(13,223)==0xf800);
 assert(q.strips==tx_strips+1u&&q.bytes==tx_bytes+32u*16u*2u);
 for(unsigned x=RT_UI_TX_X;x<RT_UI_W;x++)for(unsigned y=14;y<16;y++)assert(P(y,x)==0x10c4);
 assert(!rt_tmr_ui_tx_status(&u,false));drain();assert(P(0,223)==0x07e0&&P(13,223)==0x07e0);
 for(unsigned x=RT_UI_TX_X;x<RT_UI_W;x++)for(unsigned y=14;y<16;y++)assert(P(y,x)==0x10c4);

 /* Human-readable, realistic mixed-mode fixture (not synthetic UI blocks). */
 memset(&u,0,sizeof u);memset(&v,0,sizeof v);v.rx=1;v.tx=-1;v.language=0;v.selected=1;
 v.row[0]=(TrDisplayRow){.mode=TR_RIVER,.mod=TR_FMN,.channel=13,.hz=300100000u,.tx_hz=300100000u,.enabled=true,.sql_level=2,.age=75,.strength=38};
 v.row[1]=(TrDisplayRow){.mode=TR_MARINE,.mod=TR_FMW,.channel=16,.hz=156800000u,.tx_hz=156800000u,.enabled=true,.sql_level=3,.strength=85,.dbm_valid=true,.dbm=-97,.rssi_valid=true,.rssi_raw=160};
 v.row[2]=(TrDisplayRow){.mode=TR_MEMORY,.mod=TR_FMN,.hz=145600000u,.tx_hz=145000000u,.enabled=true,.sql_level=4,.strength=58,.signal=true,.tone_pending=true,.rx_type=1,.tx_type=2};
 strcpy(v.row[2].name,"REPEATER");
 /* End-to-end visual fixture driven by a known ADC12 sample, not a percent. */
 RtBattery sample={0};assert(rt_battery_observe(&sample,0,1224));
 u.battery_valid=sample.valid;u.battery_dv=sample.dv;v.battery=sample.level;
 transition(&u,&v);case_name="BATTERY-ADC1224";snapshot();case_name=0;
 assert(seen(132,0,"7.4V")&&v.battery==3);
 /* Use a fresh measurement of 8.4 V. */
 RtBattery full={0};assert(rt_battery_observe(&full,0,1394)&&full.dv==84&&full.level==4);
 u.battery_valid=full.valid;u.battery_dv=full.dv;v.battery=full.level;
 transition(&u,&v);case_name="ALL-RU-BATTERY84";snapshot();case_name=0;
 assert(seen(132,0,"8.4V"));
 for(unsigned x=132;x<145;x++)for(unsigned y=0;y<16;y++)assert(P(y,x)==0x10c4);
 for(unsigned k=0;k<4;k++)for(unsigned j=0;j<6;j++)assert(P(19,192+6*k+j)==(j<4?0x07e0:0x10c4));
 named(&u,&v,"ALL-RU");
 assert(seen_large(4,36,"РЕЧ13",4,4)&&seen_large(4,96,"МОР16",4,4)&&seen_large(4,156,"REPEAT",4,4));
 v.row[1].mode=TR_AVIA;v.row[1].channel=1;v.row[1].mod=TR_AM;
 named(&u,&v,"ALL-RU-AIR01");assert(seen_large(4,96,"АВИА01",4,4));
 v.row[1].channel=9999;named(&u,&v,"ALL-RU-AIR9999");assert(seen_large(4,96,"АВИА9999",3,3));
 v.row[1].mode=TR_MARINE;v.row[1].channel=16;v.row[1].mod=TR_FMW;
 v.diagnostic=true;named(&u,&v,"DETAIL-RU-MAR16");assert(seen_large(56,36,"МОР16",2,2));v.diagnostic=false;
 v.language=1;named(&u,&v,"ALL-EN");
 assert(seen_large(4,36,"RIV13",4,4)&&seen_large(4,96,"MAR16",4,4)&&seen_large(4,156,"REPEAT",4,4));
 v.tx=2;v.rx=-1;v.menu_blink=true;named(&u,&v,"ALL-TX");
 v.tx=-1;v.rx=1;v.diagnostic=true;named(&u,&v,"DETAIL-SIMPLEX");
 TrDisplayRow save=v.row[1];v.row[1]=(TrDisplayRow){.mode=TR_AVIA,.mod=TR_AM,.channel=121,.hz=121500000,.enabled=true,.sql_level=2};
 named(&u,&v,"DETAIL-AM");assert(seen(56,112,"RX ONLY")&&seen(56,72,"121.50000"));
 v.diagnostic=false;named(&u,&v,"ALL-AIR");assert(seen_large(4,96,"AIR121",4,4));
 v.row[1]=(TrDisplayRow){.mode=TR_DIRECT,.mod=TR_FMN,.hz=145620000,.tx_hz=145620000,.enabled=true,.sql_level=2,.age=3600};
 v.rx=-1;named(&u,&v,"ALL-VFO");assert(seen_large(4,96,"145.62000",3,3)&&!seen(4,96,"00s"));
 v.row[1]=save;v.rx=1;v.diagnostic=true;
 v.selected=2;named(&u,&v,"DETAIL-DUPLEX");
 v.edit=2;v.n=5;v.digits=14562;named(&u,&v,"DETAIL-INPUT");v.edit=0;
 v.menu=TR_MENU_SQL;v.submenu=0;v.menu_edit=false;v.sql_default=3;v.syl=false;
 named(&u,&v,"SQL-ROOT");
#ifdef RT_AIS_UNIFIED
 assert(occurrences("RADIO RX")==1&&occurrences("RADIO TX")==1);
#endif
 assert(seen(104,36,"LEVEL")&&seen(104,64,
#ifdef RT_AIS_UNIFIED
 "MODE (3)"
#else
 "MODE"
#endif
 ));
 v.submenu=TR_SQL_MENU_LEVEL;named(&u,&v,"SQL-AUTO");
 assert(occurrences("LEVEL")==1&&occurrences(
#ifdef RT_AIS_UNIFIED
 "MODE (3)"
#else
 "MODE"
#endif
 )==1&&seen(104,64,"3")&&seen(104,92,"AUTO"));
 v.submenu=TR_SQL_MENU_MODE;v.menu_edit=true;v.menu_value=1;named(&u,&v,"SQL-MODE-EDIT");
 assert(seen(104,64,"3")&&seen(104,92,"SYL")&&P(92,104)==0xffe0);
 v.menu_edit=false;v.syl=true;v.language=0;named(&u,&v,"SQL-SYL-RU");
 assert(occurrences("ПОРОГ ШП")==1&&occurrences(
#ifdef RT_AIS_UNIFIED
 "РЕЖ (3)"
#else
 "РЕЖИМ"
#endif
 )==1&&seen(104,64,"3")&&seen(104,92,"SYL"));
 #ifdef RT_AIS_UNIFIED
 v.submenu=TR_SQL_MENU_DAC;v.rx_dac_gain=8;named(&u,&v,"RX-GAIN-RU");assert(occurrences("УСИЛ. НЧ")==1&&seen(104,120,"8"));
 v.language=1;v.menu_edit=true;v.menu_value=15;named(&u,&v,"RX-GAIN-EDIT");assert(occurrences("AF GAIN")==1&&seen(104,120,"15"));
 v.menu_edit=false;
#endif
 v.language=1;v.syl=false;v.submenu=0;
 v.menu=TR_MENU_CHANNELS;v.submenu=0;named(&u,&v,"MENU-ROOT");assert(occurrences("NEW")==1);
 v.submenu=1;named(&u,&v,"MEMORY-NEW");assert(occurrences("NEW")==1&&seen(104,36,"0/64"));
 v.language=0;named(&u,&v,"MEMORY-NEW-RU");assert(occurrences("НОВЫЙ")==1);v.language=1;
 v.user_count=64;named(&u,&v,"MEMORY-FULL");assert(seen(104,36,"64/64")&&seen(104,64,"FULL"));v.user_count=0;
 v.submenu=2;named(&u,&v,"MEMORY-EMPTY");assert(seen(104,92,"EMPTY"));
 v.menu=TR_MENU_DISPLAY;v.submenu=2;v.light_time=120;named(&u,&v,"DISPLAY-LIGHT120");assert(seen(104,92,"120 s"));
 v.light_time=300;named(&u,&v,"DISPLAY-LIGHT300");assert(seen(104,92,"300 s"));
 v.menu_edit=true;v.menu_value=300;named(&u,&v,"DISPLAY-LIGHT300-EDIT");assert(seen(104,92,"300 s")&&P(92,104)==0xffe0);
 v.menu_edit=false;
 v.menu=TR_MENU_AIS;v.submenu=1;v.ais=tr_ais_defaults();named(&u,&v,"AIS-SETTINGS");assert(seen(104,64,
#ifdef RT_AIS_MONO
 "A"
#else
 "SMART"
#endif
 )
#ifdef RT_AIS_UNIFIED
 &&seen(104,92,"AUTO")
#else
 &&seen(104,92,"3")&&seen(104,120,"AUTO")
#endif
 );
 #ifdef RT_AIS_UNIFIED
 v.engineering=true;v.submenu=2;named(&u,&v,"AIS-PA5-GAIN");assert(seen(104,92,"+18 dB"));
#endif
 v.engineering=false;v.submenu=1;
 v.submenu=1;v.menu_edit=true;v.menu_value=TR_AIS_RX_B;named(&u,&v,"AIS-RX-EDIT");assert(seen(104,64,"B"));
 #ifdef RT_AIS_UNIFIED
 v.submenu=2;v.menu_value=0;named(&u,&v,"AIS-RANGE-EDIT");assert(seen(104,92,"0.25 NM"));
#else
 v.submenu=3;v.menu_value=0;named(&u,&v,"AIS-RANGE-EDIT");assert(seen(104,120,"0.25 NM"));
#endif
 v.menu_edit=false;v.language=0;named(&u,&v,"AIS-SETTINGS-RU");v.language=1;
 v.menu=TR_MENU_CHANNELS;v.submenu=1;v.menu_edit=false;v.channel_open=true;tr_ce_begin(&v.channel_editor,156800000,TR_FMW);
 transition(&u,&v);case_name="MEMORY-EDITOR";snapshot();case_name=0;
 assert(occurrences("NAME")==1&&seen(104,36,"CH001")&&seen(104,64,"156.80000")&&seen(104,92,"156.80000"));
 strcpy(v.channel_editor.draft.name,"REPEATER");tr_ce_open(&v.channel_editor);
 v.channel_editor.pos=TR_USER_NAME_MAX-1u;named(&u,&v,"MEMORY-NAME-EDIT");
 assert(menu_face(36,"REPEAT")&&P(36,104)==0xffe0&&occurrences("NAME")==1);
 v.channel_open=false;v.submenu=2;v.channel_list=true;v.user_count=2;v.list_count=2;v.channel_cursor=1;
 strcpy(v.list_names[0],"REPEATER");strcpy(v.list_names[1],"CH016");v.list_hz[0]=145600000;v.list_hz[1]=156800000;
 transition(&u,&v);case_name="MEMORY-LIST";snapshot();case_name=0;
 assert(menu_face(64,"REPEAT")&&seen(104,92,"145.60000"));
 v.submenu=3;v.channel_delete=true;strcpy(v.list_name,"REPEATER");transition(&u,&v);case_name="MEMORY-DELETE";snapshot();case_name=0;
 assert(seen(104,120,"DELETE?")&&seen(104,148,"REPEAT"));
 v.channel_list=v.channel_delete=false;v.menu=v.submenu=0;transition(&u,&v);
 v.diagnostic=false;transition(&u,&v);
#ifdef RT_AIS_UNIFIED
 static RtTmrAis ais_sample;RtStatus info={0};RtRxUnified rs={.mode=1,.enabled=7,.max_age_us=184000,.stat_sum_ms={300},.stat_max_ms={184},.stat_count={2},.deadline_misses=2,.scan_total_ms=900000,.scan_max_ms=600000,.scan_rounds=2,.scan_last_ms=600000,
#ifndef RT_AIS_MONO
 .scan_count={2},
#endif
.scan_slots={1000,2000},.scan_qualified=true,.scan_active=true,.scan_at_ms=2000,.scan_clock_ms=125000,.pred_ok=3,.pred_empty=1,.pred_abort=2,.soft_grants=4,.cool_decisions=5,.grants=10};
 rt_status_mark(&info,0,RT_STATUS_RX);rt_status_mark(&info,420000,RT_STATUS_TX);
 rt_status_mark(&info,450000,RT_STATUS_A);rt_status_mark(&info,700000,RT_STATUS_B);
 rt_status_mark(&info,940000,RT_STATUS_SWITCH);rt_status_mark(&info,1000000,RT_STATUS_IDLE);
 info.total[RT_STATUS_IDLE]+=5024000000ull; /* 01:23:45 session, rolling percentages unchanged */
 static RtTimeSync phase={.raw=20000000u,.phase_last=19000000u,.phase_rate=true,.locked=true,.hits=6,.ppm=-125,.uncertainty_ppm=250,.phase_error_us=500,.gps_rate=true,.gps_ppm=-126,.gps_uncertainty_ppm=80,.gps_trained=true,.residual_valid=true,.residual_us=-35};
 ais_sample.smart.time=&phase;
 info.gga_ok=true;info.hdop100=90;info.sats=12;info.gps_at=1000;
 info.gst_ok=true;info.lat_sd_cm=300;info.lon_sd_cm=400;info.gst_at=1000;
 info.batt_ok=true;info.batt_dv=76;info.batt_at=800;
 ais_sample.fast_ok=94;ais_sample.fast_rescued=6;ais_sample.frames[0]=59;ais_sample.frames[1]=41;
 ais_sample.store.own=(RtFix){.valid=true,.motion_valid=true,.lat_e7=599000000,.lon_e7=302000000,.ms=1000,.sog_ckn=620,.cog_cdeg=27400};
 ais_sample.store.records[0]=(RtAisRecord){.mmsi=123456789,.last_rx_ms=1000,.fix=ais_sample.store.own,.name="TEST"};
 ais_sample.store.records[0].fix.lat_e7+=1000000;
#ifndef RT_AIS_MONO
 rs.switch_stats[RT_RX_SW_WARM]=(RtRxSwitchStats){8000,2,5000};
 rs.switch_stats[RT_RX_SW_COLD]=(RtRxSwitchStats){18000,1,18000};
 rs.switch_stats[RT_RX_SW_AIS_READY]=(RtRxSwitchStats){21000,1,21000};
 rs.switch_stats[RT_RX_SW_AIS_BACK]=(RtRxSwitchStats){6000,1,6000};
#endif
 rs.grants=123;rs.scan_new_grants=87;
 rs.voice_visit_us=23000;rs.ready_us=21000;
 /* Distinct age/coverage samples across both bands and at the final
    cell of the grid. They are actual packed nibbles, not a mock palette. */
 rs.scan_clock_error_us=9000u;rs.age_valid=true;rs.age_tick=10;memset(rs.scan_age,0x22,sizeof rs.scan_age);
#ifndef RT_AIS_MONO
 rs.scan_age[0]=0x4a; /* A age 0 / B age 6 */
 rs.scan_age[1]=0xa6; /* A age 4 / B age 0 */
 /* Illustrative advancing rounds: different ages on both bands. */
 for(unsigned z=2;z<RT_RX_ZONES_PER_MIN-1u;z++){
  unsigned aa=(z/25u+z/7u)%10u,ab=(z/50u+z/13u+2u)%9u;
  rs.scan_age[z]=(uint8_t)(((10u-aa)&15u)|(((10u-ab)&15u)<<4));
  for(unsigned q=0;q<2;q++){
   unsigned n=q?(z%11u?3u:z%4u):(z/25u<12u?3u:z%4u);
   for(unsigned k=0;k<n;k++){unsigned slot=z*3u+k;if(slot>=8u)rs.scan_map[q][slot>>3]|=1u<<(slot&7u);}
  }
 }
 rs.scan_map[0][0]=7u; /* first zone complete A */
 rs.scan_map[1][0]=0x38u; /* second zone complete B */
#endif
 u.status=&info;u.rx_shared=&rs;u.ais_store=&ais_sample;u.now=1000;u.battery_valid=true;u.battery_dv=76;u.time_qualified=true;
 v.menu=TR_MENU_STATUS;v.menu_edit=false;v.engineering=0;v.menu_value=0;
 u.settle_free[0]=(RtSettleFree){.total=14000u,.min=5000u,.count=2u};
 u.settle_free[1]=(RtSettleFree){.total=20000u,.min=8000u,.count=2u};
 u.timing_valid=true;u.stack_guard_ok=true;u.gps_cap_max_us=35;u.gps_parse_max_us=210;u.gps_fifo_peak=15;u.gps_uart_errors=17;u.gps_stage_overruns=3;u.settle_max_us=10250;u.switch_max_us=5000;
 for(unsigned l=0;l<2;l++)for(unsigned pg=1;pg<=TR_STATUS_PAGES;pg++){
  rs.mode=l&&pg==TR_STATUS_SCAN?RT_RX_MODE_AIS:RT_RX_MODE_SHARED;
#ifdef RT_AIS_MONO
  rs.scan_band=(uint8_t)(1u<<l);
  if(pg==1){
   memset(rs.scan_map,0,sizeof rs.scan_map);memset(rs.scan_age,0x22,sizeof rs.scan_age);
   rt_rx_zone_stamp(&rs,l,0,l?4u:10u);rt_rx_zone_stamp(&rs,l,1,l?10u:6u);
   for(unsigned z=2;z<RT_RX_ZONES_PER_MIN-1u;z++){
    unsigned age=l?(z/50u+z/13u+2u)%9u:(z/25u+z/7u)%10u;
    rt_rx_zone_stamp(&rs,l,z,10u-age);
    unsigned n=l?(z%11u?3u:z%4u):(z/25u<12u?3u:z%4u);
    for(unsigned k=0;k<n;k++){unsigned slot=z*3u+k;if(slot>=8u)rs.scan_map[0][slot>>3]|=1u<<(slot&7u);}
   }
   rs.scan_map[0][0]=l?0x38u:7u;
  }
#endif
  if(pg==1&&l){v.menu=v.submenu=0;transition(&u,&v);v.menu=TR_MENU_STATUS;}
  if(pg>=TR_STATUS_HEAT_A){
   ais_sample.store.records[0].last_zone=3u;
   ais_sample.store.records[1]=(RtAisRecord){.mmsi=123456790,.last_rx_ms=1000,.last_zone=RT_RX_ZONES_PER_MIN+4u};
   ais_sample.store.records[2]=(RtAisRecord){.mmsi=123456791,.last_rx_ms=1000u-RT_TARGET_AGE_MS-1u,.last_zone=RT_RX_ZONES_PER_MIN};
  }
  v.language=l;v.submenu=pg;transition(&u,&v);
  if(pg>=TR_STATUS_HEAT_A){
   assert(u.scene==17);
#ifdef RT_AIS_MONO
   assert(occurrences(l?"AIS B MAP":"КАРТА A")==1);
   if(!l){
#else
   if(pg==TR_STATUS_HEAT_A){
#endif
    assert(P(64,12)==0x07e0&&P(65,18)==0x07e0&&P(64,20)==0x07ff&&P(65,20)==0x07ff);
    assert(P(64,28)==0xf800&&P(68,34)==0xf800);
   }else{
    assert(P(64,12)==0x001f&&P(65,12)==0x001f&&P(64,20)==0x07e0&&P(65,26)==0x07e0);
    assert(P(64,36)==0xf800&&P(68,42)==0xf800&&P(64,28)!=0xf800);
   }
   assert(P(238,204)==0x0000&&P(239,204)==0x0000);
   assert(P(69,12)==0x10c4); /* inter-row gutter */
   char tag[32];snprintf(tag,sizeof tag,"STATUS-%u-%u",l,pg);case_name=tag;snapshot();case_name=0;
   /* Half a 33.55 s tick: an intermediate RGB565 color, while
      confirmed live signals and expired zones remain invariant. */
   phase.mono=UINT64_C(1)<<(RT_RX_AGE_SHIFT-1u);transition(&u,&v);
#ifdef RT_AIS_MONO
   if(!l)assert(P(64,12)==0x47e0&&P(64,28)==0xf800);
#else
   if(pg==TR_STATUS_HEAT_A)assert(P(64,12)==0x47e0&&P(64,28)==0xf800);
#endif
   else assert(P(64,20)==0x47e0&&P(64,36)==0xf800);
   assert(P(238,204)==0x0000&&P(239,204)==0x0000);
   phase.mono=0;
   memset(&ais_sample.store.records[1],0,2u*sizeof(RtAisRecord));
   cases++;continue;
  }
  assert(u.scene==16);
  for(unsigned e=0;e<event_n;e++){
   const TextEvent *t=&event[e];
   if(t->zone.w!=224u||t->zone.y<36u||t->zone.y>=260u)continue;
   assert(t->sx==0u&&t->sy==2u&&strcmp(t->text,"?")&&strcmp(t->text,"OVF"));
   unsigned n=0;for(const unsigned char *p=(const unsigned char*)t->text;*p;p++)if((*p&0xc0)!=0x80)n++;
   assert(t->x==4u? n<=9u : n<=10u&&t->x+n*11u==221u);
  }
  if(pg==TR_STATUS_DISPATCH)assert(seen(0,36,l?"DISP 1s":"ДИСП 1с")&&seen(0,260,l?"PERIOD":"ПЕРИОД"));
  else if(pg==TR_STATUS_SCAN)assert(seen(0,260,"UP/DN"));
#ifdef RT_AIS_MONO
  if(pg==TR_STATUS_DISPATCH)assert(occurrences("42/3")==1&&occurrences("49/6")==1&&occurrences("150/184")==1&&occurrences("GRANT/NEW")==1&&occurrences("123/87")==1);
  if(pg==TR_STATUS_SCAN)assert(occurrences(l?"88.8%":"44.4%")==1&&occurrences(l?"44.4%":"88.8%")==0&&occurrences("123/600")==1&&occurrences("9.0")==1&&occurrences("450/600")==1&&occurrences("PAD MS")==1&&occurrences("NOW/LST S")==1);
  if(pg==TR_STATUS_AIS)assert(occurrences("94/6")==1&&occurrences("100")==1&&occurrences("NAMED/IMP")==1);
#else
  if(pg==TR_STATUS_DISPATCH)assert(occurrences("42/3")==1&&occurrences("25/24")==1&&occurrences("6/0")==1&&occurrences("150/184")==1&&occurrences("GRANT/NEW")==1&&occurrences("123/87")==1);
  if(pg==TR_STATUS_SCAN)assert(occurrences("44.4%")==1&&occurrences("88.8%")==1&&occurrences("66.6%")==1&&occurrences("123/600")==1&&occurrences("9.0")==1&&occurrences("450/600")==1&&occurrences("PAD MS")==1&&occurrences("NOW/LST S")==1);
  if(pg==TR_STATUS_AIS)assert(occurrences("94/6")==1&&occurrences("59/41")==1&&occurrences("NAMED/IMP")==1);
#endif
  if(pg==TR_STATUS_GPS)assert(occurrences("12/0.90")==1&&occurrences("5.0 m")==1&&occurrences("15/24")==1&&occurrences("14/3")==1);
  if(pg==TR_STATUS_TIME)assert(occurrences("-125/250")==1&&occurrences("750/-35")==1&&occurrences("0/6")==1&&occurrences("-126/80")==1&&occurrences("LOCK")==1&&occurrences("35/210")==1);
#ifdef RT_AIS_MONO
  if(pg==TR_STATUS_SYSTEM)assert(occurrences("7.6 V")==1&&occurrences("5.0/10.3")==1&&occurrences("01:23:45")==1&&occurrences("STACK")==1&&occurrences("OK")>=1&&seen(0,204,"7.0/5.0")&&seen(0,232,"10.0/8.0"));
#else
  if(pg==TR_STATUS_RF)assert(occurrences("4.0/5.0")==1&&occurrences("18.0/18.0")==1&&occurrences("21.0/21.0")==1&&occurrences("6.0/6.0")==1&&occurrences("10.3")==1);
  if(pg==TR_STATUS_SYSTEM)assert(occurrences("7.6 V")==2&&occurrences("01:23:45")==1&&occurrences("STACK")==1&&occurrences("OK")>=1&&seen(0,204,"7.0/5.0")&&seen(0,232,"10.0/8.0"));
#endif
  char tag[32];snprintf(tag,sizeof tag,"STATUS-%u-%u",l,pg);case_name=tag;snapshot();case_name=0;
  cases++;
 }
 v.language=0;v.submenu=TR_STATUS_DISPATCH;v.menu_value=1;transition(&u,&v);
 assert(seen(0,36,"ДИСП ВСЕ")&&seen(0,260,"ПЕРИОД"));v.menu_value=0;
 v.language=0;v.submenu=TR_STATUS_SCAN;rs.scan_qualified=false;rs.mode=RT_RX_MODE_AIS;transition(&u,&v);
#ifdef RT_AIS_MONO
 assert(occurrences("AIS B")==1&&occurrences("88.8%")==1);
 rs.scan_active=false;rs.scan_slots[0]=rs.scan_slots[1]=0;transition(&u,&v);assert(occurrences("AIS B")==1&&occurrences("0.0%")==0);
#else
 assert(occurrences("TOTAL CLK")==1&&occurrences("66.6%")==1);
 rs.scan_active=false;rs.scan_slots[0]=rs.scan_slots[1]=0;transition(&u,&v);assert(occurrences("TOTAL --")==1);
#endif
 v.menu=v.submenu=0;transition(&u,&v);v.menu=TR_MENU_STATUS;v.submenu=TR_STATUS_SCAN;
 rs.mode=RT_RX_MODE_TMR;transition(&u,&v);
#ifdef RT_AIS_MONO
 assert(seen(0,64,"AIS"));for(unsigned i=1;i<=5;i++)assert(seen(0,36+28*i,"--"));
#else
 assert(occurrences("TOTAL")==1&&occurrences("--")==7);
#endif
 v.menu=v.submenu=0;transition(&u,&v);
#endif
#ifdef TMR_UI_VISUAL_TEST
 assert(issues==0);
#endif
 puts("PASS: production TMR/AIS common menu, complete 224x304 safe-area coverage");
 printf("PASS: native TFT selection, 16-row bounded DMA geometry, menu/editor states and coverage: %u cases\n",cases);
}


