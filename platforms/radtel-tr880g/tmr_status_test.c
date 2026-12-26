#include "tmr_status.h"
#include <assert.h>
#include <stdio.h>
int main(void){
 RtStatus s={0};uint64_t v[RT_STATUS_N];uint8_t pct[RT_STATUS_N];
 uint32_t t=UINT32_MAX-1000000u;
 rt_status_mark(&s,t,RT_STATUS_RX);
 rt_status_mark(&s,t+=2000000u,RT_STATUS_SWITCH);
 rt_status_mark(&s,t+=1000000u,RT_STATUS_A);
 rt_status_mark(&s,t+=3000000u,RT_STATUS_B);
 rt_status_mark(&s,t+=2000000u,RT_STATUS_TX);
 rt_status_mark(&s,t+=1000000u,RT_STATUS_IDLE);
 rt_status_mark(&s,t+=1000000u,RT_STATUS_RX);
 assert(rt_status_times(&s,true,v)==10000000u);
 assert(v[RT_STATUS_RX]==2000000&&v[RT_STATUS_A]==3000000&&v[RT_STATUS_TX]==1000000);
 assert(rt_status_times(&s,false,v)==10000000u);
 rt_status_percent(v,10000000,pct);assert(pct[0]==20&&pct[1]==10&&pct[2]==30&&pct[3]==20&&pct[4]==10&&pct[5]==10);
 for(unsigned i=0;i<60;i++)rt_status_mark(&s,t+=1000000u,RT_STATUS_RX);
 assert(rt_status_times(&s,false,v)==55000000u&&v[0]==55000000u);
 assert(rt_status_times(&s,true,v)==70000000u);
 rt_status_mark(&s,t+=2345678u,RT_STATUS_B);
 assert(rt_status_times(&s,false,v)==57345678u);
 rt_status_mark(&s,t+=65000000u,RT_STATUS_IDLE);
 assert(rt_status_times(&s,false,v)==57345678u&&v[RT_STATUS_B]==57345678u);
 assert(rt_status_times(&s,true,v)==137345678u);
 uint64_t thirds[RT_STATUS_N]={1,1,1,0,0,0};rt_status_percent(thirds,3,pct);
 assert(pct[0]+pct[1]+pct[2]==100&&pct[0]==34&&pct[1]==33);
 const char*g="$GNGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*00";
 rt_status_nmea(&s,g,strlen(g),100);assert(s.gga_ok&&s.sats==8&&s.hdop100==90&&s.gps_at==100);
 g="$GNGGA,123519,,,,,0,00,99.9,,,,,,*00";rt_status_nmea(&s,g,strlen(g),200);assert(!s.gga_ok);
 const char*z="$GNGST,123519,1,2,3,4,0.75,1.25,4.2*00";
 rt_status_nmea(&s,z,strlen(z),300);assert(s.gst_ok&&s.lat_sd_cm==75&&s.lon_sd_cm==125&&s.gst_at==300);
 z="$GNGST,123519,1,2,3,4,,1.25,4.2*00";rt_status_nmea(&s,z,strlen(z),400);assert(!s.gst_ok);
 RtStatus q={0};rt_status_mark(&q,0,RT_STATUS_RX);
 rt_status_mark(&q,1111111,RT_STATUS_TX);rt_status_mark(&q,2222222,RT_STATUS_A);
 rt_status_mark(&q,3333333,RT_STATUS_B);rt_status_mark(&q,4444444,RT_STATUS_SWITCH);
 rt_status_mark(&q,4999999,RT_STATUS_IDLE);rt_status_mark(&q,5000000,RT_STATUS_RX);
 uint64_t exact[RT_STATUS_N];assert(rt_status_times(&q,true,exact)==5000000u);
 assert(rt_status_times(&q,false,v)==5000000u);
 for(unsigned i=0;i<RT_STATUS_N;i++)assert(v[i]>exact[i]?v[i]-exact[i]<RT_STATUS_QUANTUM_US:exact[i]-v[i]<RT_STATUS_QUANTUM_US);
 printf("Status state: %zu bytes\n",sizeof(RtStatus));
 puts("PASS: status RF occupancy, wrapping time, rolling buckets, exact percentages and GPS GGA/GST");
}
