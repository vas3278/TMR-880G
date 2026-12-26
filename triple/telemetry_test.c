#include "telemetry.h"
#include "user_store.h"
#include <assert.h>
static uint32_t clock_us(void *p){(void)p;return 1000;}
int main(void){
 static TrRuntime r;static TrState s;TrTelemetryMetrics d={0};uint32_t f[65];
 r.rx.slot=-1;r.rx.trace_slot=9;r.rx.hz[0]=156800000;r.rx.diag_raw[0].rssi=123;d.loop_last=42;
 tr_tdr4_encode(f,7,50,&r,&s,&d,clock_us,0);
 assert(f[0]==0x34524454u&&f[1]==7&&f[2]==50&&f[3]==156800000&&f[4]==123&&f[41]==42&&f[61]==0);
 assert(f[64]==~tr_user_crc_add(~0u,(const uint8_t*)f,256));return 0;
}
