#include "tmr_tx.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint16_t regs[128];static unsigned pa_writes,offs;static int fail_reg=-1;
TrMod tr_mod(const TrSlot *s){return s->direct_mod;}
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
int main(void){
 RtTmrCal cal;seed(&cal);RtTmrTxPlan plan;
 assert(rt_tmr_tx_plan(&cal,156800000,TR_FMW,TR_LOW,&plan)&&plan.code==15680000u&&plan.gate==8&&plan.pa==0x5cff&&plan.deviation==0x34e2);
 assert(rt_tmr_tx_plan(&cal,300250000,TR_FMN,TR_MID,&plan)&&plan.gate==4&&plan.pa==0x7cff&&plan.deviation==0x1234);
 assert(rt_tmr_tx_plan(&cal,336050000,TR_FMW,TR_HIGH,&plan)&&plan.pa==0xa0ff);
 assert(rt_tmr_tx_plan(&cal,432975000,TR_FMW,TR_LOW,&plan)&&plan.gate==4);
 assert(!rt_tmr_tx_plan(&cal,121500000,TR_AM,TR_LOW,&plan)&&!rt_tmr_tx_plan(&cal,145620000,TR_AM,TR_LOW,&plan));
 cal.data[8]=0xff;cal.data[9]=5;assert(rt_tmr_tx_plan(&cal,156800000,TR_FMW,TR_LOW,&plan)&&plan.filter3k==0xf50b&&plan.filter300a==0x8be3&&plan.filter300b==0x352d);seed(&cal);
 cal.data[0]=0;assert(!rt_tmr_tx_plan(&cal,156800000,TR_FMW,TR_LOW,&plan));seed(&cal);
 cal.data[32+32+4]=0;assert(!rt_tmr_tx_plan(&cal,156800000,TR_FMW,TR_LOW,&plan));seed(&cal);
 TrState s={0};s.slot[0].mode=TR_DIRECT;s.slot[0].direct_mod=TR_FMW;s.slot[0].profile[TR_DIRECT]=(TrProfile){156800000,156800000,true};s.mic_level=4;
 RtTmrRadio r={0};RtTmrTx t;rt_tmr_tx_init(&t,&r,&s,&cal);TrTxIO io=rt_tmr_tx_io(&t);
 r.tuned=true;r.muted=false;io.stop(io.ctx);assert(r.tuned&&!r.muted&&!offs);
 cal.valid=false;assert(!io.start(io.ctx,0,TR_LOW));io.stop(io.ctx);assert(r.tuned&&!r.muted&&!offs);cal.valid=true;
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
