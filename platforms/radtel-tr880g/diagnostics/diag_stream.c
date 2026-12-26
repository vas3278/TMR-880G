#include "diag_stream.h"
#include <string.h>
static int epoch(const char *s,size_t n,uint32_t *out){
 if(n<14 || s[6]!=',' || (memcmp(s+3,"RMC",3)&&memcmp(s+3,"GGA",3)))return 0;
 unsigned v[6];for(unsigned i=0;i<6;i++){char c=s[7+i];if(c<'0'||c>'9')return 0;v[i]=(unsigned)(c-'0');}
 unsigned hh=v[0]*10+v[1],mm=v[2]*10+v[3],ss=v[4]*10+v[5];
 if(hh>=24||mm>=60||ss>=60)return 0;
 unsigned frac=0,scale=100;size_t i=13;
 if(s[i]=='.'){i++;if(i>=n||s[i]<'0'||s[i]>'9')return 0;while(i<n&&s[i]>='0'&&s[i]<='9'){frac+=(unsigned)(s[i++]-'0')*scale;scale/=10;}}
 if(i>=n||s[i]!=',')return 0;
 *out=((hh*60+mm)*60+ss)*1000+frac;return 1;
}
void diag_stream_byte(diag_stream *d,uint8_t c,uint32_t ms,diag_sentence_fn fn,void *ctx){
 d->bytes++;
 if(c=='$'){if(d->active)d->resync++;d->active=1;d->len=0;d->line[d->len++]=(char)c;return;}
 if(!d->active)return;
 if(c=='\r'||c=='\n'){
  int ok=diag_nmea(&d->gps,d->line,d->len,ms);
  uint32_t utc;
  if(ok>=0&&epoch(d->line,d->len,&utc)&&(!d->utc_valid||d->utc_ms!=utc)){
   if(d->utc_valid){uint32_t dt=ms-d->epoch_last_ms;if(d->epoch_count==1||dt<d->epoch_min_ms)d->epoch_min_ms=dt;if(dt>d->epoch_max_ms)d->epoch_max_ms=dt;d->epoch_total_ms+=dt;}
   d->utc_valid=1;d->utc_ms=utc;d->epoch_last_ms=ms;d->epoch_count++;
  }
  if(fn)fn(ctx,d->line,d->len,ms,ok);
  d->active=0;return;
 }
 if(d->len==DIAG_LINE_CAP){d->truncated++;d->active=0;return;}
 d->line[d->len++]=(char)c;
}
