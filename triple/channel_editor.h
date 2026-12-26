#ifndef TR_CHANNEL_EDITOR_H
#define TR_CHANNEL_EDITOR_H
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
/* The on-flash name field remains eight bytes. A platform may use fewer
 * editable characters without changing the user-record ABI. */
#ifndef TR_USER_NAME_MAX
#define TR_USER_NAME_MAX 8u
#endif
_Static_assert(TR_USER_NAME_MAX>=1u&&TR_USER_NAME_MAX<=8u,"channel name width");
static inline void tr_user_name_limit(char name[9]){
 memset(name+TR_USER_NAME_MAX,0,9u-TR_USER_NAME_MAX);
}
typedef struct { char name[9]; uint32_t rx_hz,tx_hz; uint8_t mod,rx_type,tx_type,rx_code,tx_code,roger; } TrUserChannel;
typedef struct { TrUserChannel draft; uint8_t item,stage,pos,symbol; char field[9]; bool creating,tx_edited; uint8_t value,type,code; } TrChannelEditor;
static inline void tr_ce_begin(TrChannelEditor *e,uint32_t hz,uint8_t mod){
 memset(e,0,sizeof *e);memcpy(e->draft.name,"CH001",6);tr_user_name_limit(e->draft.name);e->draft.rx_hz=e->draft.tx_hz=hz;e->draft.mod=mod;e->creating=true;
}
static inline uint32_t tr_ce_frequency(const TrChannelEditor *e,bool live){
 uint32_t n=0;for(unsigned i=0;i<8;i++)n=n*10+(unsigned)((live&&e->stage==2&&i==e->pos?e->symbol:e->field[i])-'0');return n*10;
}
static inline int32_t tr_ce_shift(const TrChannelEditor *e){
 uint32_t tx=e->item==2&&e->stage?tr_ce_frequency(e,true):e->draft.tx_hz;return (int32_t)((int64_t)tx-e->draft.rx_hz);
}
static inline unsigned tr_ce_width(const TrChannelEditor *e){return e->item==0?TR_USER_NAME_MAX:8u;}
static inline void tr_ce_open(TrChannelEditor *e){
 e->stage=1;e->pos=0;
 if(e->item==3)e->value=e->draft.mod;
 if(e->item==4||e->item==5){e->type=e->item==4?e->draft.rx_type:e->draft.tx_type;e->code=e->item==4?e->draft.rx_code:e->draft.tx_code;}
 if(e->item==6)e->value=e->draft.roger;
 if(e->item==7)e->value=1;
 if(e->item==0){memset(e->field,0,9);memset(e->field,' ',TR_USER_NAME_MAX);for(unsigned i=0;i<TR_USER_NAME_MAX&&e->draft.name[i];i++)e->field[i]=e->draft.name[i];}
 else if(e->item<=2){uint32_t n=(e->item==1?e->draft.rx_hz:e->draft.tx_hz)/10;for(int i=7;i>=0;i--){e->field[i]='0'+n%10;n/=10;}}
 e->field[8]=0;
}
static inline void tr_ce_digit(TrChannelEditor *e,unsigned n){
 if(e->item>2||n>9)return;
 if(!e->stage)tr_ce_open(e);
 unsigned width=tr_ce_width(e);if(e->pos>=width)e->pos=(uint8_t)(width-1u);
 e->field[e->pos]='0'+n;if(e->pos+1u<width)e->pos++;e->stage=1;
}
static inline void tr_ce_arrow(TrChannelEditor *e,int d){
 if(!e->stage){e->item=(e->item+8-d)%8;return;}
 if(e->item>2){
 if(e->item==4||e->item==5){if(e->stage==1){e->type=(e->type+4+d)%4;e->code=0;}else{unsigned n=e->type==1?50:104;e->code=(e->code+n+d)%n;}}
 else{unsigned n=e->item==7?2:3;e->value=(e->value+n+d)%n;}return;
 }
 if(e->stage==1){unsigned width=tr_ce_width(e);e->pos=(uint8_t)((e->pos+width-d)%width);return;}
 const char *a=e->item==0?" ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-":"0123456789";
 unsigned n=strlen(a),i=0;while(i+1<n&&a[i]!=e->symbol)i++;
 e->symbol=a[(i+n+d)%n];
}
static inline void tr_ce_commit(TrChannelEditor *e){
 if(e->item==0){if(e->stage==2&&e->pos<TR_USER_NAME_MAX)e->field[e->pos]=e->symbol;
  memcpy(e->draft.name,e->field,TR_USER_NAME_MAX);tr_user_name_limit(e->draft.name);
  for(int i=(int)TR_USER_NAME_MAX-1;i>=0&&e->draft.name[i]==' ';i--)e->draft.name[i]=0;}
 else if(e->item<=2){uint32_t n=tr_ce_frequency(e,true);if(e->item==1){if(e->creating&&!e->tx_edited)e->draft.tx_hz=n;e->draft.rx_hz=n;}else{e->draft.tx_hz=n;e->tx_edited=true;}}
 e->stage=0;
}
static inline void tr_ce_m(TrChannelEditor *e){
 if(!e->stage){tr_ce_open(e);return;}
 if(e->item>2){
 if(e->item==3)e->draft.mod=e->value;
 else if(e->item==6)e->draft.roger=e->value;
 else if(e->item==4||e->item==5){
 if(e->stage==1&&e->type){e->stage=2;return;}
 if(e->item==4){e->draft.rx_type=e->type;e->draft.rx_code=e->code;}
 else{e->draft.tx_type=e->type;e->draft.tx_code=e->code;}
 }
 e->stage=0;return;
 }
 if(e->item!=0){tr_ce_commit(e);return;}
 if(e->pos>=TR_USER_NAME_MAX)e->pos=(uint8_t)(TR_USER_NAME_MAX-1u);
 if(e->stage==1){e->symbol=e->field[e->pos];e->stage=2;}
 else{e->field[e->pos]=e->symbol;if(e->pos+1u<TR_USER_NAME_MAX)e->pos++;e->stage=1;}
}
static inline void tr_ce_exit(TrChannelEditor *e){e->stage=0;}
#endif

