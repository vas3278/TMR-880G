#include "ais_record.h"
#include <string.h>
static unsigned rows(unsigned n){return (n+RT_REC_STEP-1u)/RT_REC_STEP;}
static unsigned adc_bytes(unsigned n){return n*3u/2u;}
unsigned rt_rec_capacity(size_t bytes){
 unsigned n=0;
 while(n+RT_REC_BLOCK<=65504u&&adc_bytes(n+RT_REC_BLOCK)+rows(n+RT_REC_BLOCK)*RT_REC_BK_BYTES<=bytes)n+=RT_REC_BLOCK;
 return n;
}
void rt_rec_begin(RtPa5Record*r,uint8_t*mem,size_t bytes,uint32_t ms){
 r->capacity=(uint16_t)rt_rec_capacity(bytes);r->rows=(uint16_t)rows(r->capacity);
 r->count=r->slot=0;r->consumed=r->start=r->offset=0;r->slot_epoch=0xffffffffu;
 r->flags=0;r->crc=0xffffu;r->ms=ms;r->seq++;r->triggered=true;r->active=false;
 memset(mem+adc_bytes(r->capacity),0xff,r->rows*RT_REC_BK_BYTES);
 r->state=r->capacity?RT_REC_CAPTURE:RT_REC_ERROR;
}
void rt_rec_arm(RtPa5Record*r,uint8_t*mem,size_t bytes,uint32_t ms){
 rt_rec_begin(r,mem,bytes,ms);
 r->seq--;r->triggered=false;r->bg_ready=false;r->quiet=r->hit=0;
 r->state=r->capacity>=3u*RT_REC_PRE?RT_REC_SEARCH:RT_REC_ERROR;
}
static void bg_update(uint16_t*q,unsigned v){
 int32_t d=(int32_t)(v*16u)-*q;
 if(d>0)*q+=(uint16_t)((d+15)/16);
 else if(d<0)*q-=(uint16_t)((-d+15)/16);
}
bool rt_rec_event(RtPa5Record*r,uint32_t pos,uint16_t rr,uint16_t nn,uint16_t gg){
 if(rr==65535u||nn==65535u||gg==65535u)return false;
 unsigned rss=rr&511u,noise=nn&127u,glitch=gg&255u;
 /* Idle initialization rejects already-ongoing bursts. Conservative
    absolute quiet evidence only initializes; decisions use relative deltas. */
 if(!r->bg_ready){
  if(noise>=77u&&glitch>=120u){
   if(!r->quiet){r->bg_rssi_q4=rss*16u;r->bg_noise_q4=noise*16u;r->bg_glitch_q4=glitch*16u;}
   else{bg_update(&r->bg_rssi_q4,rss);bg_update(&r->bg_noise_q4,noise);bg_update(&r->bg_glitch_q4,glitch);}
   if(++r->quiet>=6u){r->bg_ready=true;r->quiet=0;}
  }else r->quiet=0;
  return false;
 }
 int dr=(int)rss-(int)(r->bg_rssi_q4/16u);
 int dn=(int)(r->bg_noise_q4/16u)-(int)noise;
 int dg=(int)(r->bg_glitch_q4/16u)-(int)glitch;
 /* Weak-signal diagnostic trigger: two independent changes, 2 ms.
    Extra noise captures are preferable to missing a usable burst. */
 bool evidence=(dr>=2&&dn>=2)||(dn>=3&&dg>=20)||(dr>=3&&dg>=24);
 if(evidence){r->quiet=0;if(r->hit<255u)r->hit++;if(r->hit>=2u)r->active=true;}
 else{r->hit=0;if(r->quiet<255u)r->quiet++;if(r->quiet>=5u)r->active=false;}
 if(r->triggered)return false;
 if(!evidence&&!r->active){bg_update(&r->bg_rssi_q4,rss);bg_update(&r->bg_noise_q4,noise);bg_update(&r->bg_glitch_q4,glitch);}
 if(!r->active||pos<RT_REC_PRE||r->consumed<RT_REC_PRE)return false;
 unsigned start=((pos-RT_REC_PRE)/RT_REC_PRE)*RT_REC_PRE;
 if(start>r->consumed||r->consumed-start>r->capacity)return false;
 r->start=start;r->count=(uint16_t)(r->consumed-start);r->seq++;r->triggered=true;
 r->ms+=(uint32_t)(((uint64_t)start*1000u)/47985u);
 r->state=RT_REC_CAPTURE;return true;
}
bool rt_rec_block(RtPa5Record*r,uint8_t*mem,const uint16_t*v){
 if(r->state!=RT_REC_CAPTURE&&r->state!=RT_REC_SEARCH)return false;
 if(r->triggered&&r->count+RT_REC_BLOCK>r->capacity)return false;
 for(unsigned i=0;i<RT_REC_BLOCK;i++)if(v[i]>4095u)return false;
 uint8_t*out=mem+adc_bytes(r->consumed%r->capacity);
 for(unsigned i=0;i<RT_REC_BLOCK;i+=2){unsigned a=v[i],b=v[i+1];*out++=(uint8_t)a;*out++=(uint8_t)((a>>8)|(b<<4));*out++=(uint8_t)(b>>4);}
 r->consumed+=RT_REC_BLOCK;
 if(r->triggered)r->count=(uint16_t)(r->consumed-r->start);
 else r->count=(uint16_t)(r->consumed<r->capacity?r->consumed:r->capacity);
 return true;
}
static void put(uint8_t*p,uint16_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
void rt_rec_slot(RtPa5Record*r,uint8_t*mem,uint32_t slot){
 if(r->slot_epoch==slot||!r->rows)return;
 uint32_t first=r->slot_epoch==0xffffffffu?0u:r->slot_epoch+1u;
 if(slot<first)return;
 if(slot-first>=r->rows)first=slot-r->rows+1u;
 for(uint32_t q=first;q<=slot;q++)
  memset(mem+adc_bytes(r->capacity)+(q%r->rows)*RT_REC_BK_BYTES,0xff,RT_REC_BK_BYTES);
 r->slot_epoch=slot;
}
void rt_rec_bk(RtPa5Record*r,uint8_t*mem,uint32_t slot,unsigned index,uint32_t sample,uint16_t value){
 if((r->state!=RT_REC_CAPTURE&&r->state!=RT_REC_SEARCH)||index>=4u||value==0xffffu)return;
 if(r->triggered&&sample>=r->start+r->capacity)return;
 unsigned span=r->rows*RT_REC_STEP;
 uint8_t*p=mem+adc_bytes(r->capacity)+(slot%r->rows)*RT_REC_BK_BYTES;
 rt_rec_slot(r,mem,slot);
 put(p+4u*index,(uint16_t)(sample%span));put(p+4u*index+2u,value);
}
void rt_rec_seal(RtPa5Record*r,uint8_t flags){r->flags|=flags;r->state=RT_REC_EXPORT;r->offset=0;r->crc=0xffffu;}
static uint8_t le(uint32_t v,unsigned n){return (uint8_t)(v>>(8u*n));}
static uint8_t byte(const RtPa5Record*r,const uint8_t*mem,unsigned i){
 static const uint8_t magic[8]={'A','I','S','R','E','C','1','\n'};
 if(i<8)return magic[i];
 if(i<12)return le(r->seq,i-8);
 if(i<16)return le(r->ms,i-12);
 if(i<18)return le(r->count,i-16);
 if(i<20)return le(47985u,i-18);
 if(i<22)return le(rows(r->count),i-20);
 if(i<24)return le(r->capacity,i-22);
 if(i==24)return r->flags;
 if(i==25)return r->channel;
 if(i==26)return r->profile;
 if(i==27)return r->wide;
 if(i<32)return (uint8_t[]){0x67,0x65,0x63,0x64}[i-28];
 i-=RT_REC_HEADER;
 if(i<adc_bytes(r->count))return mem[(adc_bytes(r->start%r->capacity)+i)%adc_bytes(r->capacity)];
 unsigned j=i-adc_bytes(r->count);
 unsigned row=(r->start/RT_REC_STEP+j/RT_REC_BK_BYTES)%r->rows;
 const uint8_t*p=mem+adc_bytes(r->capacity)+row*RT_REC_BK_BYTES+((j%RT_REC_BK_BYTES)/4u)*4u;
 unsigned sample=p[0]|((unsigned)p[1]<<8),span=r->rows*RT_REC_STEP;
 if(sample==65535u)return 0xffu;
 unsigned rel=(sample+span-(r->start%span))%span;
 if(rel>=r->count)return 0xffu;
 return j%4u<2u?le(rel,j%4u):p[j%4u];
}
static uint16_t crc_byte(uint16_t c,uint8_t x){c^=(uint16_t)x<<8;for(unsigned i=0;i<8;i++)c=(uint16_t)((c<<1)^((c&0x8000u)?0x1021u:0u));return c;}
bool rt_rec_drain(RtPa5Record*r,const uint8_t*mem,RtRecWrite write,void*ctx){
 if(r->state!=RT_REC_EXPORT)return false;
 unsigned payload=RT_REC_HEADER+adc_bytes(r->count)+rows(r->count)*RT_REC_BK_BYTES,total=payload+2u;
 unsigned n=r->offset<payload?payload-r->offset:total-r->offset;uint8_t b[32];if(n>sizeof b)n=sizeof b;
 for(unsigned i=0;i<n;i++)b[i]=r->offset<payload?byte(r,mem,r->offset+i):le(r->crc,r->offset+i-payload);
 size_t sent=write(ctx,b,n);if(sent>n){r->state=RT_REC_ERROR;return false;}
 if(r->offset<payload)for(unsigned i=0;i<sent;i++)r->crc=crc_byte(r->crc,b[i]);
 r->offset+=(unsigned)sent;
 if(r->offset!=total)return false;
 r->sent++;r->state=r->stop||r->sent>=RT_REC_BATCH?RT_REC_DONE:RT_REC_WAIT;return true;
}
