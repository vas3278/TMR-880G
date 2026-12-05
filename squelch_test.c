#include "squelch.h"
#include <assert.h>
int main(void){TrSquelch q[3]={0};TrSample carrier={80,10,0,true},speech={80,10,90,true},quiet={0,100,0,true};
 tr_sq_sample(&q[1],TR_SYL,5,carrier,0);tr_sq_sample(&q[1],TR_SYL,5,carrier,200);assert(q[1].signal&&!q[1].open&&!q[1].history);
 tr_sq_sample(&q[1],TR_SYL,5,speech,300);tr_sq_sample(&q[1],TR_SYL,5,speech,420);assert(q[1].open&&!q[0].open);
 tr_sq_sample(&q[1],TR_SYL,5,carrier,500);tr_sq_sample(&q[1],TR_SYL,5,carrier,1000);assert(q[1].open);tr_sq_sample(&q[1],TR_SYL,5,carrier,1150);assert(!q[1].open&&q[1].history&&q[1].last_rx_end_ms==1150);
 tr_sq_sample(&q[1],TR_SYL,5,carrier,121150);assert(tr_sq_age(&q[1],121150)==120&&q[1].last_rx_end_ms==1150);
 tr_sq_sample(&q[1],TR_SYL,5,quiet,121200);assert(!q[1].signal&&tr_sq_age(&q[1],121200)==120);
 tr_sq_sample(&q[1],TR_SYL,5,carrier,121300);tr_sq_expire(&q[1],124300);assert(!q[1].signal&&q[1].history);tr_sq_disable(&q[1],124400);assert(q[1].last_rx_end_ms==1150);
 assert(tr_sq_age(&q[1],1150)==0);
 assert(tr_sq_age(&q[1],61149)==59);
 assert(tr_sq_age(&q[1],61150)==60);
 TrSquelch wrap={.history=true,.last_rx_end_ms=UINT32_MAX-499u};
 assert(tr_sq_age(&wrap,500u)==1);
 wrap.open=true;tr_sq_leave(&wrap,1000u);assert(tr_sq_age(&wrap,1000u)==0);
 tr_sq_expire(&q[1],3601150);assert(tr_sq_age(&q[1],3601150)==-1);
 tr_sq_sample(&q[0],TR_SQL,5,carrier,0);tr_sq_sample(&q[0],TR_SQL,5,carrier,20);assert(q[0].open);tr_sq_leave(&q[0],30);assert(q[0].history);
 speech.voice_valid=false;tr_sq_sample(&q[2],TR_SYL,5,speech,0);tr_sq_sample(&q[2],TR_SYL,5,speech,200);assert(!q[2].open&&q[2].signal);
 tr_sq_reset(&q[0]);assert(!q[0].history);tr_sq_sample(&q[0],TR_AUTO,3,quiet,0);tr_sq_sample(&q[0],TR_AUTO,3,carrier,10);tr_sq_sample(&q[0],TR_AUTO,3,carrier,70);assert(q[0].open);
 return 0;}
