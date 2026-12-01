#include "sql_exp082.h"
#include <assert.h>
int main(void){
 TrSql082 a={0},b={0};int acc;bool activity;
 assert(!tr082_open(&a,3,10,false,150,20,0,0,0,0,1000,&acc,&activity));
 assert(acc==4&&a.used==1);
 assert(tr082_open(&a,3,10,false,150,20,0,0,0,0,21000,&acc,&activity));
 assert(acc==8&&a.used==2&&b.used==0);
 tr082_start(&a,150,21000);assert(a.used==2&&a.score==8);
 tr082_copy_window(&a,10);assert(a.used==3&&a.copied);
 tr082_copy_window(&a,10);assert(a.used==3);
 assert(tr082_open(&a,3,10,false,150,20,0,0,0,0,41000,&acc,&activity));
 assert(a.used==4&&!a.copied);
 for(unsigned i=0;i<30;i++)tr082_open(&a,3,16,false,150,20,0,0,0,0,61000+i*20000,&acc,&activity);
 assert(a.used==16);
 tr082_copy_window(&a,4);assert(a.used==4);
 assert(tr082_hold_window(&a,true,5,3));assert(a.score==12&&a.used==4);
 assert(tr082_sample(&a,3,150,20,0,700000));
 assert(tr082_sample(&a,3,90,75,85,701000));
 assert(tr082_sample(&a,3,90,75,85,702000)&&a.muted);
 assert(!tr082_sample(&a,3,90,75,85,722000));
 return 0;
}
