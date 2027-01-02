#include "tmr_ui.h"
#include "../../triple/menu.h"
#include "tmr_ui_geometry.h"
#include "diagnostics/bsp_panel.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static lcdq q;
static lcdq_render renderer;static void *context;
static uint8_t coverage[320][240];
static uint16_t pixels[320][240];
#define P(y,x) pixels[(y)+RT_UI_INSET][(x)+RT_UI_INSET]
static unsigned margin_writes;
static RtTmrAis a;
static int start(void*c,lcdq_rect r,const uint8_t*b,size_t n,uint32_t now){
 (void)c;(void)now;assert(n==r.w*r.h*2u);
 for(unsigned y=0;y<r.h;y++)for(unsigned x=0;x<r.w;x++){unsigned i=2*(y*r.w+x);pixels[r.y+y][r.x+x]=(uint16_t)((b[i]<<8)|b[i+1]);if(!rt_ui_inside(r.x+x,r.y+y)){assert(!pixels[r.y+y][r.x+x]);margin_writes++;}}
 return 0;
}
static int poll(void*c,uint32_t n){(void)c;(void)n;return 1;}
static void render(void*c,unsigned id,const uint8_t*m,lcdq_rect r,unsigned y,uint8_t*out){
 (void)c;uint8_t b[484];memset(b,0x5a,sizeof b);renderer(context,id,m,r,y,b+2);
 assert(b[0]==0x5a&&b[1]==0x5a&&b[2+2*r.w]==0x5a&&b[3+2*r.w]==0x5a);
 memcpy(out,b+2,2*r.w);
}
int bsp_panel_scene(lcdq_render r,void *c){if(lcdq_pending(&q))return 1;renderer=r;context=c;memset(coverage,0,sizeof coverage);lcdq_init(&q,(lcdq_bus){0,start,poll},render,0);return 0;}
int bsp_panel_zone(unsigned id,lcdq_rect r,const void*m,size_t n){
 assert(id<LCDQ_ZONES&&r.w&&r.h&&r.x+r.w<=240&&r.y+r.h<=320&&n<=LCDQ_MODEL);
 if(id){assert(rt_ui_inside(r.x,r.y)&&rt_ui_inside(r.x+r.w-1,r.y+r.h-1));}
 if(id&&!q.zone[id].gen)for(unsigned y=r.y;y<r.y+r.h;y++)for(unsigned x=r.x;x<r.x+r.w;x++)assert(coverage[y][x]++==0);
 return lcdq_submit(&q,id,r,m,n);
}
void bsp_panel_priority(unsigned id){lcdq_priority(&q,id);}
void bsp_panel_metrics(uint32_t*b,uint32_t*s,unsigned*p){if(b)*b=q.bytes;if(s)*s=q.strips;if(p)*p=lcdq_pending(&q);}
static void drain(void){for(unsigned i=0;i<20000&&lcdq_pending(&q);i++)assert(!lcdq_service(&q,i));assert(!lcdq_pending(&q));}
static void page_at(RtTmrUi*u,unsigned p,bool sql,unsigned selected){a.page=(uint8_t)p;a.stats_page=sql;assert(!rt_tmr_ui_ais(u,&a,selected));drain();assert(!rt_tmr_ui_ais(u,&a,selected));drain();}
static void page(RtTmrUi*u,unsigned p,bool sql){page_at(u,p,sql,0);}
static void assert_selection(unsigned top,unsigned selected,unsigned count){
 assert(a.list_top==top&&a.list_count==count);
 for(unsigned row=0;row<RT_AIS_VISIBLE_TARGETS;row++){
  unsigned y=RT_UI_LIST_Y+row*RT_UI_LIST_H;
  bool active=count&&top+row==selected;
  assert(P(y+1u,0)==(active?0x07ffu:0x31aau));
  assert(P(y+2u,2)==(active?0x2b3au:0x31aau));
  assert(P(y+RT_UI_LIST_H-1u,0)==(active?0x07ffu:0x31aau));
 }
}
static void snapshot(const char *dir,const char *name){
 if(!dir)return;
 char path[512];int n=snprintf(path,sizeof path,"%s/frame-live-ais-%s.ppm",dir,name);
 assert(n>0&&(size_t)n<sizeof path);FILE*f=fopen(path,"wb");assert(f);
 assert(fprintf(f,"P6\n240 320\n255\n")>0);
 for(unsigned y=0;y<320;y++)for(unsigned x=0;x<240;x++){
  unsigned c=pixels[y][x],r=c>>11,g=(c>>5)&63,b=c&31;
  assert(fputc((r<<3)|(r>>2),f)!=EOF);assert(fputc((g<<2)|(g>>4),f)!=EOF);assert(fputc((b<<3)|(b>>2),f)!=EOF);
 }
 assert(!fclose(f));
}
static void check_exit(unsigned y,unsigned x){
 for(unsigned j=0;j<5;j++)for(unsigned i=0;i<24;i++){
  unsigned k=i%14;
  bool stroke=k<10&&((j>0&&j<4)||(k>0&&k<9));
  assert((P(y+j,x+i)==0xfd68)==stroke);
 }
}
static void check_palette(void){
 /* Black gaps must not survive scene transitions. */
 for(unsigned y=0;y<320;y++)for(unsigned x=0;x<240;x++){
  if(y>=RT_UI_INSET+16&&y<RT_UI_INSET+32&&x>=RT_UI_INSET&&x<RT_UI_INSET+36)continue; /* GPS OFF uses black. */
  assert((pixels[y][x]!=0)==rt_ui_inside(x,y));
 }
 assert(margin_writes==240u*320u-224u*304u);
}
static void vector_logic(void){
 RtAisView v={.own_fix=true,.count=2};
 v.rows[0]=(RtAisRow){.position=true,.motion=true,.vx=.1f};
 v.rows[1]=(RtAisRow){.position=true,.motion=true,.vx=.4f};
 float t=rt_ais_vector_time(&v,2,76);
 assert(t>0&&t*.4f*76/2<=18.001f);
 assert(fabsf(t*.4f/(t*.1f)-4)<.001f);
 v.rows[1].x=3;assert(rt_ais_vector_time(&v,2,76)>t);
 v.rows[0].stale=true;assert(!isfinite(rt_ais_vector_time(&v,2,76)));
}
static void range_logic(void){
 RtAisRange r={.effective=RT_AIS_RANGE_DEFAULT,.down_to=RT_AIS_RANGE_AUTO};RtAisView v={.own_fix=true,.count=1};bool outside=false;
 v.rows[0].position=true;v.rows[0].x=2.2f;
 assert(rt_ais_range_update(&r,RT_AIS_RANGE_AUTO,&v,0,&outside)==4&&!outside);
 v.rows[0].x=1.6f;
 assert(rt_ais_range_update(&r,RT_AIS_RANGE_AUTO,&v,100,&outside)==4);
 assert(rt_ais_range_update(&r,RT_AIS_RANGE_AUTO,&v,10099,&outside)==4);
 assert(rt_ais_range_update(&r,RT_AIS_RANGE_AUTO,&v,10100,&outside)==3);
 v.rows[0].x=1.9f;
 assert(rt_ais_range_update(&r,RT_AIS_RANGE_AUTO,&v,10200,&outside)==4);
 v.rows[0].x=1.8f; /* falls outside 84% of 2 NM: no decrease */
 assert(rt_ais_range_update(&r,RT_AIS_RANGE_AUTO,&v,30000,&outside)==4);
 assert(rt_ais_range_update(&r,RT_AIS_RANGE_AUTO,&v,50000,&outside)==4);
 v.rows[0].x=21;assert(rt_ais_range_update(&r,RT_AIS_RANGE_AUTO,&v,50001,&outside)==10&&!outside);
 v.rows[0].stale=true;assert(rt_ais_range_update(&r,RT_AIS_RANGE_AUTO,&v,60001,&outside)==10&&!outside);
 v.rows[0].stale=false;v.own_fix=false;
 assert(rt_ais_range_update(&r,RT_AIS_RANGE_AUTO,&v,80001,&outside)==10&&!outside);
 v.own_fix=true;
 for(unsigned i=0;i<RT_AIS_RANGE_COUNT;i++)assert(rt_ais_range_update(&r,i,&v,80002,&outside)==i&&outside);
 v.rows[0].x=0;assert(rt_ais_range_update(&r,RT_AIS_RANGE_AUTO,&v,UINT32_MAX-4999,&outside)==8);
 assert(rt_ais_range_update(&r,RT_AIS_RANGE_AUTO,&v,5000,&outside)==0&&!outside);
}
#ifdef RT_AIS_UNIFIED
static unsigned work_calls;
static void work_service(void){work_calls++;}
static bool model_has(unsigned zone,const char*needle){
 size_t n=strlen(needle);for(size_t i=0;i+n<=LCDQ_MODEL;i++)if(!memcmp(q.zone[zone].model+i,needle,n))return true;
 return false;
}
#endif
int main(int argc,char **argv){
 const char *dir=argc>1?argv[1]:NULL;range_logic();vector_logic();
 rt_tmr_ais_enter(&a);a.capture=true;a.schedule.phase=RT_AIS_LISTEN;
 TrDisplayView v={0};v.rx=v.tx=-1;v.language=1;v.row[0].mode=TR_MARINE;v.row[0].channel=16;
 RtTmrUi u={.ais_store=&a,.now=1000,.radio_view=&v};
 a.store.own=(RtFix){599500000,300000000,1000,9000,1200,true,true};
 for(unsigned i=0;i<48;i++){
  RtAisRecord*r=&a.store.records[i];r->mmsi=273000001+i;r->first_ms=1000;r->fix=(RtFix){599500000+(int32_t)i*1000,300000000+(int32_t)i*10000,1000,27000,1200,true,true};r->sog_valid=r->cog_valid=true;memcpy(r->name,"ABCDEFGHIJKLMNOPQRST",21);
 }
 a.store.records[0].mmsi=972000001;a.store.records[0].emergency=true;
 assert(!rt_tmr_ui_ais(&u,&a,0)&&!u.ais_drawn);drain();assert(!rt_tmr_ui_ais(&u,&a,0)&&u.ais_drawn);drain();assert(P(150,142)!=0x31aau);
#ifdef RT_AIS_UNIFIED
 RtAisView baseline=a.analysis;
 u.work_service=work_service;page(&u,0,false);u.work_service=0;
 assert(work_calls>=RT_NAV_CAP&&memcmp(&baseline,&a.analysis,sizeof baseline)==0);
#endif
 for(unsigned i=0;i<RT_AIS_RANGE_COUNT;i++){
  a.scale=(uint8_t)i;page(&u,0,false);check_palette();
  assert(P(48,61)==0x31aau);assert(P(74,142)==0x8c95u);
  assert(P(150,66)==0x8c95u);assert(P(215,223)==0x31aau);
  char name[16];snprintf(name,sizeof name,"plot-%u",i);snapshot(dir,name);
 }
 /* Compact AIS+radio VRS: independent 16x16 DMA zones. */
 for(unsigned i=0;i<3;i++){v.row[i].enabled=true;v.row[i].strength=(uint8_t)(i*25u);}
 page(&u,0,false);
 for(unsigned which=0;which<3;which++){
  unsigned top=80u+which*RT_UI_CARD_H;
  for(unsigned k=0;k<=4;k++){
   uint32_t strips=q.strips,bytes=q.bytes;
   v.row[which].strength=(uint8_t)(25u*k);page(&u,0,false);
   if(k){assert(q.strips==strips+1u&&q.bytes==bytes+512u);}
   for(unsigned y=0;y<16;y++)for(unsigned x=0;x<16;x++){
    bool lit=y>=2&&y<=12&&(y-2)%3<2&&(12-y)/3<k&&x>=8&&x<12;
    assert(P(top+y,44+x)==(lit?0x07e0:0x31aa));
   }
  }
 }
 v.row[0].strength=25;v.row[1].strength=50;v.row[2].strength=100;page(&u,0,false);
 snapshot(dir,"plot-rssi");
 v.row[2].enabled=false;page(&u,0,false);assert(P(212,52)==0x31aa);
 v.row[2].enabled=true;v.tx=1;page(&u,0,false);
 for(unsigned i=0;i<3;i++)assert(P(92+i*60,52)==0x31aa);
 v.tx=-1;page(&u,0,false);assert(P(212,52)==0x07e0);
 /* AUTO must include the farthest valid target; the test fixture has
    valid targets on both sides of the smallest scales. */
 u.battery_valid=true;u.battery_dv=81;v.battery=4;
 a.scale=RT_AIS_RANGE_AUTO;a.range.effective=0;page(&u,0,false);check_palette();
 assert(a.range.effective>0&&a.range.effective<RT_AIS_RANGE_COUNT);
 assert(model_has(22,"8.1V"));assert(P(19,192)==0x07e0&&P(0,223)==0x07e0);snapshot(dir,"plot-auto");
 u.battery_valid=false;
 a.store.records[47].fix.lon_e7=310000000;page(&u,0,false);
 assert(a.range.effective>=8);snapshot(dir,"plot-auto-outside");
 a.store.records[47].fix.lon_e7=300470000;
#ifdef RT_AIS_MONO
 a.settings.rx_mode=TR_AIS_RX_SMART;a.smart.active=false;page(&u,0,false);assert(model_has(1," A")&&!model_has(1,"SM"));
 a.settings.rx_mode=TR_AIS_RX_B;a.smart.active=true;page(&u,0,false);assert(model_has(1," B")&&!model_has(1,"SM"));snapshot(dir,"plot-fixed-b");a.smart.active=false;
#else
 a.settings.rx_mode=TR_AIS_RX_SMART;a.smart.active=false;page(&u,0,false);assert(model_has(1,"SM?"));snapshot(dir,"plot-smart-acquire");
 a.smart.active=true;page(&u,0,false);assert(model_has(1," SM")&&!model_has(1,"SM?"));snapshot(dir,"plot-smart");a.smart.active=false;
#endif
 a.settings.rx_mode=TR_AIS_RX_A;
 page(&u,1,false);check_palette();assert(P(33,0)==0x07ffu&&P(34,2)==0x2b3au&&P(74,0)==0x8c95u);check_exit(292,114);snapshot(dir,"list");
 v.language=0;page(&u,1,false);check_exit(292,114);snapshot(dir,"list-ru");v.language=1;
 /* All 20 name characters fit in the wider font. The metadata and
    bearing arrow share the lower half without overlapping. */
 for(unsigned row=0;row<RT_AIS_VISIBLE_TARGETS;row++){
  unsigned top=32+row*42;uint16_t bg=P(top+1,0);bool right=false;
  for(unsigned y=top+4;y<top+18;y++)for(unsigned x=190;x<220;x++)
   right|=P(y,x)!=bg;
  assert(right);
  if(row)for(unsigned y=top+20;y<top+42;y++)for(unsigned x=187;x<191;x++)
   assert(P(y,x)==bg);
 }

 /* Cursor moves through the six visible rows before scrolling, in both
    directions. Last page is always filled as far as possible. */
 page_at(&u,1,false,5);assert_selection(0,5,48);
 page_at(&u,1,false,6);assert_selection(1,6,48);
 page_at(&u,1,false,5);assert_selection(1,5,48);
 page_at(&u,1,false,0);assert_selection(0,0,48);
 page_at(&u,1,false,47);assert_selection(42,47,48);
 page_at(&u,1,false,99);assert_selection(42,47,48);
 RtAisRecord saved[48];memcpy(saved,a.store.records,sizeof saved);
 for(unsigned i=6;i<48;i++)memset(&a.store.records[i],0,sizeof a.store.records[i]);
 strcpy(a.store.records[0].name,"SEA PILOT");
 a.store.records[1].name[0]=0;
 strcpy(a.store.records[2].name,"BALTIC EXPLORER");
 strcpy(a.store.records[3].name,"ABCDEFGHIJKLMNOPQRST");
 strcpy(a.store.records[4].name,"NORD STAR");
 strcpy(a.store.records[5].name,"TUG 12");
 page_at(&u,1,false,1);assert_selection(0,1,6);
#ifdef RT_AIS_UNIFIED
 for(unsigned i=8;i<14;i++)assert(model_has(i,"kn"));
 assert(model_has(9,"12.0kn"));
#endif
 snapshot(dir,"list-font");
 /* A normal speed+distance string reaches beyond x=110 with the
    wider data font, unlike its previous 5-pixel-wide glyphs. */
 bool wide=false;
 for(unsigned y=32+2*42+24;y<32+2*42+38;y++)
  for(unsigned x=110;x<160;x++)wide|=P(y,x)!=P(y,0);
 assert(wide);
 #ifdef RT_AIS_UNIFIED
 a.store.records[0].mmsi=974000001;a.store.records[0].emergency=true;
 a.store.records[0].fix.lat_e7=0;a.store.records[0].fix.lon_e7=0;a.store.records[0].fix.sog_ckn=65500;
 page_at(&u,1,false,0);
 assert(model_has(8,"EPIRB")&&model_has(8,"655kn")&&model_has(8,">999NM"));
 snapshot(dir,"list-long-units");
#endif
 memcpy(a.store.records,saved,sizeof saved);

 for(unsigned i=3;i<48;i++)memset(&a.store.records[i],0,sizeof a.store.records[i]);
 page_at(&u,1,false,47);assert_selection(0,2,3);
 page_at(&u,1,false,1);assert_selection(0,1,3);snapshot(dir,"list-short-selection");
 unsigned expected=a.analysis.rows[a.analysis.order[1]].mmsi;
 page_at(&u,2,false,1);check_palette();assert(a.detail_mmsi==expected);check_exit(270,156);assert(P(272,56)!=0x46d6);snapshot(dir,"detail");
 v.language=0;page(&u,2,false);check_exit(270,156);snapshot(dir,"detail-ru");v.language=1;
#ifdef RT_AIS_UNIFIED
 /* Production renderer follows the shared MMSI without leaving detail. */
 u.ais_selection_mmsi=a.analysis.rows[a.analysis.order[0]].mmsi;
 page(&u,2,false);assert(a.detail_mmsi==u.ais_selection_mmsi);
 u.ais_selection_mmsi=a.analysis.rows[a.analysis.order[2]].mmsi;
 page(&u,2,false);assert(a.detail_mmsi==u.ais_selection_mmsi);
 page(&u,1,false);assert_selection(0,2,3);
 a.north_up=true;page(&u,0,false);assert(model_has(6,"N UP"));
 a.north_up=false;page(&u,0,false);assert(model_has(6,"COG UP"));
 u.ais_selection_mmsi=0;
#endif
#ifdef RT_AIS_UNIFIED
 assert(rt_tmr_mob_mark(&a,u.now));RtFix marked=a.mob;
 a.store.own.lon_e7+=10000;assert(rt_tmr_mob_mark(&a,u.now)&&a.mob.lon_e7==marked.lon_e7);
 page(&u,3,false);assert(model_has(8,"LOCAL MOB")&&model_has(8,"SAVED")&&model_has(9,"DIST"));snapshot(dir,"mob");
 a.store.own.valid=false;page(&u,3,false);assert(model_has(9,"NO OWN GPS")&&model_has(9,"--"));
 a.mob.valid=false;assert(!rt_tmr_mob_mark(&a,u.now));page(&u,3,false);assert(model_has(8,"NO FIX"));snapshot(dir,"mob-no-fix");
 a.store.own.valid=true;a.store.own.lon_e7=marked.lon_e7;
 RtAisRecord old=a.store.records[0];
 a.store.records[0]=(RtAisRecord){.mmsi=970000001,.emergency=true,.fix=marked,.last_rx_ms=u.now};
 a.store.records[0].fix.lat_e7+=10000;a.rescue_mmsi=970000001;
 page(&u,3,false);assert(model_has(8,"AIS SART")&&model_has(8,"970000001"));snapshot(dir,"sart");
 a.store.records[0].fix.ms=u.now-RT_TARGET_AGE_MS-1;
 page(&u,3,false);assert(model_has(9,"TARGET OLD")&&model_has(10,"NO DIRECTION"));snapshot(dir,"sart-old");
 a.store.records[0]=old;a.rescue_mmsi=0;
 a.survival.mode=RT_SURV_WATCH;page(&u,0,false);assert(model_has(22,"SURV"));a.survival.mode=RT_SURV_OFF;
#endif
 for(unsigned i=0;i<3;i++)memset(&a.store.records[i],0,sizeof a.store.records[i]);
 page_at(&u,1,false,2);assert_selection(0,0,0);snapshot(dir,"list-empty");
 memcpy(a.store.records,saved,sizeof saved);
 a.fast_ok=123;a.fast_rescued=45;u.gps_state=3;
#ifndef RT_AIS_MONO
 a.legacy_ok=67;
#endif
#ifndef RT_AIS_UNIFIED
 page(&u,0,true);check_palette();assert(P(33,0)==0x31aau);
 #ifdef RT_AIS_UNIFIED
 assert(model_has(3,"OPTIMUM"));assert(model_has(2,"AIS SQL 3"));
 #if RT_ML_SPS==4
 assert(model_has(4,"FAST 123")&&model_has(4,"RESCUE 45"));
 #endif
 #endif
 check_exit(266,156);assert(P(268,56)==0x46d6);snapshot(dir,"statistics");
 v.language=0;page(&u,0,true);check_exit(266,156);snapshot(dir,"statistics-ru");v.language=1;
 #endif
 a.store.own.valid=false;page(&u,0,false);check_palette();snapshot(dir,"no-gps");
 assert(!rt_tmr_ui_update(&u,&v,false,true));drain();assert(!rt_tmr_ui_update(&u,&v,false,true));drain();
 /* Voice and mode1-shared are the same scene; save only the latter. */
 #ifdef RT_AIS_UNIFIED
 /* Dedicated AIS uses the entire plot, without voice cards or footer. */
 u.gps_state=1;u.tmr_rx_off=true;a.settings.rx_mode=TR_AIS_RX_SMART;page(&u,0,false);check_palette();
 assert(model_has(30,"RXOFF")&&model_has(1,"TMR RX OFF"));
 for(unsigned i=8;i<=10;i++)assert(!q.zone[i].gen);
 assert(q.zone[5].gen&&q.zone[29].gen&&q.zone[28].gen);
 for(unsigned y=48;y<300;y++)for(unsigned x=0;x<224;x++)assert(coverage[y+8][x+8]==1);
 assert(P(150,17)==0x8c95&&P(150,207)==0x8c95&&P(55,112)==0x8c95&&P(245,112)==0x8c95);
 u.tmr_rx_off=false;page(&u,0,false);assert(q.zone[8].gen&&q.zone[5].gen&&P(150,66)==0x8c95);
 u.tmr_rx_off=true;a.store.own.valid=true;a.store.own.ms=u.now;page(&u,0,false);
 assert(P(150,112)==0xffff&&!q.zone[8].gen);
 snapshot(dir,"mode2-ais-only");
 page(&u,1,false);assert(model_has(30,"RXOFF"));
 v.menu=TR_MENU_STATUS;v.submenu=TR_STATUS_SCAN;
 assert(!rt_tmr_ui_update(&u,&v,false,true));drain();assert(!rt_tmr_ui_update(&u,&v,false,true));drain();
 assert(model_has(30,"RXOFF")&&model_has(6,"SCAN"));v.menu=v.submenu=0;
 u.tmr_rx_off=false;u.ais_rx_off=true;
 assert(!rt_tmr_ui_update(&u,&v,false,true));drain();assert(!rt_tmr_ui_update(&u,&v,false,true));drain();
 assert(model_has(5,"AIS RX OFF"));snapshot(dir,"mode3-tmr-only");
 u.ais_rx_off=false;assert(!rt_tmr_ui_update(&u,&v,false,true));drain();assert(!model_has(5,"AIS RX OFF"));
 snapshot(dir,"mode1-shared");puts("PASS: modes 1/2/3 UI flags, exclusive RX OFF labels");
 #endif
 /* Fully populated card: static and dynamic data in fixed order; last
    row fits without colliding with the soft-key footer. */
 memset(&a.store,0,sizeof a.store);
 u.now=500000;
 a.store.own=(RtFix){599500000,300000000,u.now,9000,1200,true,true};
 a.store.records[0]=(RtAisRecord){.mmsi=273210920,.first_ms=u.now,.last_rx_ms=u.now,
  .fix={599500000,301000000,u.now,27000,1200,true,true},.sog_valid=true,.cog_valid=true,
  .ship_type=70,.length_m=120,.beam_m=18,.name="TEST CARGO"};
 u.ais_selection_mmsi=a.store.records[0].mmsi;
 page(&u,2,false);check_palette();
 static const char *const detail_order[]={"TYPE","SIZE m","AGE","POSITION","SOG","COG","DIST","BRG","CPA","TCPA","REL","CLOSE"};
 for(unsigned i=0;i<12;i++)assert(model_has(9+i,detail_order[i]));
 assert(model_has(9,"CARGO")&&model_has(10,"120x18")&&model_has(20,"+741m/min"));
 snapshot(dir,"detail-full");
 a.store.records[0].length_m=0x8000u|1022u;a.store.records[0].beam_m=0x80u|126u;
 page(&u,2,false);assert(model_has(10,"1022+x126+"));snapshot(dir,"detail-max-size");
 a.store.records[0].fix.cog_cdeg=9000;a.store.records[0].fix.sog_ckn=2400;
 page(&u,2,false);assert(model_has(18,"CLOSE")&&model_has(18,"-370m/min"));snapshot(dir,"detail-receding");
 a.store.records[0]=(RtAisRecord){.mmsi=273210920,.first_ms=u.now,.last_rx_ms=u.now,.ship_type=36};
 page(&u,2,false);assert(model_has(9,"SAILING")&&model_has(10,"NO POS"));
 for(unsigned i=11;i<=20;i++)for(unsigned j=0;j<52;j++)assert(!q.zone[i].model[j]);
 snapshot(dir,"detail-static-only");
 /* AtoN subtype is inserted only for aids and cannot displace ship data. */
 a.store.records[0]=(RtAisRecord){.mmsi=992730001,.first_ms=u.now,.last_rx_ms=u.now,
  .fix={599500000,301000000,u.now,0,0,true,false},.aton=true,.stationary=true,
  .aton_type=20,.length_m=12,.beam_m=8,.name="NORTH MARK"};
 u.ais_selection_mmsi=a.store.records[0].mmsi;page(&u,2,false);
 assert(model_has(9,"ATON")&&model_has(10,"N CARD F")&&model_has(11,"12x8"));snapshot(dir,"detail-aton");
 a.store.records[0].virtual_aid=true;a.store.records[0].aton_type=13;a.store.records[0].length_m=0;a.store.records[0].beam_m=0;
 page(&u,2,false);assert(model_has(9,"VIRT ATON")&&model_has(10,"PORT B")&&model_has(11,"AGE"));snapshot(dir,"detail-virtual-aton");
 a.store.records[0]=(RtAisRecord){.mmsi=2730001,.first_ms=u.now,.last_rx_ms=u.now,.base=true,.stationary=true};
 u.ais_selection_mmsi=a.store.records[0].mmsi;page(&u,2,false);
 assert(model_has(9,"BASE")&&model_has(10,"NO POS"));snapshot(dir,"detail-base");
 static const unsigned emergency_ids[]={970000001,972000001,974000001};
 static const char *const emergency_types[]={"SART","MOB","EPIRB"};
 for(unsigned i=0;i<3;i++){
  a.store.records[0]=(RtAisRecord){.mmsi=emergency_ids[i],.first_ms=u.now,.last_rx_ms=u.now,.emergency=true,.ship_type=70};
  u.ais_selection_mmsi=a.store.records[0].mmsi;page(&u,2,false);
  assert(model_has(9,emergency_types[i])&&!model_has(9,"CARGO"));
 }
 /* Contact time and navigational fix age must never alias. */
 memset(&a.store,0,sizeof a.store);
 RtAisMessage contact={.mmsi=273210920,.position=true};
 u.now=500000;
 /* A CRC-valid position report with unavailable coordinates: only MMSI. */
 (void)rt_ais_ingest(&a.store,&contact,u.now);
 u.ais_selection_mmsi=contact.mmsi;
 for(unsigned mode=0;mode<2;mode++){
  u.tmr_rx_off=mode!=0;page(&u,0,false);
  assert(a.analysis.count==1&&model_has(5,"273210920 NO POS")&&!model_has(5,"OLD"));
  assert(!a.analysis.rows[0].position&&!a.analysis.rows[0].motion);
  page(&u,1,false);assert(model_has(8,"NO POSITION")&&!model_has(8,"OLD"));
  page(&u,2,false);assert(model_has(9,"NO POS")&&!model_has(9,"OLD")&&!model_has(10,"--"));
 }
 /* Static name arriving before coordinates, including maximum-length name. */
 contact.position=false;contact.named=true;memcpy(contact.name,"ABCDEFGHIJKLMNOPQRST",21);
 assert(rt_ais_ingest(&a.store,&contact,u.now));
 for(unsigned mode=0;mode<2;mode++){
  u.tmr_rx_off=mode!=0;page(&u,0,false);
  assert(model_has(5,"ABCDEFGHIJKLM NO POS")&&!model_has(5,"OLD"));
  page(&u,1,false);
  assert(model_has(8,"ABCDEFGHIJKLMNOPQRST")&&model_has(8,"273210920  NO POS"));
  page(&u,2,false);assert(model_has(9,"NO POS"));
 }
 contact.named=false;contact.position=true;contact.fix=(RtFix){599500000,300000000,u.now,0,0,true,false};
 assert(rt_ais_ingest(&a.store,&contact,u.now));
 for(unsigned mode=0;mode<2;mode++){
  u.tmr_rx_off=mode!=0;page(&u,0,false);
  assert(model_has(5,"ABCDEFGHIJKLMNOPQRST")&&!model_has(5,"NO POS")&&!model_has(5,"OLD"));
  page(&u,2,false);assert(model_has(10,"OK"));
 }
 u.now+=RT_TARGET_AGE_MS;
 page(&u,2,false);assert(model_has(10,"OK"));
 u.now++;
 a.store.own=contact.fix;a.store.own.ms=u.now;
 contact.fix.valid=false;
 (void)rt_ais_ingest(&a.store,&contact,u.now);
 for(unsigned mode=0;mode<2;mode++){
  u.tmr_rx_off=mode!=0;page(&u,0,false);
  assert(a.analysis.count==1&&a.analysis.own_fix&&!a.analysis.rows[0].position);
  assert(model_has(5,"ABCDEFGHIJKLMNOP OLD")&&!model_has(5,"NO POS"));
  page(&u,1,false);assert(model_has(8,"273210920  OLD"));
  page(&u,2,false);assert(model_has(10,"OLD"));
 }
 assert(a.store.records[0].fix.ms!=u.now&&a.analysis.leaders[3]==255);
 u.now+=RT_TARGET_AGE_MS+1;page(&u,1,false);assert(!a.analysis.count);
 puts("PASS: new MMSI/name NO POS, valid fix, expiry OLD, both RX modes and detail");
 assert(margin_writes==RT_UI_PHYS_W*RT_UI_PHYS_H-RT_UI_H*RT_UI_W);
 for(unsigned y=0;y<RT_UI_PHYS_H;y++)for(unsigned x=0;x<RT_UI_PHYS_W;x++)if(!rt_ui_inside(x,y))assert(!pixels[y][x]);
 puts("PASS: live AIS monitor, 48-target list, all scales, GPS loss, SQL and voice footer; guarded pixel stripes, no zone overlap");
}
