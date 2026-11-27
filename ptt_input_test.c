#include "ptt_input.h"
#include <assert.h>
int main(void){
 TrPttInput p;tr_ptt_input_init(&p);
 assert(tr_ptt_input_tick(&p,0,0)==255);assert(tr_ptt_input_tick(&p,0,20)==0);
 assert(tr_ptt_input_tick(&p,1,21)==0);assert(tr_ptt_input_tick(&p,0,25)==0);
 assert(tr_ptt_input_tick(&p,3,30)==0);assert(tr_ptt_input_tick(&p,3,50)==3);
 /* Addition of a second PTT does not stop the first during debounce. */
 tr_ptt_input_init(&p);
 assert(tr_ptt_input_tick(&p,0,0)==255);
 assert(tr_ptt_input_tick(&p,0,20)==0);
 assert(tr_ptt_input_tick(&p,1,21)==0);assert(tr_ptt_input_tick(&p,1,41)==1);
 assert(tr_ptt_input_tick(&p,3,42)==1);assert(tr_ptt_input_tick(&p,3,62)==3);
 assert(tr_ptt_input_tick(&p,2,63)==2); /* release is immediate */
 assert(tr_ptt_input_tick(&p,2,83)==2);
 assert(tr_ptt_input_tick(&p,255,84)==255);
 assert(tr_ptt_input_tick(&p,0,85)==255);assert(tr_ptt_input_tick(&p,0,105)==0);
 tr_ptt_input_init(&p);
 assert(tr_ptt_input_tick(&p,0,UINT32_MAX-10)==255);
 assert(tr_ptt_input_tick(&p,0,9)==0);
 return 0;
}
