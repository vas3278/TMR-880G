#ifndef TR_CHANNEL_EDITOR_H
#define TR_CHANNEL_EDITOR_H
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
typedef struct { char name[9]; uint32_t rx_hz,tx_hz; uint8_t mod,rx_type,tx_type,rx_code,tx_code,roger; } TrUserChannel;
typedef struct { TrUserChannel draft; uint8_t item,stage,pos,symbol; char field[9]; bool creating,tx_edited; uint8_t value,type,code; } TrChannelEditor;
static inline void tr_ce_begin(TrChannelEditor *e,uint32_t hz,uint8_t mod){
 memset(e,0,sizeof *e);memcpy(e->draft.name,"CH001",6);e->draft.rx_hz=e->draft.tx_hz=hz;e->draft.mod=mod;e->creating=true;
}
static inline uint32_t tr_ce_frequency(const TrChannelEditor *e,bool live){
 uint32_t n=0;for(unsigned i=0;i<8;i++)n=n*10+(unsigned)((live&&e->stage==2&&i==e->pos?e->symbol:e->field[i])-'0');return n*10;
}
static inline int32_t tr_ce_shift(const TrChannelEditor *e){
 uint32_t tx=e->item==2&&e->stage?tr_ce_frequency(e,true):e->draft.tx_hz;return (int32_t)((int64_t)tx-e->draft.rx_hz);
}
static inline void tr_ce_open(TrChannelEditor *e){
 e->stage=1;e->pos=0;
 if(e->item==3)e->value=e->draft.mod;
 if(e->item==4||e->item==5){e->type=e->item==4?e->draft.rx_type:e->draft.tx_type;e->code=e->item==4?e->draft.rx_code:e->draft.tx_code;}
 if(e->item==6)e->value=e->draft.roger;
 if(e->item==7)e->value=1;
 if(e->item==0){memset(e->field,' ',8);for(unsigned i=0;i<8&&e->draft.name[i];i++)e->field[i]=e->draft.name[i];}
 else if(e->item<=2){uint32_t n=(e->item==1?e->draft.rx_hz:e->draft.tx_hz)/10;for(int i=7;i>=0;i--){e->field[i]='0'+n%10;n/=10;}}
 e->field[8]=0;
}
static inline void tr_ce_digit(TrChannelEditor *e,unsigned n){
 if(e->item>2||n>9)return;
 if(!e->stage)tr_ce_open(e);
 e->field[e->pos]='0'+n;if(e->pos<7)e->pos++;e->stage=1;
}
static inline void tr_ce_arrow(TrChannelEditor *e,int d){
 if(!e->stage){e->item=(e->item+8-d)%8;return;}
 if(e->item>2){
 if(e->item==4||e->item==5){if(e->stage==1){e->type=(e->type+4+d)%4;e->code=0;}else{unsigned n=e->type==1?50:104;e->code=(e->code+n+d)%n;}}
 else{unsigned n=e->item==7?2:3;e->value=(e->value+n+d)%n;}return;
 }
 if(e->stage==1){e->pos=(e->pos+8-d)%8;return;}
 const char *a=e->item==0?" ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-":"0123456789";
 unsigned n=strlen(a),i=0;while(i+1<n&&a[i]!=e->symbol)i++;
 e->symbol=a[(i+n+d)%n];
}
static inline void tr_ce_commit(TrChannelEditor *e){
 if(e->item==0){if(e->stage==2)e->field[e->pos]=e->symbol;memcpy(e->draft.name,e->field,9);for(int i=7;i>=0&&e->draft.name[i]==' ';i--)e->draft.name[i]=0;}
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
 if(e->stage==1){e->symbol=e->field[e->pos];e->stage=2;}
 else{e->field[e->pos]=e->symbol;if(e->pos<7)e->pos++;e->stage=1;}
}
static inline void tr_ce_exit(TrChannelEditor *e){e->stage=0;}
#endif
