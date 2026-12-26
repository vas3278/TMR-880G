#include "diag_stream.h"
#include <assert.h>
#include <stdio.h>
static void feed(diag_stream *d,const char *s,uint32_t ms){
 unsigned cs=0;diag_stream_byte(d,'$',ms,0,0);
 for(;*s;s++){cs^=(unsigned char)*s;diag_stream_byte(d,(uint8_t)*s,ms,0,0);}
 char tail[5];snprintf(tail,sizeof tail,"*%02X\n",cs);for(char *p=tail;*p;p++)diag_stream_byte(d,(uint8_t)*p,ms,0,0);
}
int main(void){
 diag_stream d={0};
 feed(&d,"GNRMC,123519.100,A",100);feed(&d,"GNGGA,123519.100,0",150);
 feed(&d,"GNRMC,123519.200,A",200);feed(&d,"GNGGA,123519.200,0",250);
 assert(d.gps.valid==4&&d.epoch_count==2&&d.epoch_min_ms==100&&d.epoch_max_ms==100);
 feed(&d,"GNRMC,999999,A",300);assert(d.epoch_count==2);
 diag_stream_byte(&d,'$',400,0,0);for(unsigned i=0;i<300;i++)diag_stream_byte(&d,'X',400,0,0);
 assert(d.truncated==1);
 feed(&d,"GNRMC,123519.300,A",300);assert(d.epoch_count==3);
 puts("PASS: NMEA stream, duplicate RMC/GGA epochs, fractional UTC, malformed UTC and recovery");
}
