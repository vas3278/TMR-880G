#include "ais_bits.h"
int rt_ais_symbol_observed(RtAisBits*s,bool level,uint32_t now,RtAisMessage*m,RtAisBitStats*t){
 if(!s->have_prev){s->prev=level;s->have_prev=true;return 0;}
 unsigned bit=s->prev==(unsigned)level;s->prev=level;s->shift=(uint8_t)((s->shift<<1)|bit);
 s->history=(uint16_t)((s->history<<1)|bit);if(s->history_n<16u)s->history_n++;
 if(s->in_frame){
  if(s->n>=sizeof s->raw*8){s->in_frame=false;s->n=0;if(t)t->overflow++;}
  else {unsigned k=s->n++;if(!(k%8))s->raw[k/8]=0;s->raw[k/8]|=(uint8_t)(bit<<(k%8));}
 }
 if(s->shift!=0x7e)return 0;
 if(t)t->flags++;
 int r=0;
 if(s->in_frame&&s->n>8){
  if(t)t->closed++;
  uint8_t buf[128]={0};unsigned n=0,ones=0;bool valid=true;
  for(unsigned i=0;i<s->n-8;i++){unsigned b=(s->raw[i/8]>>(i%8))&1u;
   if(ones==5){if(b){valid=false;break;}ones=0;continue;}
   ones=b?ones+1:0;if(n>=sizeof buf*8){valid=false;break;}
   buf[n/8]|=(uint8_t)(b<<(n%8));n++;
  }
  if(!valid||ones==5||n%8||n<56){if(t)t->format_bad++;r=-1;}
  else if(!rt_ais_fcs_ok(buf,n/8)){if(t)t->fcs_bad++;r=-1;}
  else {if(t)t->fcs_ok++;r=rt_ais_decode(buf,n-16,now,m);if(t&&r<=0)t->payload_bad++;}

 }
 s->in_frame=true;s->n=0;return r;
}

int rt_ais_symbol(RtAisBits*s,bool level,uint32_t now,RtAisMessage*m){return rt_ais_symbol_observed(s,level,now,m,0);}
