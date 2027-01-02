#ifndef RT_TMR_STATUS_H
#define RT_TMR_STATUS_H
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
/* RF occupancy, not decoded voice activity or CPU utilization.
 * Actual capture/PA edges, cooperative radio phase edges. Twelve 5s
 * buckets: current + eleven complete (55..60s after warm-up).
 * Kept independent of mode transitions and decoder scratch. */
enum {RT_STATUS_RX,RT_STATUS_TX,RT_STATUS_A,RT_STATUS_B,RT_STATUS_SWITCH,RT_STATUS_IDLE,RT_STATUS_N};
#define RT_STATUS_BUCKET_US 5000000u
#define RT_STATUS_BUCKETS 11u /* complete buckets + exact current */
#define RT_STATUS_QUANTUM_US 20000u
#define RT_STATUS_BUCKET_TICKS (RT_STATUS_BUCKET_US/RT_STATUS_QUANTUM_US)
typedef struct {
 uint64_t total[RT_STATUS_N];
 uint32_t current[RT_STATUS_N],at,used;
 uint8_t buckets[RT_STATUS_BUCKETS][RT_STATUS_N],head,filled,state;bool started;
 uint32_t gps_at,gst_at,batt_at;
 uint16_t hdop100,lat_sd_cm,lon_sd_cm;
 uint8_t sats,batt_dv;
 bool gga_ok,gst_ok,batt_ok;
} RtStatus;
_Static_assert(RT_STATUS_BUCKET_US%RT_STATUS_QUANTUM_US==0&&RT_STATUS_BUCKET_TICKS<=255,"packed status buckets");
_Static_assert(sizeof(RtStatus)<=176,"status SRAM budget");
/* Quantize only completed buckets, preserving the exact 5s sum. Each
 * state's error is <20ms per bucket; cumulative counters remain exact.
 * This reduces the permanent SRAM cost without shrinking the DMA or stack. */
static inline void rt_status_roll(RtStatus*s){
 uint16_t rem[RT_STATUS_N];unsigned sum=0;uint8_t *b=s->buckets[s->head];
 for(unsigned i=0;i<RT_STATUS_N;i++){b[i]=(uint8_t)(s->current[i]/RT_STATUS_QUANTUM_US);rem[i]=(uint16_t)(s->current[i]%RT_STATUS_QUANTUM_US);sum+=b[i];s->current[i]=0;}
 while(sum<RT_STATUS_BUCKET_TICKS){unsigned k=0;for(unsigned i=1;i<RT_STATUS_N;i++)if(rem[i]>rem[k])k=i;
  b[k]++;rem[k]=0;sum++;
 }
 if(s->filled<RT_STATUS_BUCKETS)s->filled++;
 s->head=(s->head+1u)%RT_STATUS_BUCKETS;s->used=0;
}
static inline void rt_status_mark(RtStatus *s,uint32_t now,unsigned next){
 if(next>=RT_STATUS_N)return;
 if(!s->started){s->started=true;s->at=now;s->state=next;return;}
 uint32_t d=now-s->at;s->at=now;
 s->total[s->state]+=d;
 /* At most one ring traversal even after long cooperative pauses. */
 if(d>=RT_STATUS_BUCKET_US*(RT_STATUS_BUCKETS+1u)){
  memset(s->buckets,0,sizeof s->buckets);
  for(unsigned i=0;i<RT_STATUS_BUCKETS;i++)s->buckets[i][s->state]=RT_STATUS_BUCKET_TICKS;
  d=(uint32_t)(((uint64_t)d+s->used)%RT_STATUS_BUCKET_US);
  memset(s->current,0,sizeof s->current);s->used=0;s->head=0;s->filled=RT_STATUS_BUCKETS;
 }
 while(d){
  unsigned n=RT_STATUS_BUCKET_US-s->used;if(n>d)n=d;
  s->current[s->state]+=n;s->used+=n;d-=n;
  if(s->used==RT_STATUS_BUCKET_US)rt_status_roll(s);
 }
 s->state=next;
}
static inline uint64_t rt_status_times(const RtStatus*s,bool total,uint64_t t[RT_STATUS_N]){
 uint64_t n=0;
 for(unsigned i=0;i<RT_STATUS_N;i++){
  t[i]=total?s->total[i]:s->current[i];
  if(!total)for(unsigned j=0;j<s->filled;j++)t[i]+=(uint32_t)s->buckets[j][i]*RT_STATUS_QUANTUM_US;
  n+=t[i];
 }return n;
}
/* Integer percentages, largest remainder allocation, sum exactly 100. */
static inline void rt_status_percent(const uint64_t t[RT_STATUS_N],uint64_t n,uint8_t p[RT_STATUS_N]){
 uint64_t rem[RT_STATUS_N];unsigned sum=0;
 for(unsigned i=0;i<RT_STATUS_N;i++){p[i]=n?(uint8_t)(100*t[i]/n):0;rem[i]=n?100*t[i]%n:0;sum+=p[i];}
 while(n&&sum<100){unsigned k=0;for(unsigned i=1;i<RT_STATUS_N;i++)if(rem[i]>rem[k])k=i;
  p[k]++;rem[k]=0;sum++;
 }
}
#ifdef RT_AIS_MONO
/* Wall-clock CRC-valid reception rate. 19 complete 5s buckets plus the
 * current one: 95..100s after warm-up. No decoder-path work or float math. */
#define RT_AIS_RATE_BUCKET_MS 5000u
#define RT_AIS_RATE_BUCKETS 20u
typedef struct {
 uint32_t last,at,display_at,sum,value;
 uint16_t bin[RT_AIS_RATE_BUCKETS];
 uint8_t head,filled;
 bool started;
} RtAisRate;
_Static_assert(sizeof(RtAisRate)<=64u,"AIS rate SRAM budget");
static inline void rt_ais_rate_reset(RtAisRate*s){memset(s,0,sizeof *s);}
static inline uint32_t rt_ais_rate_update(RtAisRate*s,uint32_t now,uint32_t total){
 if(!s->started||total<s->last||now-s->at>=RT_AIS_RATE_BUCKETS*RT_AIS_RATE_BUCKET_MS){
  rt_ais_rate_reset(s);s->started=true;s->last=total;s->at=s->display_at=now;return 0;
 }
 while(now-s->at>=RT_AIS_RATE_BUCKET_MS){
  s->at+=RT_AIS_RATE_BUCKET_MS;
  if(++s->head==RT_AIS_RATE_BUCKETS)s->head=0;
  s->sum-=s->bin[s->head];s->bin[s->head]=0;
  if(s->filled<RT_AIS_RATE_BUCKETS-1u)s->filled++;
 }
 uint32_t delta=total-s->last;s->last=total;
 unsigned room=UINT16_MAX-s->bin[s->head];if(delta>room)delta=room;
 s->bin[s->head]+=(uint16_t)delta;s->sum+=delta;
 if(now-s->display_at>=1000u){
  unsigned seconds=(s->filled*RT_AIS_RATE_BUCKET_MS+now-s->at)/1000u;
  if(!seconds)seconds=1u;
  s->value=(s->sum*100u+seconds/2u)/seconds;
  if(s->value>99900u)s->value=99900u;
  s->display_at=now;
 }
 return s->value;
}
/* Three digits and at most one decimal point, including leading zero.
 * The precision changes at 10 and 100; rounding cannot overrun the field. */
static inline void rt_ais_rate_format(char b[5],uint32_t n){
 if(n<1000u){b[0]='0'+n/100u;b[1]='.';b[2]='0'+n/10u%10u;b[3]='0'+n%10u;b[4]=0;}
 else if(n<9995u){n=(n+5u)/10u;b[0]='0'+n/100u;b[1]='0'+n/10u%10u;b[2]='.';b[3]='0'+n%10u;b[4]=0;}
 else{n=n>=99900u?999u:(n+50u)/100u;b[0]='0'+n/100u;b[1]='0'+n/10u%10u;b[2]='0'+n%10u;b[3]=0;}
}
#endif
/* Decimal NMEA field, bounded, to hundredths; rejects empty/negative. */
static inline bool rt_status_decimal(const char *p,size_t n,unsigned max,uint16_t *out){
 if(!n||p[0]<'0'||p[0]>'9')return false;
 unsigned v=0,f=0,k=0;size_t i=0;
 for(;i<n&&p[i]>='0'&&p[i]<='9';i++){v=v*10u+(unsigned)(p[i]-'0');if(v>max/100u)return false;}
 if(i<n&&p[i]=='.'){i++;if(i==n)return false;for(;i<n&&p[i]>='0'&&p[i]<='9';i++){if(k<2){f=f*10u+(unsigned)(p[i]-'0');k++;}}}
 if(i!=n)return false;
 while(k<2){f*=10u;k++;}
 v=v*100u+f;if(v>max)return false;*out=(uint16_t)v;return true;
}
/* Only called on checksum-verified sentences. GGA: quality, satellites,
 * HDOP. GST: latitude/longitude one-sigma errors in metres. */
static inline void rt_status_nmea(RtStatus*s,const char*p,size_t n,uint32_t now){
 if(n<8||p[0]!='$'||p[6]!=',')return;
 bool gga=!memcmp(p+3,"GGA",3),gst=!memcmp(p+3,"GST",3);if(!gga&&!gst)return;
 const char *f[9]={0};size_t len[9]={0};unsigned j=1;size_t start=7;
 for(size_t i=7;i<n&&j<9;i++)if(p[i]==','||p[i]=='*'){f[j]=p+start;len[j++]=i-start;start=i+1;if(p[i]=='*')break;}
 uint16_t a,b,c;
 if(gga){s->gga_ok=j>8&&rt_status_decimal(f[6],len[6],800,&a)&&a>=100&&a%100==0&&
  rt_status_decimal(f[7],len[7],9900,&b)&&b%100==0&&rt_status_decimal(f[8],len[8],9999,&c);
  if(s->gga_ok){s->sats=(uint8_t)(b/100);s->hdop100=c;s->gps_at=now;}
 }else{s->gst_ok=j>7&&rt_status_decimal(f[6],len[6],65535,&a)&&rt_status_decimal(f[7],len[7],65535,&b);
  if(s->gst_ok){s->lat_sd_cm=a;s->lon_sd_cm=b;s->gst_at=now;}}
}
#endif
