#include "timing.h"
#include <assert.h>
int main(void){volatile TrTiming t={0};tr_timing_add(&t,20);tr_timing_add(&t,5);tr_timing_add(&t,40);assert(t.count==3&&t.min==5&&t.max==40);tr_timing_add(&t,(uint32_t)3-(uint32_t)(UINT32_MAX-2));assert(t.min==5&&t.count==4);t.count=UINT32_MAX;tr_timing_add(&t,0);assert(t.count==UINT32_MAX&&t.min==0);}
