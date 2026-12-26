#include "ais_trace.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint8_t bytes[RT_AIS_TRACE_HEADER+RT_AIS_TRACE_N*2u+2];
static size_t n;
static size_t sink(void*ctx,const uint8_t*p,size_t len){
 (void)ctx;if(len>3)len=3;
 assert(n+len<=sizeof bytes);memcpy(bytes+n,p,len);n+=len;return len;
}
static uint16_t u16(unsigned i){return (uint16_t)(bytes[i]|(bytes[i+1]<<8));}
static void send(RtAisTrace*t){n=0;while(t->ready)rt_ais_trace_drain(t,sink,0);assert(n==sizeof bytes);}
int main(int argc,char**argv){
 static RtAisTrace t;rt_ais_trace_arm(&t,true);
 for(unsigned i=0;i<256;i++)rt_ais_trace_sample(&t,(uint16_t)(2000+(i&1)),i,10,1,2,i==255);
 assert(t.left==RT_AIS_TRACE_POST&&t.reason==1u);
 for(unsigned i=256;i<RT_AIS_TRACE_N;i++)rt_ais_trace_sample(&t,(uint16_t)(2100+i%128),i,20,1,2,false);
 assert(t.ready);rt_ais_trace_gap(&t); /* an already complete record survives retune */
 send(&t);assert(t.sent==1&&!t.ready&&!t.have&&bytes[26]==1&&bytes[27]==2&&bytes[28]==1);
 assert(!memcmp(bytes,"AISRAW1\n",8)&&u16(20)==RT_AIS_TRACE_N&&u16(22)==47985&&u16(24)==256);
 for(unsigned i=0;i<RT_AIS_TRACE_N;i++)assert(u16(32+2*i)==(i<256?2000+(i&1):2100+i%128));
 uint16_t crc=0xffffu;
 for(unsigned i=0;i<sizeof bytes-2;i++){crc^=(uint16_t)bytes[i]<<8;for(int j=0;j<8;j++)crc=(uint16_t)((crc<<1)^((crc&0x8000u)?0x1021u:0));}
 assert(crc==u16(sizeof bytes-2));
 if(argc==2){FILE*f=fopen(argv[1],"wb");assert(f&&fwrite(bytes,1,n,f)==n);fclose(f);}
 for(unsigned i=0;i<320;i++)rt_ais_trace_sample(&t,2000,i,30,0,2,false);
 for(unsigned i=320;i<384;i++)rt_ais_trace_sample(&t,(i&1)?2200:1800,i,30,0,2,false);
 assert(t.left&&t.reason==2);
 rt_ais_trace_gap(&t);assert(!t.left&&!t.ready&&!t.have);
 rt_ais_trace_arm(&t,true);
 for(unsigned i=0;i<1440000u;i++)rt_ais_trace_sample(&t,2000,i,30000,0,2,false);
 assert(t.left&&t.reason==3);
 puts("PASS: raw ADC trace: chronological pre/post, CRC, partial UART, gap, independent energy and reference triggers");
}
