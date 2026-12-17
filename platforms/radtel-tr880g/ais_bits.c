#include "ais_bits.h"
int rt_ais_symbol(RtAisBits*s,bool level,uint32_t now,RtAisMessage*m){
 if(!s->have_prev){s->prev=level;s->have_prev=true;return 0;}
 unsigned bit=s->prev==(unsigned)level;s->prev=level;s->shift=(uint8_t)((s->shift<<1)|bit);
 if(s->in_frame){
  if(s->n>=sizeof s->raw*8){s->in_frame=false;s->n=0;}
  else {unsigned k=s->n++;if(!(k%8))s->raw[k/8]=0;s->raw[k/8]|=(uint8_t)(bit<<(k%8));}
 }
 if(s->shift!=0x7e)return 0;
 int r=0;
 if(s->in_frame&&s->n>8){
  uint8_t buf[128]={0};unsigned n=0,ones=0;bool valid=true;
  for(unsigned i=0;i<s->n-8;i++){unsigned b=(s->raw[i/8]>>(i%8))&1u;
   if(ones==5){if(b){valid=false;break;}ones=0;continue;}
   ones=b?ones+1:0;if(n>=sizeof buf*8){valid=false;break;}
   buf[n/8]|=(uint8_t)(b<<(n%8));n++;
  }
  r=valid&&ones!=5&&!(n%8)?rt_ais_frame(buf,n/8,now,m):-1;
 }
 s->in_frame=true;s->n=0;return r;
}
