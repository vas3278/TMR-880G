#include "diag_app.h"
#include "diag_ui.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void){
 static diag_app a;diag_ui u;diag_app_init(&a,0);
 for(unsigned i=0;i<16;i++){diag_app_key(&a,(uint16_t)(1u<<i),i+1);diag_app_key(&a,0,i+2);}
 assert(a.keys_seen==65535);
 const char *s="$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W*6A\r\n";
 for(;*s;s++)diag_app_gps(&a,(uint8_t)*s,100);
 assert(a.stream.gps.valid==1&&a.stream.epoch_count==1);
 diag_app_probe_start(&a,PROBE_APRS,200,0,0,0);assert(a.probes[PROBE_APRS].status==PROBE_SKIPPED);
 diag_ui_dashboard(&u,&a);assert(strstr(u.line[6],"SKIPPED"));
 diag_ui_keys(&u,&a);assert(strstr(u.line[1],"16/16"));
 diag_ui_gps(&u,&a,0);assert(strstr(u.line[3],"GPRMC"));
 const uint8_t *p;size_t n=diag_log_peek(&a.log,&p);assert(n&&p[0]=='{');
 printf("PASS: integrated app, key coverage, GPS stream, gated probes, log and UI; state=%zu bytes\n",sizeof a);
}
