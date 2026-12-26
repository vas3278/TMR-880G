#include "ais_window_log.h"
#include <stdio.h>
#include <assert.h>
static RtTmrAis a;
int main(void){
 TrWindowDiag w={0};RtWindowLog l={0};
 tr_wd_start(&w,0,145620000,1,1,3,0,10,30,10,0,250);
 tr_wd_sample(&w,(TrProbeSample){.rssi=212,.noise=9},0,false,1000,3);
 tr_wd_end(&w,30000,0,(uint8_t[24]){1,1,0,1},24);
 a.schedule.channel=1;a.settings.gain=3;a.fast_sync=10;
 rt_log_start(&l,&a,UINT32_MAX-999);
 a.schedule.channel=0;a.fast_sync+=4;a.fast_bad++;a.fast_ok+=2;a.fast_rescued++;
 l.samples=1024;
 rt_log_finish(&l,&a,&w,26000,1);
 rt_log_finish(&l,&a,&w,26000,1);
 assert(w.seq==4&&!w.drops);
 return fwrite(w.ring,1,w.head,stdout)!=w.head;
}
