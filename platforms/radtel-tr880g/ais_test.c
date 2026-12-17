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
static void rect(void*c,int x,int y,int w,int h,uint16_t col){(void)c;(void)col;assert(x>=0&&y>=0&&w>0&&h>0&&x+w<=240&&y+h<=320);}
static void line(void*c,int x,int y,int ex,int ey,uint16_t col){rect(c,x,y,1,1,col);rect(c,ex,ey,1,1,col);}
static void text(void*c,int x,int y,int w,int h,const char*s,uint16_t col,unsigned font){(void)s;(void)font;rect(c,x,y,w,h,col);}
int main(void){
 uint8_t p[53];RtAisMessage m;packet(p,1,972123456);put(p,50,10,128);put(p,61,28,(uint32_t)-600000);put(p,89,27,36000000);put(p,116,12,900);
 assert(rt_ais_decode(p,168,100,&m)==1&&m.fix.lon_e7==-10000000&&m.fix.lat_e7==600000000&&m.fix.sog_ckn==1280&&m.fix.cog_cdeg==9000);
 char a[169],ln[90];armorize(p,168,a);snprintf(ln,sizeof ln,"!AIVDM,1,1,,A,%.28s,0",a);RtAisNmea nm={0};assert(feed(&nm,ln,&m)==1);
 uint16_t f=crc(p,21);p[21]=(uint8_t)f;p[22]=(uint8_t)(f>>8);assert(rt_ais_frame(p,23,100,&m)==1);p[0]^=1;assert(rt_ais_frame(p,23,100,&m)==-1);p[0]^=1;
 RtAisBits bs={0};bool level=false;rt_ais_symbol(&bs,level,100,&m);for(unsigned j=0;j<8;j++)symbol(&bs,(0x7e>>j)&1,&level,&m);
 unsigned ones=0;for(unsigned j=0;j<23*8;j++){unsigned bit=(p[j/8]>>(j%8))&1;symbol(&bs,bit,&level,&m);ones=bit?ones+1:0;if(ones==5){symbol(&bs,0,&level,&m);ones=0;}}
 int result=0;for(unsigned j=0;j<8;j++)result=symbol(&bs,(0x7e>>j)&1,&level,&m);assert(result==1&&m.mmsi==972123456);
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
 puts("AIS decode/frame/fragment/store/horizon and canvas bounds tests OK");return 0;
}
