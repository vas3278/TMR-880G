/* Render actual production callback using 4-row DMA stripes. */
#include "tmr_ui.h"
#include "diagnostics/bsp_panel.h"
#include "../../triple/menu.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static lcdq_render renderer;static void *context;
static uint16_t pixels[320][240];static uint8_t coverage[320][240];
int bsp_panel_scene(lcdq_render r,void *c){renderer=r;context=c;memset(pixels,0,sizeof pixels);memset(coverage,0,sizeof coverage);return 0;}
void bsp_panel_priority(unsigned id){assert(id<32);}
unsigned bsp_panel_glyph(char c,unsigned y){assert(y<7);return c==' '?0:31;} /* font-independent geometry fixture */
int bsp_panel_zone(unsigned id,lcdq_rect r,const void *model,size_t n){
 assert(id<32&&r.w&&r.h&&r.x+r.w<=240&&r.y+r.h<=320&&n<=LCDQ_MODEL);
 uint8_t m[LCDQ_MODEL]={0};if(n)memcpy(m,model,n);
 for(unsigned top=r.y;top<r.y+r.h;top+=4){
  unsigned h=r.y+r.h-top;if(h>4)h=4;
  lcdq_rect strip={r.x,(uint16_t)top,r.w,(uint16_t)h};
  for(unsigned y=top;y<top+h;y++){
   uint8_t b[484];memset(b,0x5a,sizeof b);renderer(context,id,m,strip,y,b+2);
   assert(b[0]==0x5a&&b[1]==0x5a&&b[2+2*r.w]==0x5a&&b[3+2*r.w]==0x5a);
   for(unsigned x=0;x<r.w;x++){pixels[y][r.x+x]=(uint16_t)(b[2+2*x]<<8|b[3+2*x]);if(id)assert(coverage[y][r.x+x]++==0);}
  }
 }
 return 0;
}
static void key_marks(unsigned y){
 /* Centered long stroke; two distinct equal short strokes, no font. */
 for(unsigned x=0;x<240;x++){
  uint16_t want=x>=48&&x<72?0x46d6:x>=168&&x<178?0xfd68:x>=182&&x<192?0xfd68:0x0010;
  assert(pixels[y+2][x]==want);
 }
 assert(pixels[y][48]==0x0010&&pixels[y][49]==0x46d6);
 assert(pixels[y][168]==0x0010&&pixels[y][169]==0xfd68);
 assert(pixels[y+4][191]==0x0010&&pixels[y+4][190]==0xfd68);
}
static void fresh(RtTmrUi *u,TrDisplayView *v){memset(u,0,sizeof *u);assert(!rt_tmr_ui_update(u,v,false,true));}
int main(void){
 RtTmrUi u;TrDisplayView v={0};v.rx=v.tx=-1;v.language=1;v.step_hz=12500;v.tot_s=60;
 for(unsigned i=0;i<3;i++){v.row[i].enabled=true;v.row[i].mode=TR_DIRECT;v.row[i].hz=v.row[i].tx_hz=145620000;v.row[i].strength=70;}
 for(unsigned detail=0;detail<2;detail++)for(unsigned i=0;i<3;i++){
  v.diagnostic=detail;v.selected=i;fresh(&u,&v);
  assert(pixels[24+68*i][4]==0x07ff&&pixels[25+68*i][detail?55:235]==0x07ff);
  assert(pixels[24+68*i+4][8]!=0x07ff); /* no horizontal stripes */
  assert(pixels[24+68*((i+1)%3)][4]!=0x07ff);
  v.station_control=true;fresh(&u,&v);assert(u.scene==(detail?3:1));assert(pixels[24+68*i][4]==0xffe0);key_marks(242);v.station_control=false;
 }
 /* Raw level and estimated dBm have an independent detail zone;
    disabled/stale levels still render placeholders in the same bounds. */
 v.diagnostic=true;v.selected=0;v.row[0].rssi_valid=v.row[0].dbm_valid=true;
 v.row[0].rssi_raw=160;v.row[0].dbm=-80;fresh(&u,&v);
 assert(coverage[280][8]==1&&coverage[302][8]==1&&pixels[280][8]==0xffff&&pixels[302][10]==0xffff);
 v.row[0].rssi_valid=v.row[0].dbm_valid=false;fresh(&u,&v);
 assert(coverage[319][239]==1);
 v.diagnostic=false;
 unsigned cases=0;
 for(unsigned l=0;l<2;l++){v.language=l;
  for(unsigned m=1;m<=14;m++){
   v.menu=m;v.engineering=(m>=2&&m<=6)||m==8;v.submenu=0;v.menu_edit=false;fresh(&u,&v);
   for(unsigned y=28;y<320;y++)for(unsigned x=4;x<236;x++)assert(coverage[y][x]==1);
   key_marks(282);
   cases++;
   unsigned n=m==8?20:m==10?2:m==9||m==11||m==13?3:m==4||m==5?5:0;
   for(unsigned sub=1;sub<=n;sub++){
    v.submenu=sub;v.menu_edit=false;fresh(&u,&v);
    unsigned row=sub>8?7:sub-1;assert(pixels[28+31*row][4]==0x07ff);
    v.menu_edit=true;v.menu_value=1;fresh(&u,&v);
    assert(pixels[28+31*row][4]==0xffe0);assert(pixels[28+31*row+4][8]!=0xffe0);cases+=2;
   }
  }
  v.menu=9;v.submenu=1;v.menu_edit=false;v.channel_open=true;
  tr_ce_begin(&v.channel_editor,156800000,TR_FMW);
  for(unsigned item=0;item<8;item++){
   v.channel_editor.item=item;v.channel_editor.stage=0;fresh(&u,&v);assert(pixels[28+31*item][4]==0x07ff);
   tr_ce_open(&v.channel_editor);fresh(&u,&v);assert(pixels[28+31*item][4]==0xffe0);cases+=2;
  }
  v.channel_open=false;v.channel_list=true;v.list_count=3;v.channel_cursor=2;
  strcpy(v.list_names[0],"CH001");strcpy(v.list_names[1],"CH002");strcpy(v.list_names[2],"CH003");fresh(&u,&v);
  assert(pixels[59][4]==0x07ff);v.channel_delete=true;fresh(&u,&v);assert(pixels[28][4]==0xffe0);
  v.channel_list=v.channel_delete=false;v.menu=0;v.submenu=0;v.edit=2;v.n=8;v.digits=33605000;fresh(&u,&v);assert(pixels[90][4]==0xffe0);v.edit=0;cases+=3;
 }
 static RtTmrAis a;
 memset(&u,0,sizeof u);a.capture=true;a.samples=48000;a.stats_valid=a.rssi_valid=true;a.min=1000;a.max=3000;a.rms=100;a.rssi=160;
 a.store.records[0].mmsi=123456789;strcpy(a.store.records[0].name,"TEST SHIP");
 assert(!rt_tmr_ui_ais(&u,&a,0)&&u.scene==4);
 assert(!rt_tmr_ui_tx_status(&u,false)); /* must not overlay AIS header */
 assert(coverage[0][4]==1&&coverage[150][4]==1&&coverage[271][4]==1);
 a.compare=true;a.modem_state=2;a.modem_mode=2;a.corr_result.valid=a.modem_result.valid=true;
 a.corr_result.ok[0]=1;a.modem_result.ok[1]=2;a.corr_result.path=3;a.path_ok[2]=1;
 a.corr_result.last=(RtAisMessage){.mmsi=123456789,.type=1,.position=true,.sog_valid=true,.cog_valid=true,.fix={.valid=true,.lat_e7=-600000000,.lon_e7=300000000,.sog_ckn=1230,.cog_cdeg=9000}};
 a.modem_result.last=(RtAisMessage){.mmsi=987654321,.type=5,.named=true};strcpy(a.modem_result.last.name,"SHIP B");a.modem_result.channel=1;
 assert(!rt_tmr_ui_ais(&u,&a,0)&&u.scene==5);
 for(unsigned y=0;y<320;y++)for(unsigned x=4;x<236;x++)assert(coverage[y][x]==1);
 assert(pixels[27][8]==0x07ff&&pixels[137][8]==0xffe0); /* distinct path headings */
 assert(!rt_tmr_ui_tx_status(&u,false));
 a.baseline_enabled=true;u.scene=0;assert(!rt_tmr_ui_ais(&u,&a,0)&&u.scene==5);
 for(unsigned y=0;y<320;y++)for(unsigned x=4;x<236;x++)assert(coverage[y][x]==1);
 puts("PASS: independent AIS results, optional PA5 fallback and complete 240x320 zone coverage");
 printf("PASS: native TFT selection, 4-row DMA geometry, menu/editor states and coverage: %u cases\n",cases);
}

