#include "ais_model.h"
#include "ais_bits.h"
#include "ui_native.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static void put(uint8_t*p,unsigned at,unsigned n,uint32_t v){while(n--){unsigned k=at+n;if(v&1)p[k/8]|=1u<<(7-k%8);v>>=1;}}
static void packet(uint8_t*p,unsigned type,unsigned id){memset(p,0,53);put(p,0,6,type);put(p,8,30,id);}
static int feed(RtAisNmea*s,const char*p,RtAisMessage*m){unsigned ck=0;char b[100];for(const char*q=p+1;*q;q++)ck^=(unsigned char)*q;snprintf(b,sizeof b,"%s*%02X\r\n",p,ck);int r=0;for(char*q=b;*q;q++){int t=rt_ais_nmea_byte(s,(uint8_t)*q,100,m);if(t)r=t;}return r;}
static void armorize(const uint8_t*p,unsigned bits,char*out){for(unsigned i=0;i<(bits+5)/6;i++){unsigned v=0;for(unsigned j=0;j<6;j++){unsigned k=i*6+j;v=(v<<1)|(k<bits?((p[k/8]>>(7-k%8))&1):0);}out[i]=(char)(v<40?v+48:v+56);}out[(bits+5)/6]=0;}
static uint16_t crc(const uint8_t*p,unsigned n){uint16_t c=0xffff;for(unsigned i=0;i<n;i++){c^=p[i];for(unsigned j=0;j<8;j++)c=(uint16_t)((c>>1)^((c&1)?0x8408:0));}return c^0xffff;}
static int symbol(RtAisBits*s,unsigned bit,bool*level,RtAisMessage*m){if(!bit)*level=!*level;return rt_ais_symbol(s,*level,100,m);}
/* Feed actual stuffed NRZI bits; keep framing and FCS errors distinct. */
static int observed_frame(const uint8_t*p,unsigned bytes,unsigned extra,RtAisBitStats*t){
 RtAisBits b={0};RtAisMessage m;bool level=false;int r=0;
 rt_ais_symbol_observed(&b,level,0,&m,t);
 for(unsigned j=0;j<8;j++){if(!((0x7e>>j)&1u))level=!level;rt_ais_symbol_observed(&b,level,0,&m,t);}
 unsigned ones=0;
 for(unsigned j=0;j<bytes*8u+extra;j++){
  unsigned bit=j<bytes*8u?(p[j/8]>>(j%8))&1u:0u;
  if(!bit)level=!level;
  rt_ais_symbol_observed(&b,level,0,&m,t);
  ones=bit?ones+1:0;if(ones==5){level=!level;rt_ais_symbol_observed(&b,level,0,&m,t);ones=0;}
 }
 for(unsigned j=0;j<8;j++){if(!((0x7e>>j)&1u))level=!level;r=rt_ais_symbol_observed(&b,level,0,&m,t);}
 return r;
}
static void rect(void*c,int x,int y,int w,int h,uint16_t col){(void)c;(void)col;assert(x>=0&&y>=0&&w>0&&h>0&&x+w<=240&&y+h<=320);}
static void line(void*c,int x,int y,int ex,int ey,uint16_t col){rect(c,x,y,1,1,col);rect(c,ex,ey,1,1,col);}
static void text(void*c,int x,int y,int w,int h,const char*s,uint16_t col,unsigned font){(void)s;(void)font;rect(c,x,y,w,h,col);}
static void position_jump(void){
 RtAisStore s={0};RtAisMessage m={.mmsi=123456789,.type=1,.position=true,.sog_valid=true,.cog_valid=true};
 m.fix=(RtFix){.valid=true,.motion_valid=true,.lat_e7=600000000,.lon_e7=200000000,.ms=1000,.sog_ckn=930};assert(rt_ais_ingest(&s,&m,1000));
 m.fix=(RtFix){.valid=true,.motion_valid=true,.lat_e7=600043933,.lon_e7=199778734,.ms=313558,.sog_ckn=860};assert(rt_ais_ingest(&s,&m,313558));
 m.fix=(RtFix){.valid=true,.motion_valid=true,.lat_e7=577508800,.lon_e7=224789934,.ms=1093555,.sog_ckn=7650};assert(!rt_ais_ingest(&s,&m,1093555));
 assert(s.records[0].fix.ms==313558&&s.records[0].last_rx_ms==1093555);
 m.fix.ms=1513559;assert(rt_ais_ingest(&s,&m,m.fix.ms)); /* long gap permits reacquisition */
 puts("PASS reject implausible position jump without hiding radio contact");
}
static void extended_types(void){
 uint8_t p[53];RtAisMessage m;
 for(unsigned t=4;t<=11;t+=7){
  packet(p,t,273001234);put(p,79,28,(uint32_t)-600000);put(p,107,27,36000000);
  assert(rt_ais_decode(p,168,100,&m)==1&&m.position&&m.fix.valid&&m.fix.lon_e7==-10000000&&m.fix.lat_e7==600000000&&!m.fix.motion_valid);
  assert(rt_ais_decode(p,160,100,&m)<0);
  packet(p,t,273001234);put(p,79,28,108600000);assert(rt_ais_decode(p,168,100,&m)==1&&!m.fix.valid);
 }
 packet(p,21,992730001);put(p,43,6,2);put(p,49,6,21);put(p,164,28,1200000);put(p,192,27,36000000);
 assert(rt_ais_decode(p,272,100,&m)==1&&m.named&&!strcmp(m.name,"BU")&&m.fix.valid&&m.fix.lon_e7==20000000&&!m.fix.motion_valid);
 assert(rt_ais_decode(p,264,100,&m)<0);
 packet(p,27,273001234);put(p,44,18,(uint32_t)-600);put(p,62,17,36000);put(p,79,6,12);put(p,85,9,90);
 assert(rt_ais_decode(p,96,100,&m)==1&&m.fix.valid&&m.fix.lon_e7==-10000000&&m.fix.lat_e7==600000000&&m.fix.sog_ckn==1200&&m.fix.cog_cdeg==9000);
 packet(p,27,273001234);put(p,44,18,108600);put(p,79,6,63);put(p,85,9,511);
 assert(rt_ais_decode(p,96,100,&m)==1&&!m.fix.valid&&!m.sog_valid&&!m.cog_valid);
 puts("PASS extended AIS types 4/11/21/27: positions, names, lengths, invalid fields");
}
int main(void){position_jump();extended_types();
 uint8_t p[53];RtAisMessage m;packet(p,1,972123456);put(p,50,10,128);put(p,61,28,(uint32_t)-600000);put(p,89,27,36000000);put(p,116,12,900);
 assert(rt_ais_decode(p,168,100,&m)==1&&m.fix.lon_e7==-10000000&&m.fix.lat_e7==600000000&&m.fix.sog_ckn==1280&&m.fix.cog_cdeg==9000);
 char a[169],ln[90];armorize(p,168,a);snprintf(ln,sizeof ln,"!AIVDM,1,1,,A,%.28s,0",a);RtAisNmea nm={0};assert(feed(&nm,ln,&m)==1);
 uint16_t f=crc(p,21);p[21]=(uint8_t)f;p[22]=(uint8_t)(f>>8);assert(rt_ais_frame(p,23,100,&m)==1);p[0]^=1;assert(rt_ais_frame(p,23,100,&m)==-1);p[0]^=1;
 RtAisBits bs={0};bool level=false;rt_ais_symbol(&bs,level,100,&m);for(unsigned j=0;j<8;j++)symbol(&bs,(0x7e>>j)&1,&level,&m);
 unsigned ones=0;for(unsigned j=0;j<23*8;j++){unsigned bit=(p[j/8]>>(j%8))&1;symbol(&bs,bit,&level,&m);ones=bit?ones+1:0;if(ones==5){symbol(&bs,0,&level,&m);ones=0;}}
 int result=0;for(unsigned j=0;j<8;j++)result=symbol(&bs,(0x7e>>j)&1,&level,&m);assert(result==1&&m.mmsi==972123456);
 RtAisBitStats t={0};assert(observed_frame(p,23,0,&t)==1&&t.fcs_ok==1&&t.closed==1&&t.flags==2);
 p[0]^=1;assert(observed_frame(p,23,0,&t)==-1&&t.fcs_bad==1);p[0]^=1;
 assert(observed_frame(p,23,1,&t)==-1&&t.format_bad==1);
 uint8_t unsupported[53];packet(unsupported,6,972123456);
 f=crc(unsupported,21);unsupported[21]=(uint8_t)f;unsupported[22]=(uint8_t)(f>>8);
 assert(observed_frame(unsupported,23,0,&t)==0&&t.fcs_ok==2&&t.payload_bad==1);
 assert(t.flags==8&&t.closed==4&&t.closed==t.fcs_ok+t.fcs_bad+t.format_bad);
 RtAisStore s={0};assert(rt_ais_ingest(&s,&m,100));assert(rt_ais_ingest(&s,&m,200));assert(s.records[0].first_ms==100);
 packet(p,5,972123456);for(unsigned i=0;i<20;i++)put(p,112+6*i,6,1+i%26);armorize(p,424,a);
 snprintf(ln,sizeof ln,"!AIVDM,2,1,1,A,%.50s,0",a);assert(feed(&nm,ln,&m)==0);snprintf(ln,sizeof ln,"!AIVDM,2,2,1,A,%.21s,2",a+50);assert(feed(&nm,ln,&m)==1&&strlen(m.name)==20);assert(rt_ais_ingest(&s,&m,300)&&s.records[0].fix.ms==100);
 packet(p,18,123456789);put(p,46,10,1023);put(p,112,12,3600);assert(rt_ais_decode(p,168,100,&m)==1&&!m.sog_valid&&!m.cog_valid);
 s.own=(RtFix){.lat_e7=600000000,.lon_e7=-10000000,.ms=100,.sog_ckn=500,.cog_cdeg=0,.valid=true,.motion_valid=true};
 RtAisView v;rt_ais_analyze(&s,300,(RtAisPolicy){30,2,500},&v);assert(v.count==1&&v.top[0]==0&&v.rows[0].first_age_ms==200);
 RtUiCanvas canvas={0,rect,line,text};rt_ui_footer(&canvas,&s,&v);rt_ui_list(&canvas,&s,&v,0);rt_ui_plot(&canvas,&s,&v,2,false);
 TrDisplayView tv={0};tv.rx=tv.tx=-1;rt_ui_tmr(&canvas,&tv,false);rt_ui_tmr(&canvas,&tv,true);
 memset(&v,0,sizeof v);v.own_fix=v.own_motion=true;v.own_vy=2.f/24;v.count=3;memset(v.leaders,255,4);memset(v.top,255,2);
 v.leaders[1]=0;v.leaders[2]=1;for(unsigned i=0;i<3;i++)v.rows[i].motion=v.rows[i].position=true;
 v.rows[0].vx=2.f/17;v.rows[1].vx=2.f/21;v.rows[2].x=1.99f;v.rows[2].vx=.1f;
 assert(rt_ais_horizon(&v,2)==15);float x=1.99f,y=0,ex=3,ey=0;assert(rt_ais_clip(2,&x,&y,&ex,&ey)&&fabsf(ex-2)<.0001f);
 /* Two independent CPA threats must outrank the closer receding vessel.
    The repeat uses actual analysis ordering, not a hand-built view. */
 memset(&s,0,sizeof s);
 s.own=(RtFix){.lat_e7=0,.lon_e7=0,.ms=100,.sog_ckn=600,.cog_cdeg=9000,.valid=true,.motion_valid=true};
 for(unsigned i=0;i<3;i++){
  RtAisRecord *r=&s.records[i];r->mmsi=123456789u+i;r->first_ms=r->last_rx_ms=100;
  r->fix=(RtFix){.lat_e7=i==0?10000:i==1?20000:0,.lon_e7=i==0?100000:i==1?150000:-10000,
   .ms=100,.sog_ckn=600,.cog_cdeg=27000,.valid=true,.motion_valid=true};
  r->sog_valid=r->cog_valid=true;
 }
 rt_ais_analyze(&s,100,(RtAisPolicy){30,2,500},&v);
 assert(v.count==3&&v.rows[v.order[0]].mmsi==123456789u&&v.rows[v.order[1]].mmsi==123456790u);
 assert((v.rows[v.order[0]].flags&RT_AIS_CPA)&&(v.rows[v.order[1]].flags&RT_AIS_CPA));
 assert(rt_ais_find_selection(&v,123456790u,0)==1);
 s.records[0].emergency=false;s.records[0].mmsi=0;
 rt_ais_analyze(&s,100,(RtAisPolicy){30,2,500},&v);
 assert(rt_ais_find_selection(&v,123456790u,1)==0);
 assert(rt_ais_find_selection(&v,123456789u,0)==v.count);
 puts("AIS decode/frame/fragment/store/horizon and canvas bounds tests OK");return 0;
}

