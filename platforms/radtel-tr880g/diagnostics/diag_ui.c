#include "diag_ui.h"
#include <stdio.h>
#include <string.h>
#include <inttypes.h>
static const char *status(probe_status s){
 static const char *const names[]={"NOT RUN","WAIT","PASSED","FAILED","TIMEOUT","UNKNOWN","SKIPPED"};
 return (unsigned)s<sizeof names/sizeof *names?names[s]:"UNKNOWN";
}
static unsigned count(uint16_t m){unsigned n=0;while(m){n+=m&1u;m>>=1;}return n;}
void diag_ui_dashboard(diag_ui *u,const diag_app *a){
 memset(u,0,sizeof *u);
 snprintf(u->line[0],31,"RT880G HW DIAGNOSTIC");
 snprintf(u->line[1],31,"HOST MODEL / NO TX");
 static const char *const names[]={"NOR FLASH","BK4819 A","BK4819 B","APRS MODEM","SI4732","GNSS IDENT"};
 for(unsigned i=0;i<PROBE_COUNT;i++)snprintf(u->line[3+i],31,"%-15s %s",names[i],status(a->probes[i].status));
 snprintf(u->line[10],31,"KEYS %u/16",count(a->keys_seen));
 snprintf(u->line[11],31,"NMEA OK %" PRIu32,a->stream.gps.valid);
 snprintf(u->line[12],31,"NMEA BAD %" PRIu32,a->stream.gps.invalid);
 snprintf(u->line[13],31,"UTC EPOCHS %" PRIu32,a->stream.epoch_count);
 snprintf(u->line[15],31,"LOG %u/8192",(unsigned)a->log.used);
 snprintf(u->line[16],31,"LOG LOST %" PRIu32,a->log.dropped);
 snprintf(u->line[19],31,"KEYS       GPS       LOG");
}
void diag_ui_gps(diag_ui *u,const diag_app *a,unsigned page){
 memset(u,0,sizeof *u);snprintf(u->line[0],31,"GPS TIMING");
 snprintf(u->line[1],31,"TYPE         COUNT   mHz");
 if(page>1)page=1;
 for(unsigned i=0;i<12;i++){
  const diag_rate *r=&a->stream.gps.rate[page*12+i];if(!r->count)continue;
  uint64_t mhz=r->total_ms?UINT64_C(1000000)*(r->count-1)/r->total_ms:0;
  if(mhz>999999)mhz=999999;
  snprintf(u->line[3+i],31,"%.10s %10" PRIu32 " %6" PRIu32,r->name,r->count,(uint32_t)mhz);
 }
 snprintf(u->line[16],31,"UTC EPOCHS %" PRIu32,a->stream.epoch_count);
 snprintf(u->line[17],31,"RX BYTES %" PRIu32,a->stream.bytes);
 snprintf(u->line[19],31,"PAGE %u/2",page+1);
}
void diag_ui_keys(diag_ui *u,const diag_app *a){
 memset(u,0,sizeof *u);snprintf(u->line[0],31,"KEYBOARD / GPIO");
 snprintf(u->line[1],31,"SEEN %u/16",count(a->keys_seen));
 static const char *const names[]={"0","1","2","3","4","5","6","7","8","9","MENU","UP","DOWN","EXIT","STAR","HASH"};
 for(unsigned i=0;i<16;i++)snprintf(u->line[2+i],31,"%-6s %s",names[i],a->keys_seen&(1u<<i)?"SEEN":"WAIT");
 snprintf(u->line[18],31,"MASK %04X CODE %d",(unsigned)a->last_mask,a->last_key);
 snprintf(u->line[19],31,"LEARN: %s",a->learn.active?"ACTIVE":"IDLE");
}
