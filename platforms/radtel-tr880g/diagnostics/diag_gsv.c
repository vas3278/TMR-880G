#include "diag_gsv.h"
#include <string.h>
typedef struct {const char *p;size_t n;} field;
static int number(field f,unsigned *v){
 if(!f.n||f.n>3)return 0;
 *v=0;for(size_t i=0;i<f.n;i++){if(f.p[i]<'0'||f.p[i]>'9')return 0;*v=*v*10u+(unsigned)(f.p[i]-'0');}return 1;
}
/* Feed only checksum-validated NMEA sentences; signal ID optional NMEA 4.11. */
int diag_gsv_feed(diag_gsv *d,const char *s,size_t n,uint32_t ms){
 if(n<7||s[0]!='$'||memcmp(s+3,"GSV,",4))return 0;
 field f[24];unsigned nf=0;size_t start=7;
 for(size_t i=7;i<n;i++)if(s[i]==','||s[i]=='*'){
  if(nf==24)goto bad;
  f[nf++]=(field){s+start,i-start};start=i+1;
  if(s[i]=='*')break;
 }
 unsigned total,index,sats,signal=255;
 if(nf<3||!number(f[0],&total)||!number(f[1],&index)||!number(f[2],&sats)||!total||total>99||!index||index>total)goto bad;
 unsigned rem=nf-3;
 if(rem%4==1){if(f[nf-1].n&&(!number(f[nf-1],&signal)||signal>254))goto bad;rem--;}
 if(rem%4||rem>16)goto bad;
 diag_gsv_group *g=0;
 for(unsigned i=0;i<GSV_GROUPS;i++)if(d->groups[i].used&&d->groups[i].talker[0]==s[1]&&d->groups[i].talker[1]==s[2]&&d->groups[i].signal==signal){g=&d->groups[i];break;}
 if(!g)for(unsigned i=0;i<GSV_GROUPS;i++)if(!d->groups[i].used){g=&d->groups[i];g->used=1;g->talker[0]=s[1];g->talker[1]=s[2];g->signal=(uint8_t)signal;break;}
 if(!g){d->overflow++;return -1;}
 if(index==1){if(g->next)g->incomplete++;g->total=(uint8_t)total;g->next=1;}
 if(g->next!=index||g->total!=total){g->incomplete++;g->next=0;return -1;}
 if(index==total){
  if(g->cycles){uint32_t dt=ms-g->last_ms;if(g->cycles==1||dt<g->min_ms)g->min_ms=dt;if(dt>g->max_ms)g->max_ms=dt;g->sum_ms+=dt;}
  g->cycles++;g->last_ms=ms;g->next=0;return 2;
 }
 g->next++;return 1;
bad:d->malformed++;return -1;
}
