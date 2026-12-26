/* Host replay of the actual shared/exclusive decoder, no radio and no
 * synthesized padding: reset at each independent captured PA5 window. */
#include "tmr_ais_live.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static RtTmrAis rx;
static uint16_t pcm[32000];
static unsigned seq;
void rt_ais_replay_accepted(const uint8_t *raw,unsigned n){
 printf("%u,",seq);
 for(unsigned i=0;i<n;i++)printf("%02x",raw[i]);
 puts("");
}
int main(int argc,char **argv){
 bool legacy=false;unsigned block=128;
 for(int i=1;i<argc;i++){
  if(!strcmp(argv[i],"--legacy"))legacy=true;
  else if(!strcmp(argv[i],"--block")&&++i<argc){block=(unsigned)strtoul(argv[i],0,10);if(!block||block>512)return 2;}
  else return 2;
 }
 uint16_t h[2];
 while(fread(h,2,2,stdin)==2){
  seq=h[0];unsigned n=h[1];assert(n<=32000&&fread(pcm,2,n,stdin)==n);
  memset(&rx,0,sizeof rx);rt_tmr_ais_enter(&rx);rx.capture=true;
  rx.schedule.phase=RT_AIS_LISTEN;rx.settings.sql=0;
  for(unsigned i=0;i<n;i+=block){
   unsigned count=n-i<block?n-i:block;
   rt_tmr_ais_block(&rx,pcm+i,count,i*1000u/RT_ML_RATE);
   (legacy?rt_tmr_ais_work:rt_tmr_ais_work_shared)(&rx,i*1000u/RT_ML_RATE);
   assert(!rx.pressure&&!rx.protected&&!rx.fault&&!rx.gaps);
  }
  fprintf(stderr,"%u,%lu,%lu,%lu,%lu,%lu\n",seq,(unsigned long)rx.fast_ok,(unsigned long)rx.fast_rescued,(unsigned long)rx.legacy_ok,(unsigned long)rx.fast_short_attempts,(unsigned long)rx.fast_short_ok);
 }
 return ferror(stdin)?1:0;
}
