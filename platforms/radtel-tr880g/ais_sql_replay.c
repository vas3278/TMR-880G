#include "tmr_ais.h"
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <string.h>
int main(int argc,char**argv){
 if(argc!=3)return 1;
 unsigned level=(unsigned)atoi(argv[2]);FILE*f=fopen(argv[1],"rb");assert(f);
 static RtTmrAis a;uint16_t h[3],pcm[65504],bk[1400][2];
 while(fread(h,2,3,f)==3){
  unsigned n=h[1],rows=h[2];assert(n<=65504&&rows<=1400);
  assert(fread(pcm,2,n,f)==n&&fread(bk,4,rows,f)==rows);
  memset(&a,0,sizeof a);rt_tmr_ais_enter(&a);rt_tmr_ais_sql(&a,level);a.capture=true;a.schedule.phase=RT_AIS_LISTEN;
  unsigned j=0;
  for(unsigned i=0;i<n;i+=256){
   unsigned end=i+256<n?i+256:n;
   while(j<rows&&(bk[j][0]==65535u||bk[j][0]<end)){
    if(j%2==0&&bk[j][0]!=65535u)rt_tmr_ais_noise_read(&a,bk[j][0],bk[j][1]&127u);
    j++;
   }
   rt_tmr_ais_block(&a,pcm+i,end-i,1+i/48);
  }
  printf("%u,%u,%u,%u,%u,%u,%u,%u\n",h[0],a.sql_ok,a.sql_bad,a.sql_skip,a.sql_unknown,a.sql_pending,a.candidates,a.frames[0]);
 }
 fclose(f);return 0;
}
