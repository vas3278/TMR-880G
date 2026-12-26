#include "diag_probe.h"
#include "diag_gsv.h"
#include "diag_ident.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
static int starts;
static int start(void *c,probe_id id){(void)c;(void)id;starts++;return 0;}
static int poll(void *c,probe_id id,uint8_t *r,size_t *n){(void)id;if(!c)return 0;r[0]=0xef;r[1]=0x40;r[2]=0x16;*n=3;return 1;}
static int gsv(diag_gsv *g,const char *s,uint32_t t){return diag_gsv_feed(g,s,strlen(s),t);}
int main(void){
 diag_probe p;
 diag_probe_begin(&p,PROBE_NOR,0,0,start,0);assert(p.status==PROBE_SKIPPED&&!starts);
 diag_probe_begin(&p,PROBE_NOR,0,1,start,0);diag_probe_tick(&p,PROBE_NOR,100,100,poll,diag_probe_validate,0);assert(p.status==PROBE_TIMEOUT);
 diag_probe_begin(&p,PROBE_NOR,0,1,start,0);diag_probe_tick(&p,PROBE_NOR,1,100,poll,diag_probe_validate,&p);assert(p.status==PROBE_PASSED&&p.length==3);
 uint8_t r[]={1,2};assert(diag_probe_validate(PROBE_APRS,r,2)==PROBE_UNKNOWN);
 diag_gsv g={0};
 assert(gsv(&g,"$GPGSV,2,1,05,01,10,100,30,1*00",100)==1);
 assert(gsv(&g,"$GPGSV,2,2,05,02,10,100,30,1*00",200)==2);
 assert(gsv(&g,"$GPGSV,1,1,01,01,10,100,30,2*00",300)==2);
 assert(gsv(&g,"$GPGSV,2,1,05,01,10,100,30,1*00",1100)==1);
 assert(gsv(&g,"$GPGSV,2,2,05,02,10,100,30,1*00",1200)==2);
 assert(g.groups[0].cycles==2&&g.groups[0].min_ms==1000&&g.groups[1].cycles==1);
 assert(gsv(&g,"$GPGSV,2,2,05,02,10,100,30,1*00",1300)==-1);
 uint8_t q[32];assert(diag_ident_request(IDENT_UBLOX,q,sizeof q)==8&&q[7]==0x34);
 assert(diag_ident_request(IDENT_PMTK,q,sizeof q)==13&&!memcmp(q,"$PMTK605*31\r\n",13));
 assert(!diag_ident_request(IDENT_PMTK,q,2));
 puts("PASS: probe gating, timeout, JEDEC response, GSV groups and cycles, GNSS query framing");
}
