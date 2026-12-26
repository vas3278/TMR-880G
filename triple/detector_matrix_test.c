#include "detector.h"
#include <assert.h>
#include <stdio.h>
static TrWindow make(uint32_t hz,uint32_t t,unsigned kind){
 TrWindow w;uint16_t prev=0;tr_window_begin(&w,hz,t);
 for(unsigned i=0;i<10;i++){
 unsigned voice=kind==0?5:kind==1?100:kind==2?(i%2?200:0):(i%2?12:10);
 assert(tr_window_add(&w,(TrProbeSample){200,voice,20,3},t+i*1000,&prev));
 }return w;
}
int main(void){
 TrDetector d[3]={0};
 for(unsigned i=0;i<3;i++)for(unsigned n=0;n<12;n++){
 TrWindow w=make(156000000+i*25000,n*60000,0);
 assert(tr_detector_push(&d[i],&w,false));
 for(unsigned syl=0;syl<2;syl++)for(unsigned l=1;l<=9;l++)assert(!tr_detector_open(&d[i],syl,l,w.end));
 }
 for(unsigned k=1;k<=3;k++){
 TrWindow w=make(156000000,720000+k*60000,k);
 assert(tr_detector_push(&d[0],&w,false));
 for(unsigned syl=0;syl<2;syl++){
 bool previous=true;
 for(unsigned l=1;l<=9;l++){
 bool open=tr_detector_open(&d[0],syl,l,w.end);
 assert(!open||previous);previous=open;
 if(k!=2)assert(!open);
 if(k==2&&l==1)assert(open);
 }
 }
 assert(!tr_detector_open(&d[0],false,1,w.end+300000));
 assert(d[1].history.count==12&&d[2].history.count==12);
 printf("pattern %u AUTO=%u SYL=%u\n",k,d[0].auto_score,d[0].syl_score);
 }
 return 0;
}
