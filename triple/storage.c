#include "storage.h"
#include "user_store.h"
/* Reserved legacy user-channel records 0..7; never calibration.
 * Explicit save only: long EXIT while outside menu/edit. */
static uint32_t user_addr(const TrStorage *st,unsigned bank){return st->user_addr[bank];}
bool tr_storage_user_check(TrStorage *st,unsigned bank,uint8_t h[32]){
 uint32_t a=user_addr(st,bank);uint8_t b[24];TrUserChannel ch;
 st->read(st->ctx,a,h,32);
 if(tr_store_get(h,4)!=0x37525355u||h[8]>TR_USER_MAX)return false;
 uint32_t crc=tr_user_crc_add(~0u,h+4,24);
 for(unsigned i=0;i<h[8];i++){st->read(st->ctx,a+32+i*24,b,24);if(!tr_user_decode(b,&ch))return false;crc=tr_user_crc_add(crc,b,24);}
 return ~crc==tr_store_get(h+28,4);
}
void tr_storage_user_load(TrStorage *st,TrState *s){
 uint8_t a[32],b[32],rec[24];bool va=tr_storage_user_check(st,0,a),vb=tr_storage_user_check(st,1,b);
 if(!va&&!vb)return;
 st->user_bank=vb&&(!va||(int32_t)(tr_store_get(b+4,4)-tr_store_get(a+4,4))>0);
 const uint8_t *h=st->user_bank?b:a;st->user_seq=tr_store_get(h+4,4);(*s).user_count=h[8];
 for(unsigned i=0;i<h[8];i++){st->read(st->ctx,user_addr(st,st->user_bank)+32+i*24,rec,24);tr_user_decode(rec,&(*s).users[i]);}
 /* V4 stores the current selection in settings, independently of the user table. */
 for(unsigned i=0;i<TR_COUNT;i++){unsigned idx=st->settings_v4?s->slot[i].user_index:h[9+i];if(idx<s->user_count){bool enabled=s->slot[i].rx_enabled;uint8_t sql=s->slot[i].sql;tr_user_select(s,i,idx);s->slot[i].rx_enabled=enabled;s->slot[i].sql=sql;}}
}
bool tr_storage_user_save(TrStorage *st,TrState *s){
 unsigned bank=st->user_bank^1u;uint32_t a=user_addr(st,bank);uint8_t h[32]={0},b[24],check[32];
 tr_store_put(h,4,0x37525355u);tr_store_put(h+4,4,st->user_seq+1);h[8]=(*s).user_count;
 for(unsigned i=0;i<TR_COUNT;i++)h[9+i]=(*s).slot[i].mode==TR_MEMORY?(*s).slot[i].user_index:255;
 uint32_t crc=tr_user_crc_add(~0u,h+4,24);
 uint8_t invalid[8]={0};st->write8(st->ctx,a,invalid);
 for(unsigned i=0;i<h[8];i++){tr_user_encode(b,&(*s).users[i]);crc=tr_user_crc_add(crc,b,24);for(unsigned j=0;j<24;j+=8)st->write8(st->ctx,a+32+i*24+j,b+j);}
 tr_store_put(h+28,4,~crc);for(unsigned j=8;j<32;j+=8)st->write8(st->ctx,a+j,h+j);st->write8(st->ctx,a,h);
 if(!tr_storage_user_check(st,bank,check)||memcmp(h,check,32))return false;
 st->user_bank=bank;st->user_seq++;return true;
}
void tr_storage_store_load(TrStorage *st,TrState *s){
 uint8_t a[64],b[64];
 st->read(st->ctx,st->rx_addr[0],a,64);st->read(st->ctx,st->rx_addr[1],b,64);
 bool va=tr_store_decode(a,&(*s));
 if(va){st->store_seq=tr_store_get(a+4,4);st->store_bank=0;st->settings_v4=tr_store_get(a,4)==0x34585254u;}
 if((!va||(int32_t)(tr_store_get(b+4,4)-st->store_seq)>0)&&tr_store_decode(b,&(*s))){st->store_seq=tr_store_get(b+4,4);st->store_bank=1;st->settings_v4=tr_store_get(b,4)==0x34585254u;}
}
bool tr_storage_store_save(TrStorage *st,TrState *s){
 uint8_t b[64],check[64];unsigned bank=st->store_bank^1u;uint32_t addr=bank?st->rx_addr[1]:st->rx_addr[0];
 tr_store_encode(b,&(*s),st->store_seq+1u);
 for(unsigned i=0;i<64;i+=8)st->write8(st->ctx,addr+i,b+i);
 st->read(st->ctx,addr,check,64);
 if(memcmp(b,check,64))return false;
 st->store_bank=bank;st->store_seq++;st->settings_v4=true;return true;
}
