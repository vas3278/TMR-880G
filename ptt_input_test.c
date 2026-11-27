#include "ptt_input.h"
#include <assert.h>
int main(void){TrPttInput p;tr_ptt_input_init(&p);
 assert(tr_ptt_input_tick(&p,0,0)==255);assert(tr_ptt_input_tick(&p,0,20)==0);
 assert(tr_ptt_input_tick(&p,1,21)==0);assert(tr_ptt_input_tick(&p,0,25)==0);
 assert(tr_ptt_input_tick(&p,3,30)==0);assert(tr_ptt_input_tick(&p,3,50)==3);
 assert(tr_ptt_input_tick(&p,2,51)==255);assert(tr_ptt_input_tick(&p,2,71)==2);
 assert(tr_ptt_input_tick(&p,255,72)==255);assert(tr_ptt_input_tick(&p,0,73)==255);assert(tr_ptt_input_tick(&p,0,93)==0);
 tr_ptt_input_init(&p);assert(tr_ptt_input_tick(&p,0,UINT32_MAX-10)==255);assert(tr_ptt_input_tick(&p,0,9)==0);return 0;}
