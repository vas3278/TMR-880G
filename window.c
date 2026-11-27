#include "window.h"
#include <string.h>
void tr_window_begin(TrWindow *w,uint32_t hz,uint32_t now){memset(w,0,sizeof *w);w->hz=hz;w->start=w->end=now;w->voice_min=w->rssi_min=UINT16_MAX;}
bool tr_window_add(TrWindow *w,TrProbeSample s,uint32_t now,uint16_t *prev){
 if(!w->hz||w->count>=TR_WINDOW_MAX||now-w->start>100000u||(w->count&&now-w->end==0)||s.rssi>511||s.noise>127)return false;
 if(w->count)w->voice_delta+=s.voice>*prev?s.voice-*prev:*prev-s.voice;
 *prev=s.voice;w->end=now;w->count++;w->voice_sum+=s.voice;w->rssi_sum+=s.rssi;w->noise_sum+=s.noise;w->glitch_sum+=s.glitch;
 if(s.voice<w->voice_min)w->voice_min=s.voice;
 if(s.voice>w->voice_max)w->voice_max=s.voice;
 if(s.rssi<w->rssi_min)w->rssi_min=s.rssi;
 if(s.rssi>w->rssi_max)w->rssi_max=s.rssi;
 return true;
}
void tr_window_reset(TrWindowHistory *h,uint32_t hz){memset(h,0,sizeof *h);h->hz=hz;}
bool tr_window_push(TrWindowHistory *h,const TrWindow *w){if(!w->hz||!w->count||w->count>TR_WINDOW_MAX)return false;if(h->hz!=w->hz)tr_window_reset(h,w->hz);h->entries[h->next]=(TrStoredWindow){w->start,w->end,w->voice_sum,w->voice_delta,w->rssi_sum,w->voice_min,w->voice_max,w->rssi_min,w->rssi_max,w->noise_sum,w->glitch_sum,w->count};h->next=(h->next+1)%TR_WINDOW_DEPTH;if(h->count<TR_WINDOW_DEPTH)h->count++;return true;}
void tr_window_get(const TrWindowHistory *h,unsigned index,TrWindow *w){const TrStoredWindow *p=&h->entries[index];*w=(TrWindow){h->hz,p->start,p->end,p->voice_sum,p->voice_delta,p->rssi_sum,p->voice_min,p->voice_max,p->rssi_min,p->rssi_max,p->noise_sum,p->glitch_sum,p->count};}
unsigned tr_window_recent(const TrWindowHistory *h,uint32_t now,TrWindow out[TR_WINDOW_DEPTH]){(void)now;unsigned n=0;for(unsigned i=0;i<h->count;i++){unsigned j=(h->next+TR_WINDOW_DEPTH-h->count+i)%TR_WINDOW_DEPTH;tr_window_get(h,j,&out[n++]);}return n;}

/* Sum normalized window means; each completed window has equal weight. */
void tr_window_cum(const TrWindowHistory *h,const uint16_t gain[4],const int16_t offset[4],int32_t out[4]){
 memset(out,0,4*sizeof *out);
 for(unsigned i=0;i<h->count;i++){
  const TrStoredWindow *p=&h->entries[(h->next+TR_WINDOW_DEPTH-h->count+i)%TR_WINDOW_DEPTH];
  if(!p->count)continue;
  uint32_t sums[4]={p->rssi_sum,p->noise_sum,p->glitch_sum,p->voice_sum};
  for(unsigned j=0;j<4;j++)out[j]+=(int32_t)((uint64_t)sums[j]*gain[j]/(100u*p->count))+offset[j];
 }
}
