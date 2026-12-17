/* RX-only USART2 PA3 AF7, GPS supply PB9. No PA2, TX, query or IRQ.
 * Raw bytes in numbered hex chunks, including delimiters and UART-error bytes.
 * At most 8 reads per foreground visit; overflow/errors are reported explicitly. */
#include "bsp_gps.h"
#include <stdio.h>
#include <string.h>
#define CRM 0x40023800u
#define PA 0x40020000u
#define PB 0x40020400u
#define U 0x40004400u
static const uint32_t rates[]={9600,4800,38400,19200,115200,57600,2400};
static uint32_t rd(const bsp_gps *g,uint32_t a){return g->m->read(g->m->ctx,a);}
static void wr(const bsp_gps *g,uint32_t a,uint32_t v){g->m->write(g->m->ctx,a,v);}
static void mod(const bsp_gps *g,uint32_t a,uint32_t mask,uint32_t v){wr(g,a,(rd(g,a)&~mask)|(v&mask));}
static void raw_flush(bsp_gps *g,uint32_t now){
 if(!g->log||!g->raw_n)return;
 static const char hex[]="0123456789ABCDEF";
 char data[97],s[232];unsigned n=g->raw_n;
 for(unsigned i=0;i<n;i++){data[2*i]=hex[g->raw[i]>>4];data[2*i+1]=hex[g->raw[i]&15u];}
 data[2*n]=0;
 int len=snprintf(s,sizeof s,"{\"event\":\"gps_raw\",\"ms\":%lu,\"baud\":%lu,\"offset\":%lu,\"raw_hex\":\"%s\"}",(unsigned long)now,(unsigned long)g->baud,(unsigned long)g->offset,data);
 if(len<=0||(size_t)len>=sizeof s||!diag_log_push(g->log,s,(size_t)len))g->raw_lost+=n;
 g->raw_n=0;g->raw_at=now;
}
static void report(bsp_gps *g,uint32_t now,const char *event){
 if(!g->log)return;
 char s[256];int n=snprintf(s,sizeof s,"{\"event\":\"%s\",\"ms\":%lu,\"baud\":%lu,\"locked\":%u,\"bytes\":%lu,\"uart_errors\":%lu,\"raw_lost\":%lu,\"valid\":%lu,\"invalid\":%lu,\"epochs\":%lu,\"epoch_min_ms\":%lu,\"epoch_max_ms\":%lu}",event,(unsigned long)now,(unsigned long)g->baud,g->locked,(unsigned long)g->bytes,(unsigned long)g->errors,(unsigned long)g->raw_lost,(unsigned long)g->stream->gps.valid,(unsigned long)g->stream->gps.invalid,(unsigned long)g->stream->epoch_count,(unsigned long)g->stream->epoch_min_ms,(unsigned long)g->stream->epoch_max_ms);
 if(n>0&&(size_t)n<sizeof s)diag_log_push(g->log,s,(size_t)n);
}
static int configure(bsp_gps *g,uint32_t now){
 raw_flush(g,now);wr(g,U+0xc,0);(void)rd(g,U);(void)rd(g,U+4);
 memset(g->stream,0,sizeof *g->stream);
 g->baud=rates[g->candidate];g->started=now;g->locked=0;
 uint32_t div=(g->pclk+g->baud/2u)/g->baud;
 if(div<16u||div>65535u)return -1;
 wr(g,U+8,div);wr(g,U+0xc,0x2004u);
 if(rd(g,U+8)!=div||rd(g,U+0xc)!=0x2004u)return -2;
 report(g,now,"gps_baud_try");return 0;
}
int bsp_gps_init(bsp_gps *g,const bsp_mmio *m,diag_stream *stream,diag_log *log,uint32_t pclk,uint32_t now){
 if(!g||!m||!m->read||!m->write||!stream||!pclk)return -1;
 memset(g,0,sizeof *g);g->m=m;g->stream=stream;g->log=log;g->pclk=pclk;
 if((rd(g,CRM+0x30)&3u)!=3u)return -2;
 uint32_t la=rd(g,PA+0x1c),lb=rd(g,PB+0x1c);
 if(((la&0x10000u)&&(la&8u))||((lb&0x10000u)&&(lb&0x200u)))return -3;
 /* Supply low before output; preserve every unrelated pin including RF. */
 wr(g,PB+0x28,0x200);mod(g,PB+4,0x200,0);mod(g,PB+8,3u<<18,2u<<18);
 mod(g,PB+12,3u<<18,0);mod(g,PB,3u<<18,1u<<18);
 mod(g,PA+12,3u<<6,1u<<6);mod(g,PA+0x20,15u<<12,7u<<12);mod(g,PA,3u<<6,2u<<6);
 if((rd(g,PB)&(3u<<18))!=(1u<<18)||(rd(g,PA)&(3u<<6))!=(2u<<6)||(rd(g,PA+0x20)&(15u<<12))!=(7u<<12))return -4;
 mod(g,CRM+0x40,1u<<17,1u<<17);if(!(rd(g,CRM+0x40)&(1u<<17)))return -5;
 mod(g,CRM+0x20,1u<<17,1u<<17);mod(g,CRM+0x20,1u<<17,0);
 if(rd(g,CRM+0x20)&(1u<<17))return -6;
 wr(g,U+0xc,0);mod(g,CRM+0x68,3u<<2,0);
 if(rd(g,CRM+0x68)&(3u<<2))return -7;
 wr(g,U+0x10,0);wr(g,U+0x14,0);
 int e=configure(g,now);if(e)return -8;
 wr(g,PB+0x18,0x200);return 0;
}
int bsp_gps_poll(bsp_gps *g,uint32_t now){
 for(unsigned i=0;i<8;i++){
  unsigned sts=rd(g,U);if(!(sts&0x2fu))break;
  uint8_t c=(uint8_t)rd(g,U+4);
  if(g->log){if(!g->raw_n)g->offset=g->bytes;g->raw[g->raw_n++]=c;}
  g->bytes++;
  if(sts&15u){g->errors++;g->stream->active=0;}
  else if(sts&0x20u)diag_stream_byte(g->stream,c,now,0,0);
  if(g->raw_n==sizeof g->raw)raw_flush(g,now);
 }
 if(g->raw_n&&now-g->raw_at>=100u)raw_flush(g,now);
 if(!g->locked&&g->stream->gps.valid>=3u){g->locked=1;report(g,now,"gps_baud_lock");}
 if(!g->locked&&now-g->started>=6000u){
  report(g,now,"gps_baud_result");g->candidate=(g->candidate+1u)%(sizeof rates/sizeof rates[0]);
  return configure(g,now);
 }
 if(!g->log)return 0;
 if(now-g->report_at>=10000u){
  report(g,now,"gps_stats");g->report_at=now;g->rate_index=1;
 }
 if(g->rate_index){
  unsigned i=g->rate_index-1u;
  if(i>=DIAG_NMEA_TYPES||!g->stream->gps.rate[i].count){g->rate_index=0;return 0;}
  const diag_rate *r=&g->stream->gps.rate[i];char s[180];
  unsigned long avg=r->count>1?(unsigned long)(r->total_ms/(r->count-1u)):0;
  /* Type text may come from corrupted input: encode only alphanumeric IDs. */
  char name[16];for(unsigned j=0;j<sizeof name;j++){char c=r->name[j];name[j]=(c>='A'&&c<='Z')||(c>='0'&&c<='9')?c:0;}
  int n=snprintf(s,sizeof s,"{\"event\":\"gps_rate\",\"type\":\"%s\",\"count\":%lu,\"min_ms\":%lu,\"max_ms\":%lu,\"avg_ms\":%lu}",name,(unsigned long)r->count,(unsigned long)r->min_ms,(unsigned long)r->max_ms,avg);
  if(n>0&&(size_t)n<sizeof s)diag_log_push(g->log,s,(size_t)n);
  g->rate_index++;
 }
 return 0;
}
