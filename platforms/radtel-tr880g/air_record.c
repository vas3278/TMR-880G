#include "air_record.h"
#include <string.h>
static unsigned rows(unsigned n,unsigned step){return (n+step-1u)/step;}
static unsigned adc_bytes(unsigned n){return n*3u/2u;}
static void put16(uint8_t*p,uint16_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static void put32(uint8_t*p,uint32_t v){put16(p,(uint16_t)v);put16(p+2,(uint16_t)(v>>16));}
static unsigned get16(const uint8_t*p){return p[0]|((unsigned)p[1]<<8);}
unsigned rt_air_capacity(size_t bytes,unsigned step){
 if(!step)return 0;
 unsigned n=0;
 while(n+RT_AIR_BLOCK<=65408u&&adc_bytes(n+RT_AIR_BLOCK)+rows(n+RT_AIR_BLOCK,step)*RT_AIR_BK_BYTES<=bytes)n+=RT_AIR_BLOCK;
 return n;
}
void rt_air_begin(RtAirRecord*r,uint8_t*mem,size_t bytes,const TrAirSettings*s,uint16_t divider,const uint16_t regs[RT_AIR_REGS],uint32_t ms){
 if(!tr_air_valid(s)||divider!=(RT_AIR_TIMER_HZ+4800u*s->rate)/(9600u*s->rate)){r->state=AIR_ERROR;return;}
 r->rate=(uint16_t)((RT_AIR_TIMER_HZ+divider/2u)/divider);
 r->divider=divider;r->step=(r->rate+500u)/1000u;
 r->capacity=(uint16_t)rt_air_capacity(bytes,r->step);
 if(!r->capacity){r->state=AIR_ERROR;return;}
 r->rows=(uint16_t)rows(r->capacity,r->step);r->count=0;r->offset=0;r->ms=ms;r->seq++;
 r->batch=s->count;r->flags=0;r->last_row=UINT16_MAX;r->crc=0xffffu;
 memset(mem+adc_bytes(r->capacity),0xff,r->rows*RT_AIR_BK_BYTES);
 /* Magic is installed after in-place packing, including zero-length stops. */
 uint8_t*h=r->header;memset(h,0,RT_AIR_HEADER);
 put16(h+8,r->seq);put32(h+10,ms);put32(h+14,s->hz);
 put16(h+20,r->capacity);put16(h+22,r->batch);
 h[25]=s->mode;h[26]=s->rate;h[27]=s->settle;
 for(unsigned i=0;i<5;i++)put16(h+32+2*i,regs[i]);
 for(unsigned i=0;i<3;i++)put16(h+42+2*i,regs[9+i]);
 for(unsigned i=0;i<4;i++){
  if(regs[5+i]!=UINT16_MAX)h[28]|=4;
  put16(h+48+2*i,regs[5+i]);
 }
 r->state=AIR_CAPTURE;
}
bool rt_air_block(RtAirRecord*r,uint8_t*mem,const uint16_t*v){
 if(r->state!=AIR_CAPTURE||r->count+RT_AIR_BLOCK>r->capacity)return false;
 for(unsigned i=0;i<RT_AIR_BLOCK;i++)if(v[i]>4095u)return false;
 uint8_t*p=mem+adc_bytes(r->count);
 for(unsigned i=0;i<RT_AIR_BLOCK;i+=2){unsigned a=v[i],b=v[i+1];*p++=(uint8_t)a;*p++=(uint8_t)((a>>8)|(b<<4));*p++=(uint8_t)(b>>4);}
 r->count+=RT_AIR_BLOCK;return true;
}
void rt_air_reg(RtAirRecord*r,uint8_t*mem,unsigned row,unsigned index,uint32_t sample,uint16_t value){
 if(r->state!=AIR_CAPTURE||row>=r->rows||index>=4u||sample>=r->capacity||value==UINT16_MAX)return;
 uint8_t*p=mem+adc_bytes(r->capacity)+row*RT_AIR_BK_BYTES+index*4u;
 put16(p,(uint16_t)sample);put16(p+2,value);
}
void rt_air_seal(RtAirRecord*r,uint8_t flags){
 if(r->state!=AIR_CAPTURE)return;
 r->flags|=flags;r->offset=0;r->crc=0xffffu;r->state=AIR_EXPORT;
 put16(r->header+18,r->count);r->header[24]=r->flags;
}
static uint16_t crc_byte(uint16_t c,uint8_t x){c^=(uint16_t)x<<8;for(unsigned i=0;i<8;i++)c=(uint16_t)((c<<1)^((c&0x8000u)?0x1021u:0u));return c;}
/* AIRREC3: compact in place only after DMA has stopped. The size pass
 * guarantees no encoded prefix can overwrite unread ADC samples. */
static unsigned adc_group(const uint8_t *p,uint8_t *out){
 unsigned lo=4095,hi=0;
 for(unsigned i=0;i<48;i+=3){
  unsigned a=get16(p+i)&4095u,b=get16(p+i+1)>>4;
  if(a<lo)lo=a;
  if(b<lo)lo=b;
  if(a>hi)hi=a;
  if(b>hi)hi=b;
 }
 unsigned w=0;
 for(unsigned d=hi-lo;d;d>>=1)w++;
 if(w==12){
  if(out){put16(out,65535);memcpy(out+2,p,48);}
  return 50;
 }
 if(out){
  put16(out,lo|(w<<12));
  unsigned acc=0,bits=0,j=2;
  for(unsigned i=0;i<32;i++){
   unsigned x=(get16(p+i*3/2)>>(4*(i&1)))&4095;
   acc|=(x-lo)<<bits;bits+=w;
   while(bits>=8){out[j++]=(uint8_t)acc;acc>>=8;bits-=8;}
  }
 }
 return 2+4*w;
}
static void compact(RtAirRecord*r,uint8_t*mem){
 uint8_t *h=r->header,tmp[50];
 unsigned raw=adc_bytes(r->count),size=0,mode=0;
 for(unsigned i=0;i<raw;i+=48){
  size+=adc_group(mem+i,NULL);
  if(size>i+48){size=raw;break;}
 }
 if(size<raw){
  mode=1;size=0;
  for(unsigned i=0;i<raw;i+=48){
   unsigned n=adc_group(mem+i,tmp);
   memcpy(mem+size,tmp,n);size+=n;
  }
 }
 uint8_t *bk=mem+adc_bytes(r->capacity);
 unsigned nr=rows(r->count,r->step);
 bool relative=true;
 for(unsigned j=0;j<nr;j++)for(unsigned k=0;k<4;k++){
  uint8_t *p=bk+j*16+k*4;
  unsigned a=get16(p);
  if(a>=r->count)memset(p,255,4);
  else if(a-j*r->step>=255)relative=false;
 }
 if(relative){
  mode|=2;
  for(unsigned j=0;j<nr;j++)for(unsigned k=0;k<4;k++){
   const uint8_t *p=bk+j*16+k*4;
   unsigned a=get16(p),v=get16(p+2);
   if(a==65535)mem[size++]=255;
   else{mem[size++]=(uint8_t)(a-j*r->step);put16(mem+size,v);size+=2;}
  }
 }else{memmove(mem+size,bk,nr*16);size+=nr*16;}
 memcpy(h,"AIRREC3\n",8);h[28]|=(uint8_t)mode;
 put16(h+29,(uint16_t)size);h[31]=(uint8_t)(size>>16);
 unsigned len=h[28]&4?56:48;
 uint16_t crc=0xffff;
 for(unsigned i=0;i<len;i++)crc=crc_byte(crc,h[i]);
 put16(h+len,crc);
}
bool rt_air_drain(RtAirRecord*r,uint8_t*mem,RtAirWrite write,void*ctx){
 if(r->state!=AIR_EXPORT)return false;
 const uint8_t *h=r->header;
 if(!h[0])compact(r,mem);
 unsigned head=h[28]&4?58:50,body=get16(h+29)+((unsigned)h[31]<<16);
 unsigned payload=head+body,off=r->offset;
 uint8_t tail[2];put16(tail,r->crc);
 const uint8_t *src=off<head?h+off:off<payload?mem+(off-head):tail+(off-payload);
 unsigned n=(off<head?head:off<payload?payload:payload+2)-off;
 if(n>32)n=32;
 size_t sent=write(ctx,src,n);
 if(sent>n){r->state=AIR_ERROR;return false;}
 if(off<payload)for(unsigned i=0;i<sent;i++)r->crc=crc_byte(r->crc,src[i]);
 r->offset+=(unsigned)sent;
 if(r->offset!=payload+2)return false;
 r->sent++;r->state=(r->flags&(AIR_GAP|AIR_ADC_ERROR|AIR_TIMEOUT))?AIR_ERROR:r->stop||r->sent>=r->batch?AIR_DONE:AIR_WAIT;
 return true;
}
