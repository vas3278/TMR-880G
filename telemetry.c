#include "feature.h"
#if TR_FEATURE_TELEMETRY
#include "telemetry.h"
#include "user_store.h"
_Static_assert(sizeof(float)==4,"TDR4 float size");
void tr_tdr4_encode(uint32_t frame[TR_TDR4_WORDS],uint32_t seq,uint32_t ms,const TrRuntime *runtime,const TrState *s,const TrTelemetryMetrics *d,uint32_t (*clock_us)(void *),void *ctx){
 const TrScheduler *r=&runtime->rx;unsigned i=r->trace_slot;
 if(i>=3)i=0;
 TrProbeSample p=r->diag_raw[i];
  frame[0]=0x34524454u;frame[1]=seq;frame[2]=ms;
  frame[3]=r->hz[i];frame[4]=p.rssi|((uint32_t)p.voice<<16);
  frame[5]=p.noise|((uint32_t)p.glitch<<8)|((uint32_t)r->phase<<16)|((uint32_t)(r->slot+1)<<24);
  frame[6]=i|((uint32_t)s->slot[i].sql<<8)|((uint32_t)s->syl<<16)|((uint32_t)runtime->q[i].open<<17);
  frame[7]=r->diag_seq[i];frame[8]=r->trace_count;
  frame[9]=r->diag_ms[i];frame[10]=d->tr_diag_missed;frame[11]=d->tr_diag_late;
  frame[12]=r->trace_seq;frame[13]=r->trace_flags|((uint32_t)r->trace_count<<8)|((uint32_t)r->trace_slot<<16);
  memcpy(&frame[14],&r->trace_features,7*sizeof(float));memcpy(&frame[21],r->trace_bg,3*sizeof(float));memcpy(&frame[24],&r->trace_acc,sizeof(float));
  frame[25]=r->trace_af_last|((uint32_t)r->trace_af_lo<<8)|((uint32_t)r->trace_af_hi<<16);
  frame[26]=r->trace_af_total;frame[27]=r->trace_af_samples;frame[28]=r->trace_seq;
  for(unsigned j=0;j<3;j++){frame[29+j]=d->visit_period[j];frame[32+j]=d->visit_dwell[j];frame[35+j]=d->visit_max[j];frame[38+j]=d->visit_count[j];}
  frame[41]=d->loop_last;frame[42]=d->loop_max;frame[43]=d->tune_us;frame[44]=d->read_us;frame[45]=d->lcd_us;frame[46]=d->tick_us;frame[47]=d->uart_us;frame[48]=d->render_us;frame[49]=d->adc_us;frame[50]=d->key_us;
  frame[51]=d->tr_diag_gap.min;frame[52]=d->tr_diag_gap.max;frame[53]=d->tr_diag_read.max;frame[54]=d->tr_diag_tune.max;frame[55]=d->tr_diag_tick.max;frame[56]=d->tr_diag_lcd.max;frame[57]=d->uart_skipped;
  frame[58]=((uint32_t)r->received_type[i]<<2)|((uint32_t)r->received_code[i]<<24)|r->tone_match|((uint32_t)r->tone_wait<<1)|((uint32_t)r->tone_type[i]<<8)|((uint32_t)r->tone_code[i]<<16);
  frame[59]=r->tone_wait?clock_us(ctx)-r->tone_since:0;
  frame[60]=r->window.count;frame[61]=r->slot>=0?clock_us(ctx)-r->since:0;
  frame[62]=d->tr_diag_cycle.max;frame[63]=d->tr_diag_gap.count;
  frame[64]=~tr_user_crc_add(~0u,(const uint8_t*)frame,64*4);
}

#endif
