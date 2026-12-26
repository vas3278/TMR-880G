#include "triple/runtime.h"
#include "triple/plans.h"
#include <string.h>
static TrState s;
static TrRuntime rt;
static uint8_t lcd[8][128];
static uint32_t us,hz;
static bool on;
static unsigned signals[3];
static void mute(void *p,bool b){(void)p;(void)b;}
static bool tune(void *p,uint32_t f,TrMod m){(void)p;(void)m;hz=f;return true;}
static bool sample(void *p,TrProbeSample *v){(void)p;unsigned n=0;for(unsigned i=0;i<3;i++)if(s.slot[i].profile[s.slot[i].mode].rx_hz==hz&&signals[i]>n)n=signals[i];*v=(TrProbeSample){.rssi=60+n*2,.voice=n,.noise=n?10:100,.glitch=0};return true;}
static bool carrier(void *p,const TrProbeSample *v,uint8_t *n){(void)p;*n=v->rssi>260?100:v->rssi<60?0:(v->rssi-60)/2;return v->rssi>=100;}
static bool start(void *p,unsigned i,TrPower power){(void)p;(void)power;on=i<3&&tr_voice_tx_allowed(s.slot[i].mode,s.slot[i].profile[s.slot[i].mode].tx_hz);return on;}
static bool active(void *p){(void)p;return on;}
static void stop(void *p){(void)p;on=false;}
static const TrRxIO rx={mute,tune,sample,0,carrier};
static const TrTxIO tx={0,start,active,stop};
void sim_init(void){tr_init(&s);tr_install_builtin_plans(&s);tr_runtime_init(&rt);us=hz=0;on=false;memset(signals,0,sizeof signals);}
void sim_signal(unsigned i,unsigned n){if(i<3)signals[i]=n>100?100:n;}
void sim_tick(int key,unsigned ptt,int inhibit){us+=1000;tr_runtime_tick_tx(&rt,&s,&rx,&tx,us,us/1000,(TrKey)key,ptt,inhibit);}
const uint8_t *sim_frame(void){TrDisplayView v;tr_runtime_view(&rt,&s,us/1000,4,&v);tr_display(lcd,&v);return &lcd[0][0];}
int sim_tx(void){return on;}
