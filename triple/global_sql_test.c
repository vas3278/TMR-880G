#include "plans.h"
#include "controls.h"
#include "display.h"
#include <assert.h>
int main(void){TrState s;TrControls c;TrDisplayView v;TrSquelch q[3]={0};tr_init(&s);tr_controls_init(&c);assert(s.sql_level==3);assert(tr_install_builtin_plans(&s));for(unsigned i=0;i<3;i++){assert(tr_select(&s,i));assert(tr_mode_short(&s));assert(tr_tune(&s,1));assert(tr_direct_commit(&s,145500000));assert(s.sql_level==3);}for(unsigned i=0;i<12;i++){tr_controls_tick(&c,&s,K9,i*100);tr_controls_tick(&c,&s,KNONE,i*100+50);}assert(s.sql_level==3&&s.slot[2].sql==9);tr_display_view(&v,&s,q,0,-1,-1,4);for(unsigned i=0;i<3;i++)assert(v.row[i].sql_level==(i==2?9:3));for(unsigned i=0;i<12;i++){tr_controls_tick(&c,&s,K7,2000+i*100);tr_controls_tick(&c,&s,KNONE,2050+i*100);}assert(s.sql_level==3&&s.slot[2].sql==0);assert(tr_direct_commit(&s,145525000));assert(s.slot[2].sql==3);assert(tr_set_step(&s,100000));for(unsigned i=0;i<3;i++)assert(s.slot[i].step_hz==100000);return 0;}
