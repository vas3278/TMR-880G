/* Host-only causal PA5 regression. Frozen measured-fit response is used to
 * make new synthetic messages; these are not real captured transmissions. */
#include "tmr_ais_live.h"
#include "ais_mlse_model.h"
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include <math.h>
#include <time.h>
#define N 4096u
#define CASES 72u
static uint16_t pcm[N];
static uint8_t expected[RT_FAST_BYTES],bytes;
static int8_t level[800];static unsigned symbols;
static uint32_t rng=0x5ca7a353u;
static RtTmrAis rx;
static unsigned rnd(void){rng=rng*1664525u+1013904223u;return rng>>8;}
static void bit(unsigned b){assert(symbols<sizeof level);level[symbols]=b?level[symbols-1]:-level[symbols-1];symbols++;}
static unsigned crc(const uint8_t*p,unsigned n){unsigned c=65535;for(unsigned i=0;i<n;i++){c^=p[i];for(unsigned j=0;j<8;j++)c=(c>>1)^((c&1)?0x8408:0);}return c^65535;}
static double value(int i,bool ideal){
 if(i<0||i>=(int)symbols*5)return 0;
 int t=i/5,j=i%5;unsigned pattern=0;
 if(ideal){ /* independent clean discriminator with smoothed transitions */
  double prev=level[t?t-1:t],next=level[t+1<(int)symbols?t+1:t];
  return 8.0*(j==0?.4*prev+.6*level[t]:j==4?.4*next+.6*level[t]:level[t]);
 }
 for(int z=-3;z<=3;z++){int k=t+z;if(k<0)k=0;if(k>=(int)symbols)k=symbols-1;pattern=(pattern<<1)|(level[k]>0);}
 return ml_t[pattern][j]/256.0;
}
static void field(uint8_t*p,unsigned at,unsigned n,uint32_t v){
 for(unsigned i=n;i--;){unsigned k=at+i;if(v&1u)p[k/8]|=(uint8_t)(128u>>(k%8));else p[k/8]&=(uint8_t)~(128u>>(k%8));v>>=1;}
}
static void generate(unsigned k,bool bad,bool weak,bool ideal,bool calibrated){
 unsigned n=k%3==0?21:k%3==1?39:53;bytes=(uint8_t)(n+2u);
 for(unsigned j=0;j<n;j++)expected[j]=(uint8_t)rnd();
 expected[0]=(uint8_t)((k%3==0?1u:k%3==1?19u:5u)<<2);
 if(k%9==0)memset(expected+8,0xff,n-8); /* many stuffed zeroes */
 if(k==999u){field(expected,8,30,1234567u);field(expected,151,3,2u);}

 unsigned c=crc(expected,n)^(bad?1u:0u);expected[n]=(uint8_t)c;expected[n+1]=(uint8_t)(c>>8);
 memcpy(level,ml_known,40);symbols=40;unsigned ones=0;
 for(unsigned j=0;j<bytes;j++)for(unsigned i=0;i<8;i++){
  unsigned b=(expected[j]>>i)&1u;bit(b);ones=b?ones+1u:0u;if(ones==5u){bit(0);ones=0;}
 }
 for(unsigned i=0;i<8;i++)bit((0x7eu>>i)&1u);
 for(unsigned i=0;i<8;i++)bit(1);
 double rate=1.+((int)(k%5)-2)*0.0025,shift=(k%4)*0.25;
 double amp=weak?1.5+(k%3)*0.7:4.+(k%4)*2;
 if(calibrated)amp=1.0+(k%4)*0.15;
 double dc=1250.+(k%5)*260,pol=k&1?-1:1;
 for(unsigned i=0;i<N;i++){
  double pos=((double)i-256-shift)*rate;int q=(int)floor(pos);double f=pos-q;
  double val=amp*pol*(value(q,ideal)*(1-f)+value(q+1,ideal)*f);
  double noise=((int)(rnd()%2001)-1000)/1000.0*(calibrated?(weak?1.5:0.25):weak?4.0:k%6<3?1.:5.);
  int v=(int)lround(dc+val+noise+((int)i-256)*0.0015);
  pcm[i]=(uint16_t)(v<0?0:v>4095?4095:v);
 }
}
static unsigned direct(uint32_t base,bool bad){
 RtFastRx f;RtFastFrame out;rt_fast_reset(&f);unsigned ok=0;
 for(unsigned i=0;i<N;i++){
  if(rt_fast_sample(&f,pcm[i],base+i,&out)&RT_FAST_VALID){
   assert(!bad&&out.bytes==bytes&&!memcmp(expected,out.raw,bytes));
   int32_t error=(int32_t)(out.start-(base+256u));assert(error>=-18&&error<=18);
   assert(++ok==1u);
  }
 }
 return ok;
}
typedef struct {unsigned ok,fast,rescue,attempt,latency,gates;double ms;} Stat;
static void init(uint32_t base){
 memset(&rx,0,sizeof rx);rt_tmr_ais_enter(&rx);rx.capture=true;rx.schedule.phase=RT_AIS_LISTEN;
 rx.settings.sql=0;rx.head=rx.tail=rx.scan=rx.samples=base;
}
static Stat live(bool fast,uint32_t base){
 init(base);unsigned when=0;clock_t start=clock();
 for(unsigned i=0;i<N;i+=128){
  rt_tmr_ais_block(&rx,pcm+i,128,i/48);
  (fast?rt_tmr_ais_work_shared:rt_tmr_ais_work)(&rx,i/48);
  assert(!rx.pressure&&!rx.protected&&!rx.fault&&!rx.gaps);
  if(!when&&rx.sql_ok)when=i+128u;
 }
 assert(rx.sql_ok<=1u);
 return (Stat){rx.sql_ok,rx.fast_ok,rx.fast_rescued,rx.fast_attempts,when,rx.fast_gates,
              1000.*(clock()-start)/CLOCKS_PER_SEC};
}
static void cancel(void *ctx){RtTmrAis*a=ctx;if(a->scan-a->tail>=192u||a->scan>=1200u)a->cancel=true;}
static void abort_gap(void){
 generate(1,false,false,true,false);init(0);rx.pump=cancel;rx.pump_ctx=&rx;
 for(unsigned i=0;i<1024&&!rx.cancel;i+=128){rt_tmr_ais_block(&rx,pcm+i,128,i/48);rt_tmr_ais_work_shared(&rx,i/48);}
 assert(rx.cancel&&!rx.sql_ok&&!rx.protected);
 rx.pump=0;rx.cancel=false;rt_tmr_ais_gap(&rx);
 /* Remaining payload alone cannot bridge an RF/ADC reconfiguration. */
 for(unsigned i=1024;i<N;i+=128){rt_tmr_ais_block(&rx,pcm+i,128,i/48);rt_tmr_ais_work_shared(&rx,i/48);}
 assert(!rx.sql_ok&&!rx.protected);
 assert(live(true,UINT32_MAX-1023u).ok==1u);
 puts("PASS: cancellation, RF epoch reset, wrap, no partial packet admission");
}
static void smart_phase(void){
 generate(999,false,false,true,false);init(0);
 RtTimeSync t;rt_time_init(&t,0);rt_ais_smart_bind(&rx.smart,&t);
 rt_time_update(&t,100000u);rt_ais_smart_capture(&rx.smart,0,100000u);
 uint64_t raw=rt_time_sample_raw(100000u,256u,0);
 t.phase3=(int32_t)((raw*3u+80000u-6000u)%80000u);
 t.locked=t.phase_rate=true;t.hits=8;t.uncertainty_ppm=250u;t.phase_last=t.phase_ref=99000u;t.epoch=1u;
 t.phase_ref_slot=rt_time_packet_slot(&t,t.mono);
 for(unsigned i=0;i<N;i+=128u){
  rt_time_update(&t,100000u+(i+128u)*521u/25u);
  rt_tmr_ais_block(&rx,pcm+i,128,i/48);rt_tmr_ais_work_shared(&rx,i/48);
 }
 assert(rx.fast_ok==1&&rx.smart.locked&&rx.smart.map[0][0].mmsi==1234567u);
 assert(rx.smart.map[0][0].slot==rt_time_packet_slot(&t,rt_time_at(&t,raw))+2250u&&rx.smart.map[0][0].repeats==2u);
 puts("PASS: verified fast frame updates actual SMART slot reservation");
}
static void early_stop(void){
 generate(999,false,false,true,false);init(0);rx.fast_stop_on_valid=true;
 for(unsigned i=0;i<N;i+=256){rt_tmr_ais_block(&rx,pcm+i,256,i/48);rt_tmr_ais_work_shared(&rx,i/48);if(rx.fast_early_done)break;}
 assert(rx.fast_early_done&&rx.fast_ok==1&&rx.scan<N&&rx.scan<=rx.head);
 uint32_t scanned=rx.scan;rt_tmr_ais_work_shared(&rx,100);assert(rx.scan==scanned);
 printf("PASS: accepted frame stops remaining PA5 scan at %u/%u samples\n",scanned,N);
}
/* Identical quiet/noisy 1-second streams; no CRC trials, no RF IO. */
static double idle(bool fast,bool noise){
 init(0);uint16_t block[256];uint32_t random=0x9fe21234u;
 clock_t t=clock();
 for(unsigned off=0;off<48000u;off+=256u){
  for(unsigned j=0;j<256;j++){random=1664525u*random+1013904223u;block[j]=(uint16_t)(2048+(noise?(int)((random>>16)%81u)-40:0));}
  rt_tmr_ais_block(&rx,block,256,off/48);
  (fast?rt_tmr_ais_work_shared:rt_tmr_ais_work)(&rx,off/48);
  assert(!rx.sql_ok&&!rx.gaps&&!rx.pressure&&!rx.fault&&!rx.protected);
 }
 return 1000.*(clock()-t)/CLOCKS_PER_SEC;
}
int main(void){
 unsigned fast=0,rescue=0,base_ok=0,shared=0,miss=0,raw_ok=0,weak=0,strong=0;
 double legacy_ms=0,shared_ms=0,fast_latency=0,legacy_latency=0;unsigned both_fast=0;
 for(unsigned i=0;i<CASES;i++){
  bool w=i%4u==0,ideal=i%6u==1;generate(i,false,w,ideal,false);
  unsigned d=direct(i%8==0?UINT32_MAX-1023u:0,false);raw_ok+=d;
  Stat old=live(false,0),now=live(true,0);
  base_ok+=old.ok;shared+=now.ok;fast+=now.fast;rescue+=now.rescue;weak+=w&&now.ok;strong+=!w&&now.ok;miss+=old.ok&&!now.ok;
  legacy_ms+=old.ms;shared_ms+=now.ms;
  if(now.fast&&old.ok){fast_latency+=now.latency-256.;legacy_latency+=old.latency-256.;both_fast++;}
  assert(now.ok==now.fast+now.rescue);
  if(old.ok&&!now.ok)printf("baseline-only case %u weak=%d ideal=%d gate=%u direct=%u\n",i,w,ideal,now.gates,d);
 }
 printf("Synthetic %u: legacy %u shared %u (fast %u rescue %u), direct %u, baseline-only %u; weak %u/%u strong %u/%u\n",CASES,base_ok,shared,fast,rescue,raw_ok,miss,weak,CASES/4,strong,CASES-CASES/4);
 printf("Host CPU %.2f / %.2f ms (%.2fx); matched fast frame latency %.2f / %.2f ms (%u both)\n",legacy_ms,shared_ms,legacy_ms/shared_ms,legacy_latency/both_fast/48.,fast_latency/both_fast/48.,both_fast);
 assert(fast>=CASES/2u&&rescue&&base_ok&&!miss);
 unsigned calibrated_base=0,calibrated_new=0,calibrated_fast=0,calibrated_rescue=0,calibrated_miss=0;
 double ct0=0,ct1=0;
 for(unsigned i=0;i<36;i++){
  generate(i,false,i%4==0,false,true);(void)direct(0,false);
  Stat old=live(false,0),now=live(true,0);
  calibrated_base+=old.ok;calibrated_new+=now.ok;calibrated_fast+=now.fast;calibrated_rescue+=now.rescue;calibrated_miss+=old.ok&&!now.ok;
  ct0+=old.ms;ct1+=now.ms;
  if(old.ok&&!now.ok)printf("calibrated baseline-only case %u gates=%u attempts=%u\n",i,now.gates,now.attempt);
 }
 printf("Calibrated synthetic 36: legacy %u shared %u (fast %u rescue %u), baseline-only %u; host %.2f / %.2f ms (%.2fx)\n",calibrated_base,calibrated_new,calibrated_fast,calibrated_rescue,calibrated_miss,ct0,ct1,ct0/ct1);
 for(unsigned i=0;i<12;i++){
  generate(i,true,i%2==0,i%3==0,false);assert(!direct(0,true));assert(!live(true,0).ok);
 }
 for(unsigned i=0;i<N;i++)pcm[i]=(uint16_t)(2048+(int)(rnd()%81u)-40);
 assert(!live(true,0).ok);abort_gap();smart_phase();early_stop();
 for(unsigned noise=0;noise<2;noise++){
  double old=idle(false,noise!=0),now=idle(true,noise!=0);
  printf("Idle %s: legacy %.3f ms shared %.3f ms speedup %.2fx, rescue attempts %u\n",noise?"noise":"quiet",old,now,old/now,rx.fast_attempts);
 }
 assert(calibrated_base&&calibrated_new>=calibrated_base&&!calibrated_miss);
 puts("PASS: FCS-only fast/RSSE, inversion, clock/phase, DC/amplitude, stuffing, corruption and noise");
}
