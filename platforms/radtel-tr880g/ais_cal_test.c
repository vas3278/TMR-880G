#include "ais_cal.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
int main(int argc,char**argv){
 assert(argc==2||argc==3);FILE*f=fopen(argv[1],"rb");assert(f);
 static RtAisCal c;static uint16_t raw[RT_AIS_TRACE_N];
 c.enabled=true;rt_ais_cal_reset(&c,true);
 if(argc==3){TrAisSettings f=tr_ais_defaults();rt_ais_cal_crc_mode(&c,true,&f.band[1]);}
 unsigned k=0;uint16_t x;
 while(fread(&x,2,1,f)==1){
  assert(x<=4095);rt_ais_cal_sample(&c,raw,k,x);if(++k%256u==0)rt_ais_cal_work(&c,raw);
 }
 for(unsigned i=0;i<100;i++)rt_ais_cal_work(&c,raw);
 fclose(f);
 if(c.crc_mode){RtAisCrcScan*r=&c.crc;printf("%u %u %u %u %u %u %u %u %u %u %u\n",r->completed,r->raw_ok,r->fir_ok,r->either_ok,r->other_crc,r->wins[r->best[0]],r->wins[r->best[1]],r->errors[14],r->errors[12],r->errors[13],r->rejected);printf("%u",r->blind_ok);for(unsigned i=RT_AIS_CRC_OLD_TRIALS;i<RT_AIS_CRC_TRIALS;i++)printf(" %u %u",r->wins[i],r->errors[i]);puts("");assert(r->completed==0||r->errors[r->best[0]]<=r->completed*RT_AIS_CRC_BITS);return 0;}
 RtAisCalRow*r=&c.row[0];
 printf("%u %u %u %u %u %u %u %d %d",r->count,r->rejected,r->score_sum,r->bit_errors,r->bits,r->hold_errors,r->hold_symbols,r->phase_sum,r->ppm_sum);
 for(unsigned i=0;i<5;i++)printf(" %d",r->tap_sum[i]);
 puts("");return 0;
}
