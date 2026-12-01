#include "syl_activity.h"
#include <assert.h>
int main(void){
 TrSylActivity a={0},b={0};
 assert(!tr_syl_activity(&a,true,true,70,5,4,15000));
 assert(tr_syl_activity(&a,true,true,76,5,4,30000));
 assert(!tr_syl_activity(&b,true,true,76,0,4,30000));
 assert(tr_syl_activity(&a,true,true,76,0,4,700000));
 assert(!tr_syl_activity(&a,true,true,76,0,4,831000));
 assert(!tr_syl_activity(&a,false,true,76,9,4,832000));
 for(unsigned t=0;t<100;t++)assert(!tr_syl_activity(&b,true,true,76,0,4,40000+t*15000));
 a=(TrSylActivity){0};
 assert(!tr_syl_activity(&a,true,true,70,5,4,1000));
 assert(!tr_syl_activity(&a,true,true,70,0,4,500000));
 assert(!tr_syl_activity(&a,true,true,76,5,4,750000));
 assert(tr_syl_activity(&a,true,true,80,5,4,850000));
 assert(!tr_syl_activity(&a,false,true,80,0,4,851000));
 return 0;
}
