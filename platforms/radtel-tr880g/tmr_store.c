#include "tmr_store.h"
#include "../../triple/cal_store.h"
#include "../../triple/user_store.h"
#define NV_MAGIC 0x31564e54u /* TNV1 */
_Static_assert(RT_NV_MAX<=RT_NV_PAGE,"complete user table must fit a page");
_Static_assert(RT_NV_BYTES%RT_NV_PAGE==0&&RT_NV_BYTES>=2*RT_NV_PAGE,"journal geometry");
static unsigned aligned(unsigned v){return (v+15u)&~15u;}
static unsigned record_size(unsigned count){return RT_NV_FIXED+24u*count;}
static int read_word(RtNv *n,unsigned off,uint32_t *v){
 if(off>RT_NV_BYTES-4u||(off&3u))return -1;
 return n->io.read(n->io.ctx,off,v);
}
/* CRC of a message concatenated with its own CRC has a fixed residue.
 * Do not use the inner CRC bytes as part of the dirty fingerprint;
 * they are independently validated by the V4 codecs. */
static uint32_t payload_crc(uint32_t c,const uint8_t *b,unsigned len){
 c=tr_user_crc_add(c,b+16,60);c=tr_user_crc_add(c,b+80,60);
 return tr_user_crc_add(c,b+RT_NV_FIXED,len-RT_NV_FIXED);
}
static uint32_t record_crc(const uint8_t *b,unsigned len){
 return ~payload_crc(tr_user_crc_add(~0u,b+4,8),b,len);
}
static uint32_t payload_hash(const uint8_t *b,unsigned len){
 return ~payload_crc(tr_user_crc_add(~0u,b+8,4),b,len);
}
static bool decode(const uint8_t *b,TrState *s){
 if(!tr_store_decode(b+16,s)||!tr_cal_state_decode(b+80,s))return false;
 const uint8_t *a=b+80;
 /* Reserved byte 59: tag and value, zero in old journal records. */
 s->rx_dac_gain=(a[59]&0xf0u)==0xa0u?a[59]&15u:TR_RX_DAC_DEFAULT;
 s->ais=tr_ais_defaults();
 if(a[26]==0xa2u){
  if(a[27]>1u)return false;
  s->ais.wide=a[27];
  if(a[53]==0x53u){if(a[52]>9u)return false;s->ais.sql=a[52];}
  if(a[58]==0x47u){if(a[57]>TR_AIS_GAIN_24)return false;s->ais.gain=a[57];}
  if(a[56]==0xacu){if(a[54]>TR_AIS_RX_SMART||a[55]>TR_AIS_RANGE_AUTO)return false;s->ais.rx_mode=(uint8_t)tr_ais_rx_normalize(a[54]);s->ais.range=a[55];}
  for(unsigned j=0;j<2;j++){
   const uint8_t *p=a+28+12*j;TrAisBandSettings *b=&s->ais.band[j];
   if(p[0]>127u||p[1]>1u)return false;
   b->noise_limit=p[0];b->filter=p[1];
   for(unsigned i=0;i<5;i++){unsigned x=tr_store_get(p+2+2*i,2);int v=(int)x-1000;if(v< -1000||v>1000)return false;b->tap[i]=(int16_t)v;}
   if(b->filter&&!tr_ais_filter_valid(b))return false;
  }
 }
 unsigned count=(unsigned)tr_store_get(b+8,4);
 s->user_count=(uint8_t)count;
 memset(s->users,0,sizeof s->users);
 for(unsigned i=0;i<count;i++)if(!tr_user_decode(b+RT_NV_FIXED+24u*i,&s->users[i]))return false;
 for(unsigned i=0;i<TR_COUNT;i++){
  TrSlot *v=&s->slot[i];
  if(v->user_index==255u)continue;
  if(v->user_index>=count)return false;
  bool enabled=v->rx_enabled;uint8_t sql=v->sql;
  if(!tr_user_select(s,i,v->user_index))return false;
  v->rx_enabled=enabled;v->sql=sql;
 }
 return true;
}
bool rt_nv_snapshot(RtNv *n,const TrState *s){
 if(n->writing||s->user_count>TR_USER_MAX)return false;
 n->length=(uint16_t)record_size(s->user_count);
 memset(n->bytes,0,RT_NV_HEADER);tr_store_put(n->bytes+8,4,s->user_count);
 tr_store_encode(n->bytes+16,s,0);tr_cal_state_encode(n->bytes+80,s,0);
 uint8_t *a=n->bytes+80;a[26]=0xa2u;a[27]=s->ais.wide;
 for(unsigned j=0;j<2;j++){
  uint8_t *p=a+28+12*j;const TrAisBandSettings *b=&s->ais.band[j];
  p[0]=b->noise_limit;p[1]=b->filter;
  for(unsigned i=0;i<5;i++)tr_store_put(p+2+2*i,2,(unsigned)(b->tap[i]+1000));
 }
 a[52]=s->ais.sql<=9u?s->ais.sql:TR_AIS_SQL_DEFAULT;a[53]=0x53u;
 a[54]=(uint8_t)tr_ais_rx_normalize(s->ais.rx_mode);
 a[55]=s->ais.range<=TR_AIS_RANGE_AUTO?s->ais.range:TR_AIS_RANGE_AUTO;a[56]=0xacu;
 a[57]=s->ais.gain<=TR_AIS_GAIN_24?s->ais.gain:TR_AIS_GAIN_DEFAULT;a[58]=0x47u;
 a[59]=(uint8_t)(0xa0u|(s->rx_dac_gain<=TR_RX_DAC_MAX?s->rx_dac_gain:TR_RX_DAC_DEFAULT));
 tr_store_put(a+60,4,tr_store_crc(a));
 for(unsigned i=0;i<s->user_count;i++){
  TrUserChannel check;uint8_t *b=n->bytes+RT_NV_FIXED+24u*i;
  tr_user_encode(b,&s->users[i]);if(!tr_user_decode(b,&check))return false;
 }
 n->hash=payload_hash(n->bytes,n->length);return true;
}
/* Headers are 16-aligned; scan even after a torn header or payload.
 * Only CRC-checked, semantically decodable candidates can replace defaults. */
bool rt_nv_open(RtNv *n,RtNvIO io,TrState *s){
 memset(n,0,sizeof *n);n->io=io;
 if(!io.read||!io.program||!io.erase)return false;
 for(unsigned off=0;off<RT_NV_BYTES;off+=16u){
  uint32_t magic,seq,count,crc;
  if(read_word(n,off,&magic))return false;
  if(magic!=NV_MAGIC)continue;
  if(read_word(n,off+4,&seq)||read_word(n,off+8,&count)||read_word(n,off+12,&crc))return false;
  if(count>TR_USER_MAX||(n->have&&(int32_t)(seq-n->seq)<=0))continue;
  unsigned len=record_size(count);
  if(off%RT_NV_PAGE+len>RT_NV_PAGE)continue;
  tr_store_put(n->bytes,4,magic);tr_store_put(n->bytes+4,4,seq);
  tr_store_put(n->bytes+8,4,count);tr_store_put(n->bytes+12,4,crc);
  for(unsigned i=16;i<len;i+=4){uint32_t v;if(read_word(n,off+i,&v))return false;tr_store_put(n->bytes+i,4,v);}
  if(record_crc(n->bytes,len)!=crc)continue;
  /* Stack only during boot, never at the RF hot path. */
  TrState candidate=*s;
  if(!decode(n->bytes,&candidate))continue;
  *s=candidate;n->active=off;n->seq=seq;n->have=true;
 }
 if(!rt_nv_snapshot(n,s))return false;
 n->saved_hash=n->hash;return true;
}
/* End after the highest programmed word; never reuse an interrupted record. */
static int page_tail(RtNv *n,unsigned base,unsigned *tail){
 for(unsigned end=RT_NV_PAGE;end;end-=4u){
  uint32_t v;if(read_word(n,base+end-4u,&v))return -1;
  if(v!=UINT32_MAX){*tail=aligned(end);return 0;}
 }
 *tail=0;return 0;
}
static int failure(RtNv *n){n->writing=false;n->failed=true;return -1;}
int rt_nv_begin(RtNv *n,bool force){
 if(n->writing||n->failed||n->length<RT_NV_FIXED||n->length>RT_NV_MAX)return -1;
 if(n->hash==n->saved_hash&&(!force||n->have))return 1;
 unsigned base=0,tail=0;n->erase_pending=false;
 if(n->have){
  base=n->active/RT_NV_PAGE*RT_NV_PAGE;
  if(page_tail(n,base,&tail))return failure(n);
  if(tail+aligned(n->length)>RT_NV_PAGE){
   base=(base+RT_NV_PAGE)%RT_NV_BYTES;
   if(page_tail(n,base,&tail))return failure(n);
   n->erase_pending=tail!=0;tail=0;
  }
 }else{
  /* Never erase a nonblank, unidentified page on first initialization. */
  for(;base<RT_NV_BYTES;base+=RT_NV_PAGE){
   if(page_tail(n,base,&tail))return failure(n);
   if(!tail)break;
  }
  if(base==RT_NV_BYTES)return failure(n);
 }
 n->destination=base+tail;
 tr_store_put(n->bytes,4,NV_MAGIC);tr_store_put(n->bytes+4,4,n->seq+1u);
 tr_store_put(n->bytes+12,4,record_crc(n->bytes,n->length));
 n->cursor=4;n->writing=true;return 0;
}
static int program(RtNv *n,unsigned index){
 uint32_t old,v=tr_store_get(n->bytes+index,4),off=n->destination+index;
 if(read_word(n,off,&old)||old!=UINT32_MAX)return -1;
 if(v!=UINT32_MAX&&n->io.program(n->io.ctx,off,v))return -1;
 if(read_word(n,off,&old)||old!=v)return -1;
 return 0;
}
int rt_nv_step(RtNv *n){
 if(!n->writing)return -1;
 if(n->erase_pending){
  if(n->io.erase(n->io.ctx,n->destination))return failure(n);
  unsigned tail;if(page_tail(n,n->destination,&tail)||tail)return failure(n);
  n->erase_pending=false;return 0;
 }
 if(n->cursor<n->length){
  if(program(n,n->cursor))return failure(n);
  n->cursor+=4;return 0;
 }
 /* All payload words already read back. Commit tag is the final write. */
 if(program(n,0))return failure(n);
 for(unsigned i=0;i<n->length;i+=4){
  uint32_t v;if(read_word(n,n->destination+i,&v)||v!=tr_store_get(n->bytes+i,4))return failure(n);
 }
 n->seq++;n->active=n->destination;n->saved_hash=n->hash;
 n->have=true;n->writing=false;return 1;
}

