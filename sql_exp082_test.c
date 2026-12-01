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
 /* A copied window does not create or extend speech confirmation. */
 TrSql082 syl={0};
 tr082_open(&syl,3,10,true,150,20,0,70,5,3,1000,&acc,&activity);
 tr082_open(&syl,3,10,true,150,20,0,76,5,3,21000,&acc,&activity);
 tr082_open(&syl,3,10,true,150,20,0,82,5,3,41000,&acc,&activity);
 assert(activity&&syl.hits==2);
 uint32_t until=syl.until,last=syl.last;
 int prev=syl.prev;unsigned hits=syl.hits;
 tr082_copy_window(&syl,10);
 assert(syl.until==until&&syl.last==last&&syl.prev==prev&&syl.hits==hits);
 assert(!tr082_syl(&syl,82,150,0,until));
 /* Negative evidence is copied exactly, not turned into a positive vote. */
 TrSql082 quiet={0};
 for(unsigned i=0;i<20;i++)assert(!tr082_open(&quiet,3,4,false,100,75,85,0,0,0,i*20000u,&acc,&activity));
 assert(quiet.used==4&&acc==0&&quiet.evidence[3]<0);
 int8_t value=quiet.evidence[3];
 tr082_copy_window(&quiet,4);assert(quiet.used==4&&quiet.evidence[3]==value);
 tr082_copy_window(&quiet,4);assert(quiet.used==4);
 TrSql082 empty={0};tr082_copy_window(&empty,10);assert(!empty.used&&!empty.copied);
 return 0;
}
