#include "bsp_boot.h"
#include <stdio.h>
#include <string.h>
static const char *const names[]={"cpu","external_low","clock","rf_bus","rf_off","uart","ready"};
static void record(bsp_boot *b,unsigned stage,int status){
 b->stage=stage;b->result[stage]=status;
 char line[160];
 int n=snprintf(line,sizeof line,"{\"event\":\"startup\",\"stage\":\"%s\",\"status\":%d,\"physical_rf_off_verified\":false}",names[stage],status);
 if(n>0&&(size_t)n<sizeof line)diag_log_push(&b->app.log,line,(size_t)n);
}
int bsp_boot_run(bsp_boot *b,const bsp_boot_ops *o){
 if(!b||!o||!o->cpu||!o->low||!o->clock||!o->rf_bus||!o->rf_off||!o->uart)return -1;
 memset(b,0,sizeof *b);diag_app_init(&b->app,0);
 for(unsigned i=0;i<BOOT_STAGE_COUNT;i++)b->result[i]=-999;
 int e;
#define STAGE(s,call) do{e=(call);record(b,s,e);if(e)return -1;}while(0)
 STAGE(BOOT_CPU,o->cpu(o->ctx,&b->identity));
 STAGE(BOOT_LOW,o->low(o->ctx));
 STAGE(BOOT_CLOCK,o->clock(o->ctx,&b->clock));
 STAGE(BOOT_RF_BUS,o->rf_bus(o->ctx,&b->rf));
 STAGE(BOOT_RF_OFF,o->rf_off(o->ctx,&b->rf));
 STAGE(BOOT_UART,o->uart(o->ctx,&b->uart,&b->clock));
 record(b,BOOT_READY,0);b->ready=1;return 0;
#undef STAGE
}
