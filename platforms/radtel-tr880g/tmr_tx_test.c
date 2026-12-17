#include "tmr_tx.h"
#include "../../triple/plans.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint16_t regs[128];static unsigned pa_writes,offs;static int fail_reg=-1;
void rt_tmr_radio_off(RtTmrRadio *r){r->tuned=false;r->muted=true;}
int bsp_rf_tx_prepare(bsp_rf *r){(void)r;return 0;}
int bsp_rf_tx_guard(bsp_rf *r){(void)r;return 0;}
int bsp_rf_tx_write(bsp_rf *r,uint8_t a,uint16_t v){(void)r;if(a==fail_reg)return -1;
 if(a==0x36&&v!=0x007f){assert(regs[0x30]==0xc1fe&&regs[0x33]);pa_writes++;}
 regs[a]=v;return 0;}
int bsp_rf_tx_read(bsp_rf *r,uint8_t a,uint16_t *v){(void)r;*v=regs[a];return 0;}
int bsp_rf_tx_shutdown(bsp_rf *r){(void)r;regs[0x33]=0;regs[0x36]=0x007f;regs[0x30]=0;offs++;return 0;}
static void seed(RtTmrCal *c){memset(c,0,sizeof *c);c->valid=true;c->data[0]=0x9a;
 for(unsigned i=0;i<9;i++){uint8_t *b=c->data+32+112*i;b[1]=0x80;b[3]=0xe2;b[4]=0x34;b[10]=0x34;b[11]=0x12;memset(b+16,40,16);memset(b+32,23,16);}}
/* Deliberately different fixture values in every band/point: detect wrong
 * table selection, swapped low/high, RX instead of TX on duplex channels. */
static void river_points(void){
 RtTmrCal cal;seed(&cal);
 for(unsigned band=0;band<9;band++)for(unsigned point=0;point<16;point++){
  uint8_t *b=cal.data+32+112*band;
  b[32+point]=(uint8_t)(2+band+point);b[16+point]=(uint8_t)(32+band+point);
 }
 TrState s;tr_init(&s);assert(tr_install_builtin_plans(&s));
 s.slot[0].mode=TR_RIVER;
 RtTmrRadio r={0};RtTmrTx t;rt_tmr_tx_init(&t,&r,&s,&cal);TrTxIO io=rt_tmr_tx_io(&t);
 unsigned count=0;
 for(unsigned i=0;i<s.plans[TR_RIVER].count;i++){
  const TrChannel *ch=&s.plans[TR_RIVER].entries[i];
  assert(tr_channel_select(&s,ch->number));
  assert(s.slot[0].profile[TR_RIVER].tx_allowed);
  for(unsigned power=0;power<=TR_HIGH;power++){
   assert(io.start(io.ctx,0,(TrPower)power));
   unsigned l=ch->tx_hz<320000000u?19u:11u; /* band5/point12 or band6/point3 */
   unsigned code=l+(power==TR_LOW?0u:power==TR_HIGH?30u:ch->tx_hz<320000000u?15u:7u);
   assert(t.plan.code==ch->tx_hz/10u&&t.plan.gate==4&&t.plan.pa==((code<<10)|0xffu));
   io.stop(io.ctx);assert(!t.dirty&&!t.active);
   count++;
  }
 }
 for(unsigned b=0;b<2;b++){
  uint32_t lower=b?336000000u:300000000u;
  unsigned l=b?11u:19u;
  for(unsigned step=0;step<=40;step++){
   uint32_t hz=lower+12500u*step;
   assert(tr_direct_commit(&s,hz));
   for(unsigned power=0;power<=TR_HIGH;power++){
    assert(io.start(io.ctx,0,(TrPower)power));
    assert(t.plan.code==hz/10u&&t.plan.pa==(((l+(power==TR_LOW?0u:power==TR_HIGH?30u:b?7u:15u))<<10)|0xffu));
    io.stop(io.ctx);count++;
   }
  }
  RtTmrTxPlan plan;
  assert(!rt_tmr_tx_plan(&cal,lower-10u,TR_FMN,TR_LOW,&plan));
  assert(!rt_tmr_tx_plan(&cal,lower+500010u,TR_FMN,TR_LOW,&plan));
 }
 printf("PASS: river channel and VFO TX start, distinct stock table points, all power levels: %u cases\n",count);
}
int main(void){
 river_points();pa_writes=offs=0;memset(regs,0,sizeof regs);
 RtTmrCal cal;seed(&cal);RtTmrTxPlan plan;
 assert(rt_tmr_tx_plan(&cal,156800000,TR_FMW,TR_LOW,&plan)&&plan.code==15680000u&&plan.gate==8&&plan.pa==0x5cff&&plan.deviation==0x34e2);
 assert(rt_tmr_tx_plan(&cal,300250000,TR_FMN,TR_MID,&plan)&&plan.gate==4&&plan.pa==0x7cff&&plan.deviation==0x1234);
 assert(rt_tmr_tx_plan(&cal,336050000,TR_FMW,TR_HIGH,&plan)&&plan.pa==0xa0ff);
 assert(rt_tmr_tx_plan(&cal,156800000,TR_FMW,TR_MID,&plan)&&plan.pa==0x6cff);
 assert(rt_tmr_tx_plan(&cal,145620000,TR_FMN,TR_MID,&plan)&&plan.pa==0x6cff);
 assert(rt_tmr_tx_plan(&cal,336050000,TR_FMW,TR_MID,&plan)&&plan.pa==0x6cff);
 assert(rt_tmr_tx_plan(&cal,432975000,TR_FMW,TR_LOW,&plan)&&plan.gate==4);
 assert(!rt_tmr_tx_plan(&cal,121500000,TR_AM,TR_LOW,&plan)&&!rt_tmr_tx_plan(&cal,145620000,TR_AM,TR_LOW,&plan));
 cal.data[8]=0xff;cal.data[9]=5;assert(rt_tmr_tx_plan(&cal,156800000,TR_FMW,TR_LOW,&plan)&&plan.filter3k==0xf50b&&plan.filter300a==0x8be3&&plan.filter300b==0x352d);seed(&cal);
 cal.data[0]=0;assert(!rt_tmr_tx_plan(&cal,156800000,TR_FMW,TR_LOW,&plan));seed(&cal);
 cal.data[32+32+4]=0;assert(!rt_tmr_tx_plan(&cal,156800000,TR_FMW,TR_LOW,&plan));seed(&cal);
 TrState s={0};s.slot[0].mode=TR_DIRECT;s.slot[0].direct_mod=TR_FMW;s.slot[0].profile[TR_DIRECT]=(TrProfile){156800000,156800000,true};s.mic_level=4;
 RtTmrRadio r={0};RtTmrTx t;rt_tmr_tx_init(&t,&r,&s,&cal);TrTxIO io=rt_tmr_tx_io(&t);
 r.tuned=true;r.muted=false;io.stop(io.ctx);assert(r.tuned&&!r.muted&&!offs);
 cal.valid=false;assert(!io.start(io.ctx,0,TR_LOW));io.stop(io.ctx);assert(r.tuned&&!r.muted&&!offs);cal.valid=true;
 t.inhibited=true;assert(!io.start(io.ctx,0,TR_LOW)&&!t.dirty&&!pa_writes);t.inhibited=false;
 assert(io.start(io.ctx,0,TR_LOW)&&!io.active(io.ctx)&&!pa_writes);
 rt_tmr_tx_service(&t,0,1);rt_tmr_tx_service(&t,9999,1);assert(!pa_writes);
 rt_tmr_tx_service(&t,10000,0);assert(!t.dirty&&!pa_writes&&regs[0x36]==0x007f);
 assert(io.start(io.ctx,0,TR_LOW));rt_tmr_tx_service(&t,100,1);rt_tmr_tx_service(&t,10100,1);
 assert(t.link_ready&&!pa_writes&&!io.active(io.ctx));rt_tmr_tx_service(&t,10101,0);
 assert(!t.dirty&&!pa_writes&&regs[0x33]==0&&regs[0x36]==0x007f);
 assert(io.start(io.ctx,0,TR_LOW));rt_tmr_tx_service(&t,200,1);rt_tmr_tx_service(&t,10200,1);rt_tmr_tx_service(&t,10201,1);
 assert(io.active(io.ctx)&&pa_writes==1);rt_tmr_tx_service(&t,10202,0);assert(!io.active(io.ctx)&&regs[0x30]==0&&regs[0x33]==0&&regs[0x36]==0x007f);
 assert(io.start(io.ctx,0,TR_LOW));rt_tmr_tx_service(&t,300,1);rt_tmr_tx_service(&t,10300,1);fail_reg=0x36;rt_tmr_tx_service(&t,10301,1);assert(t.fault&&!t.dirty&&regs[0x33]==0&&regs[0x36]==0x007f);
 assert(!io.start(io.ctx,0,TR_LOW)&&offs>=4);
 puts("PASS: factory TX words, VHF/river/UHF, blocked AM/invalid cal, PTT abort, PA last, failure shutdown");
}
