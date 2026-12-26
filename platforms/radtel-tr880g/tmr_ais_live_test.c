#include "tmr_ais_live.h"
#include "ais_mlse_model.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static RtTmrAis a;
static uint16_t pcm[4096];
static int8_t level[600];
static unsigned n;
static void bit(unsigned b){assert(n<600);level[n]=b?level[n-1]:-level[n-1];n++;}
static unsigned crc(const uint8_t*p,unsigned len){unsigned c=65535;for(unsigned i=0;i<len;i++){c^=p[i];for(unsigned j=0;j<8;j++)c=(c>>1)^((c&1)?0x8408:0);}return c^65535;}
static void signal(bool bad){
 static const uint8_t data[21]={0x04,0,0,0,0x04,0x20,0x07,0xb8,0x89,0x54,0x40,0x22,0x4d,0xbd,0x03,0x84,0x2d,0,0,0,0};
 uint8_t raw[23];memcpy(raw,data,21);unsigned c=crc(raw,21)^(bad?1:0);raw[21]=(uint8_t)c;raw[22]=(uint8_t)(c>>8);
 memcpy(level,ml_known,40);n=40;unsigned ones=0;
 for(unsigned j=0;j<23;j++)for(unsigned i=0;i<8;i++){unsigned b=(raw[j]>>i)&1;bit(b);ones=b?ones+1:0;if(ones==5){bit(0);ones=0;}}
 for(unsigned i=0;i<8;i++)bit((0x7e>>i)&1);
 for(unsigned i=0;i<8;i++)bit(1);
 for(unsigned i=0;i<4096;i++)pcm[i]=2048;
 for(unsigned i=0;i<n*5;i++){
  unsigned t=i/5,pat=0;for(int j=-3;j<=3;j++){int k=(int)t+j;if(k<0)k=0;if(k>=(int)n)k=n-1;pat=(pat<<1)|(level[k]>0);}
  pcm[256+i]=(uint16_t)(2048+ml_t[pat][i%5]/256);
 }
}
static void run(bool bad){
 rt_tmr_ais_enter(&a);a.capture=true;a.schedule.phase=RT_AIS_LISTEN;a.settings.sql=0;
 signal(bad);for(unsigned i=0;i<4096;i+=128){rt_tmr_ais_block(&a,pcm+i,128,i/48);rt_tmr_ais_work(&a,i/48);}
 printf("bad=%d accepted=%lu crc_bad=%lu rejected=%lu gaps=%lu\n",bad,(unsigned long)a.sql_ok,(unsigned long)a.crc_bad,(unsigned long)a.sql_bad,(unsigned long)a.gaps);
 assert(!a.gaps);
 if(!bad){assert(a.sql_ok==1&&a.led==RT_AIS_LED_OK);assert(a.store.records[0].mmsi==1);}
 else{assert(!a.sql_ok&&a.crc_bad>=1&&a.led==RT_AIS_LED_CRC);}
 assert(rt_tmr_ais_led(&a,a.led_at)==a.led&&rt_tmr_ais_led(&a,a.led_at+120)==RT_AIS_LED_OFF);
}
typedef struct {unsigned tunes,starts,pauses;uint32_t hz;bool fail;} Radio;
static bool tune(void *ctx,uint32_t hz){Radio*r=ctx;r->tunes++;r->hz=hz;return !r->fail;}
static bool capture(void *ctx){Radio*r=ctx;r->starts++;return true;}
static void pause(void *ctx){((Radio*)ctx)->pauses++;}
static void scheduler(void){
 Radio r={0};RtTmrAisIO io={.ctx=&r,.tune=tune,.capture=capture,.pause=pause};
 rt_tmr_ais_enter(&a);rt_tmr_ais_step(&a,&io,100);
 assert(r.tunes==1&&r.hz==161975000u&&a.epoch==1&&!a.capture);
 rt_tmr_ais_step(&a,&io,101);assert(a.schedule.phase==RT_AIS_SETTLE);
 rt_tmr_ais_step(&a,&io,113);assert(a.capture&&r.starts==1&&!a.fault);
 uint16_t block[256]={0};
 for(unsigned t=118;t<500;t+=5){rt_tmr_ais_block(&a,block,256,t);rt_tmr_ais_work(&a,t);rt_tmr_ais_step(&a,&io,t);}
 assert(a.capture&&!a.fault&&!a.schedule.busy_seen&&r.starts==1&&!a.gaps&&!a.pressure);
 rt_tmr_ais_mode(&a,RT_AIS_CH2);rt_tmr_ais_step(&a,&io,500);
 assert(!a.capture&&a.epoch==2&&r.tunes==2&&r.hz==162025000u);
 rt_tmr_ais_step(&a,&io,501);rt_tmr_ais_step(&a,&io,513);
 assert(a.capture&&r.starts==2&&!a.fault);
 rt_tmr_ais_mode(&a,RT_AIS_ALTERNATE);rt_tmr_ais_step(&a,&io,520);
 rt_tmr_ais_step(&a,&io,521);rt_tmr_ais_step(&a,&io,533);
 assert(a.capture&&a.epoch==3&&r.hz==161975000u);
 for(unsigned t=538;t<=1533;t+=5){rt_tmr_ais_block(&a,block,256,t);rt_tmr_ais_work(&a,t);rt_tmr_ais_step(&a,&io,t);}
 assert(a.epoch==4&&r.hz==162025000u&&!a.capture&&!a.fault&&!a.gaps);
 rt_tmr_ais_step(&a,&io,1534);rt_tmr_ais_step(&a,&io,1546);
 assert(a.capture&&r.starts==4&&!a.fault);
 rt_tmr_ais_leave(&a,&io);
 r.fail=true;rt_tmr_ais_enter(&a);rt_tmr_ais_step(&a,&io,2000);rt_tmr_ais_step(&a,&io,2001);
 assert(a.fault&&a.fault_code==3&&!a.capture);
 puts("PASS: live RF tune acknowledgement, DMA start, fixed A/B, alternate and actual tune failure");
}
static void cancel_packet(void*ctx){RtTmrAis*x=ctx;if(x->pending&&x->protected)x->cancel=true;}
static void cancel_test(void){
 rt_tmr_ais_enter(&a);a.capture=true;a.schedule.phase=RT_AIS_LISTEN;a.settings.sql=0;
 a.pump=cancel_packet;a.pump_ctx=&a;signal(false);
 for(unsigned i=0;i<4096&&!a.cancel;i+=128){rt_tmr_ais_block(&a,pcm+i,128,i/48);rt_tmr_ais_work(&a,i/48);}
 assert(a.cancel&&!a.sql_ok&&!a.sql_bad&&!a.crc_bad&&!a.protected&&a.led==RT_AIS_LED_OFF);
 puts("PASS: cancel active packet without false CRC or LED");
}
static void soak(void){
 rt_tmr_ais_enter(&a);a.capture=true;a.schedule.phase=RT_AIS_LISTEN;a.settings.sql=0;
 for(unsigned i=0;i<500;i++){
  uint32_t t=i*173000u,base=(uint32_t)((uint64_t)t*47985u/1000u)&~127u;
  if(i>=496)base=UINT32_MAX-2047u+(i-496u)*128u;
  a.head=a.tail=a.scan=a.samples=base;a.pending=a.checked=a.pressure=a.protected=false;
  a.noise_have=a.noise_write=0;uint32_t ok=a.sql_ok,bad=a.crc_bad;
  signal((i%4u)==0);
  for(unsigned j=0;j<4096;j+=128){rt_tmr_ais_block(&a,pcm+j,128,t+j/48);rt_tmr_ais_work(&a,t+j/48);assert(a.head-a.tail<=RT_AIS_RING);}
  assert(!a.gaps&&!a.pressure&&!a.protected&&!a.fault);
  if(i%4u)assert(a.sql_ok==ok+1);else assert(a.crc_bad==bad+1);
 }
 puts("PASS 24h accelerated AIS windows, sample counter rollover");
}
int main(void){
 scheduler();run(false);run(true);cancel_test();soak();
 assert(rt_tmr_ais_sql_accept(3,74,74,true,0));assert(!rt_tmr_ais_sql_accept(9,43,100,true,999));assert(rt_tmr_ais_sql_accept(3,100,101,true,950));
 RtFix f={0};const char s[]="$GNRMC,120000,A,5957.0000,N,03000.0000,E,12.3,90.0,211226,,,A*00";
 assert(rt_tmr_ais_gps(&f,s,sizeof s-1,123)&&f.valid&&f.motion_valid&&f.lat_e7==599500000&&f.lon_e7==300000000&&f.sog_ckn==1230&&f.cog_cdeg==9000);
 const char v[]="$GNRMC,120001,V,,,,,,,211226,,,N*00";assert(rt_tmr_ais_gps(&f,v,sizeof v-1,124)&&!f.valid);
 rt_tmr_ais_enter(&a);a.capture=true;a.schedule.phase=RT_AIS_LISTEN;rt_tmr_ais_block(&a,pcm,4096,1);
 rt_tmr_ais_block(&a,pcm,128,2);assert(a.pressure&&a.overflow==1&&a.lost_samples==128&&a.head==4096);
 rt_tmr_ais_work(&a,2);assert(!a.pressure&&a.gaps==1&&a.head==4224&&a.tail==4224);
 puts("PASS: live ring, FCS-only LED, RMC, overflow accounting");
}
