#include "diag_learn.h"
#include <assert.h>
#include <stdio.h>
int main(void){diag_learn l={0};unsigned p=99,v=99;
 diag_learn_begin(&l,7,3);diag_learn_sample(&l,1);assert(!diag_learn_result(&l,&p,&v));diag_learn_sample(&l,3);assert(diag_learn_result(&l,&p,&v)==1&&p==1&&v==0);
 diag_learn_begin(&l,7,3);diag_learn_sample(&l,7);diag_learn_sample(&l,3);assert(diag_learn_result(&l,&p,&v)==1&&p==2&&v==1);
 diag_learn_begin(&l,7,3);diag_learn_sample(&l,0);diag_learn_sample(&l,3);assert(diag_learn_result(&l,&p,&v)==-1);
 puts("PASS: active low/high learning, release requirement, ambiguous GPIO rejection");}
