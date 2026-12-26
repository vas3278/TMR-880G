#include "sql_exp085.h"
#include <assert.h>
int main(void){
 for(unsigned i=1;i<9;i++){assert(tr085_limit(i)>tr085_limit(i+1));assert(tr085_fast(i)>tr085_fast(i+1));assert(tr085_hold(i)>tr085_hold(i+1));}
 Tr085Window w={0};tr085_add(&w,10,10,false,0);assert(tr085_cost(&w)==140);
 for(unsigned i=0;i<7;i++)tr085_add(&w,10,10,false,0);
 assert(tr085_cost(&w)==140);
 tr085_add(&w,90,90,false,0);assert(tr085_cost(&w)>140);
 TrSql082 s={0};tr082_start(&s,100,0);assert(tr085_sample(&s,3,10,10,1000));assert(tr085_sample(&s,3,90,90,2000));assert(!tr085_sample(&s,3,90,90,3000));assert(!tr085_sample(&s,3,10,10,4000));assert(tr085_sample(&s,3,10,10,6000));
 TrSqlCal c=tr_sql_cal_default();assert(tr_sql_cal_valid(&c));
 for(unsigned i=1;i<=9;i++){assert(tr085_limit_cal(i,&c)==tr085_limit(i));assert(tr085_fast_cal(i,&c)==tr085_fast(i));assert(tr085_hold_cal(i,&c)==tr085_hold(i));}
 for(unsigned n=0;n<128;n++)for(unsigned g=0;g<256;g++)assert(tr085_raw_cal(n,g,&c)==tr085_raw(n,g));
 c.base=10;c.fast=60;for(unsigned i=1;i<=9;i++)assert(tr085_fast_cal(i,&c)<=tr085_limit_cal(i,&c));
 c.base=0;assert(!tr_sql_cal_valid(&c));
 return 0;
}
