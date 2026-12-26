#include "rf_manager.h"
#include "ais_scheduler.h"
#include "ais_demod.h"
#include <assert.h>
#include <stdio.h>
static void rf(void){
 RtRfManager m={0};RtRfCaps c={.main_verified=true,.main_tx_verified=true,.recovery_ms=20};
 RtRfInput i={.enabled=true,.aux_quiet=true};
 RtRfDecision o=rt_rf_step(&m,c,i,0);assert(o.tmr_rx&&o.aux==RT_RF_OFF&&!o.ais_listen);
 c.aux_rx_verified=c.aux_source_verified=c.aux_isolation_verified=true;i.aux_ready=true;i.aux_path_available=true;
 o=rt_rf_step(&m,c,i,1);assert(o.ais_listen&&o.aux==RT_RF_AIS);
 i.aux_path_available=false;o=rt_rf_step(&m,c,i,1);assert(o.tmr_rx&&!o.ais_listen&&o.aux==RT_RF_OFF);
 i.aux_path_available=true;
 i.ptt_pending=true;i.aux_quiet=false;o=rt_rf_step(&m,c,i,2);assert(!o.tmr_tx_permit&&!o.ais_listen&&o.aux==RT_RF_OFF);
 i.aux_quiet=true;o=rt_rf_step(&m,c,i,3);assert(o.tmr_tx_permit);
 i.tx_active=true;o=rt_rf_step(&m,c,i,4);assert(!o.tmr_rx&&!o.ais_listen);
 i.tx_active=i.ptt_pending=false;o=rt_rf_step(&m,c,i,5);assert(o.status==RT_RF_RECOVER&&!o.ais_listen);
 assert(!rt_rf_step(&m,c,i,24).ais_listen);assert(rt_rf_step(&m,c,i,25).ais_listen);
 i.survival=i.special_request=true;o=rt_rf_step(&m,c,i,26);assert(o.aux==RT_RF_SURVIVAL_RX&&!o.ais_listen);
 i.ptt_pending=true;assert(!rt_rf_step(&m,c,i,27).tmr_tx_permit);
 i.fault=true;assert(rt_rf_step(&m,c,i,28).aux==RT_RF_OFF);
}
static void scheduler(void){
 RtAisSchedule s={0};RtAisScheduleConfig c={.dwell_ms=100,.settle_ms=5,.timeout_ms=30,.max_frame_ms=80,.mode=RT_AIS_ALTERNATE};
 RtAisScheduleInput i={.enabled=true};RtAisScheduleOutput o=rt_ais_schedule(&s,c,i,0);assert(o.tune&&o.hz==161975000&&o.reset_decoder);
 i.tune_ok=true;i.tune_epoch=o.epoch-1;assert(rt_ais_schedule(&s,c,i,1).phase==RT_AIS_TUNE);
 i.tune_epoch=o.epoch;assert(rt_ais_schedule(&s,c,i,2).phase==RT_AIS_SETTLE);
 assert(!rt_ais_schedule(&s,c,i,6).listen);assert(rt_ais_schedule(&s,c,i,7).listen);
 i.frame_busy=true;assert(rt_ais_schedule(&s,c,i,106).listen);assert(rt_ais_schedule(&s,c,i,110).listen);
 i.frame_busy=false;o=rt_ais_schedule(&s,c,i,111);assert(o.tune&&o.hz==162025000);
 i.enabled=false;assert(rt_ais_schedule(&s,c,i,112).phase==RT_AIS_STOP);
 i.enabled=true;i.tune_ok=false;o=rt_ais_schedule(&s,c,i,113);assert(o.tune);
 assert(rt_ais_schedule(&s,c,i,143).phase==RT_AIS_FAULT);
 i.enabled=false;rt_ais_schedule(&s,c,i,144);i.enabled=true;c.mode=RT_AIS_CH2;o=rt_ais_schedule(&s,c,i,145);assert(o.hz==162025000);
}
static void put(uint8_t*p,unsigned at,unsigned n,uint32_t v){while(n--){unsigned k=at+n;if(v&1)p[k/8]|=1u<<(7-k%8);v>>=1;}}
static uint16_t crc(const uint8_t*p,unsigned n){uint16_t c=0xffff;for(unsigned i=0;i<n;i++){c^=p[i];for(unsigned j=0;j<8;j++)c=(uint16_t)((c>>1)^((c&1)?0x8408:0));}return c^0xffff;}
static void emit(RtAisDemod*d,bool*level,unsigned bit,unsigned*count,RtAisMessage*m){
 if(!bit)*level=!*level;
 for(unsigned k=0;k<5;k++){int16_t x=(int16_t)((*level?1200:-1200)+(int)(k*31)-62);if(rt_ais_demod_sample(d,x,100,m)>0){(*count)++;assert(m->mmsi==123456789);}}
}
static void demod(void){
 uint8_t p[23]={0};put(p,0,6,1);put(p,8,30,123456789);put(p,50,10,100);put(p,116,12,900);
 uint16_t c=crc(p,21);p[21]=(uint8_t)c;p[22]=(uint8_t)(c>>8);
 for(unsigned shift=0;shift<5;shift++){
  RtAisDemod d;rt_ais_demod_reset(&d);bool level=false;unsigned count=0;RtAisMessage m;
  for(unsigned i=0;i<shift;i++)rt_ais_demod_sample(&d,-1200,0,&m);
  for(unsigned j=0;j<24;j++)emit(&d,&level,j&1,&count,&m);
  for(unsigned j=0;j<8;j++)emit(&d,&level,(0x7e>>j)&1,&count,&m);
  unsigned ones=0;
  for(unsigned j=0;j<184;j++){unsigned b=(p[j/8]>>(j%8))&1;emit(&d,&level,b,&count,&m);ones=b?ones+1:0;if(ones==5){emit(&d,&level,0,&count,&m);ones=0;}}
  for(unsigned j=0;j<8;j++)emit(&d,&level,(0x7e>>j)&1,&count,&m);
  for(unsigned j=0;j<10;j++)emit(&d,&level,0,&count,&m);
  assert(count==1);
 }
}
int main(void){rf();scheduler();demod();puts("RF policy, AIS scheduler and synthetic discriminator tests OK");return 0;}
