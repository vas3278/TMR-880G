/* Independent C implementation of related stock RT880 1.16 ordinary FM TX.
 * Reference research: radio018/EVIDENCE-RU.txt and rf/RF-CONSUMPTION-AND-FORMULAS.txt.
 * Never infer watts from factory PA codes. No HF/AM/AIS/DSC/secondary TX. */
#include "tmr_tx.h"
#include "../../dcs.h"
#include <string.h>
static uint16_t le(const uint8_t *p){return (uint16_t)(p[0]|((uint16_t)p[1]<<8));}
bool rt_tmr_tx_plan(const RtTmrCal *c,uint32_t hz,TrMod mod,TrPower power,RtTmrTxPlan *p){
 if(!c||!c->valid||c->data[0]!=0x9a||!p||hz%10u||mod>TR_FMW||power>TR_HIGH)return false;
 unsigned slot,origin,gate;
 /* VHF, river 300/336 MHz, conventional UHF only. Do not extrapolate PA. */
 if(hz>=136000000u&&hz<=174000000u){slot=0;origin=135000000u;gate=8;}
 else if(hz>=400000000u&&hz<=480000000u){slot=1;origin=400000000u;gate=4;}
 else if(hz>=300000000u&&hz<=300500000u){slot=5;origin=240000000u;gate=4;}
 else if(hz>=336000000u&&hz<=336500000u){slot=6;origin=320000000u;gate=4;}
 else return false;
 unsigned index=(hz-origin)/5000000u;if(index>15u)index=15;
 const uint8_t *b=c->data+32u+112u*slot;
 unsigned h=b[16+index],l=b[32+index];
 uint16_t dev=le(b+(mod==TR_FMW?3:10));
 int32_t offset=(int32_t)le(b)-32768;
 if(!l||l>63||h<l||h>63||!dev||dev==0xffffu||offset< -2000||offset>2000)return false;
 /* Independent per factory point, in quarters of the stock code interval.
    0 = unchanged stock MID (1/2). Initial measured VHF/336 points use
    1/4 as a conservative bench setting, NOT a calibrated watt value.
    300 MHz and unmeasured points retain stock MID. */
 static const uint8_t mid_quarters[9][16]={[0]={[2]=1,[4]=1},[6]={[3]=1}};
 unsigned q=mid_quarters[slot][index];if(!q)q=2;
 unsigned pa=power==TR_LOW?l:power==TR_MID?l+(h-l)*q/4u:h;
 static const uint16_t f3[]={0xe61c,0xdf22,0xd42d,0xcc35,0xfa02};
 static const uint16_t f300[][2]={{0x8bd7,0x3507},{0x8aed,0x35e1},{0x8a96,0x3606},{0x8908,0x3779},{0x8dde,0x335a},{0x8eb3,0x32ba},{0x8f88,0x3201}};
 unsigned j=c->data[8],k=c->data[9];
 /* Stock 1.16 uses these explicit default filter words for other indices.
    They are filter coefficients, not a substitute for PA/deviation data. */
 uint16_t a=j<=6u?f300[j][0]:0x8be3,b300=j<=6u?f300[j][1]:0x352d;
 uint16_t f=k<=4u?f3[k]:0xf50b;
 *p=(RtTmrTxPlan){.code=(uint32_t)((int32_t)(hz/10u)+offset),.deviation=dev,.pa=(uint16_t)((pa<<10)|0xffu),
 .filter3k=f,.filter300a=a,.filter300b=b300,.gate=(uint8_t)gate};
 return true;
}
static bool put(RtTmrTx *t,uint8_t r,uint16_t v){return !bsp_rf_tx_write(t->radio->rf,r,v);}
static bool eq(RtTmrTx *t,uint8_t r,uint16_t v){uint16_t a=0xffff;return !bsp_rf_tx_read(t->radio->rf,r,&a)&&a==v;}
static void stop(void *ctx){
 RtTmrTx *t=ctx;
 if(t->dirty){
  if(bsp_rf_tx_shutdown(t->radio->rf))t->fault=true;
  t->radio->tuned=false;t->radio->muted=true;
 }
 t->dirty=t->active=t->pending=t->waiting=t->link_ready=false;
}
static bool fail(RtTmrTx *t){stop(t);t->fault=true;return false;}
static bool tone(RtTmrTx *t,unsigned type,unsigned code){
 if(!type)return put(t,0x51,0);
 if(type==1&&code<50)return put(t,0x51,0x9041)&&put(t,0x07,(uint16_t)((CTCSS_Options[code]*413u/200u)&0x1fffu));
 if((type==2||type==3)&&code<104){
  uint32_t w=DCS_GetGolayCodeWord(CODE_TYPE_DIGITAL,(uint8_t)code);
  return put(t,0x51,type==2?0x802c:0xa02c)&&put(t,0x07,0x0ad7)&&put(t,0x08,(uint16_t)(w&0xfffu))&&put(t,0x08,(uint16_t)(0x8000u|(w>>12)));
 }
 return false;
}
static bool start(void *ctx,unsigned owner,TrPower power){
 RtTmrTx *t=ctx;
 if(t->inhibited||t->fault||t->dirty||t->radio->fault||owner>=TR_COUNT)return false;
 const TrSlot *s=&t->state->slot[owner];if(s->mode>TR_MEMORY||s->mode==TR_AVIA)return false;
 const TrProfile *p=&s->profile[s->mode];TrMod mod=tr_mod(s);
 unsigned type=s->mode==TR_MEMORY?s->user.tx_type:0,code=s->mode==TR_MEMORY?s->user.tx_code:0;
 if(!p->tx_allowed||!rt_tmr_tx_plan(t->cal,p->tx_hz,mod,power,&t->plan)||
    type>3u||(type&&code>=(type==1?50u:104u)))return false;
 rt_tmr_radio_off(t->radio);if(t->radio->fault)return false;
 if(bsp_rf_tx_prepare(t->radio->rf))return false;
 t->dirty=true;t->owner=owner;
 if(bsp_rf_tx_shutdown(t->radio->rf))return fail(t);
 uint16_t r31=0xffff;
 if(bsp_rf_tx_read(t->radio->rf,0x31,&r31)||r31==0xffffu)return fail(t);
 const RtTmrTxPlan *q=&t->plan;
 unsigned mic=t->state->mic_level;if(mic>8u)return fail(t);
 if(!put(t,0x43,mod==TR_FMW?0x3028:0x4048)||!put(t,0x47,0x6140)||
    !put(t,0x38,(uint16_t)q->code)||!put(t,0x39,(uint16_t)(q->code>>16))||
    !tone(t,type,code)||!put(t,0x70,0)||!put(t,0x71,0x68dc)||!put(t,0x31,r31&0xfff5u)||
    !put(t,0x28,0x6b38)||!put(t,0x29,0xab40)||!put(t,0x3e,0xa037)||
    !put(t,0x44,q->filter300a)||!put(t,0x45,q->filter300b)||!put(t,0x74,q->filter3k)||
    !put(t,0x7d,(uint16_t)(0xe940u+(mic*31u+4u)/8u))||!put(t,0x40,q->deviation)||
    !put(t,0x37,0x1d0f)||!eq(t,0x38,(uint16_t)q->code)||!eq(t,0x39,(uint16_t)(q->code>>16)))return fail(t);
 t->pending=true;t->waiting=false;return true;
}
static bool active(void *ctx){return ((RtTmrTx *)ctx)->active;}
void rt_tmr_tx_init(RtTmrTx *t,RtTmrRadio *r,const TrState *s,const RtTmrCal *c){
 memset(t,0,sizeof *t);t->radio=r;t->state=s;t->cal=c;
}
TrTxIO rt_tmr_tx_io(RtTmrTx *t){return (TrTxIO){.ctx=t,.start=start,.active=active,.stop=stop};}
void rt_tmr_tx_service(RtTmrTx *t,uint32_t now,uint8_t raw){
 if(!t->dirty)return;
 if(t->inhibited||raw>7u||!(raw&(1u<<t->owner))){stop(t);return;}
 if(bsp_rf_tx_guard(t->radio->rf)){(void)fail(t);return;}
 if(!t->pending)return;
 if(!t->waiting){t->waiting=true;t->since=now;return;}
 if(now-t->since<10000u)return;
 /* PA is last; all frequency/deviation/tone setup has completed with PA off. */
 if(!t->link_ready){
  if(!put(t,0x52,0x028f)||!put(t,0x30,0x0200)||!put(t,0x30,0xc1fe)||
     !eq(t,0x30,0xc1fe)||!put(t,0x33,t->plan.gate)||!eq(t,0x33,t->plan.gate)||
     !eq(t,0x36,0x007f)){(void)fail(t);return;}
  t->link_ready=true;return; /* next foreground visit rechecks raw PTT */
 }
 if(!put(t,0x36,t->plan.pa)||!eq(t,0x36,t->plan.pa)){(void)fail(t);return;}
 t->pending=false;t->active=true;
}
