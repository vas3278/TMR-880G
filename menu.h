#ifndef TR_MENU_H
#define TR_MENU_H
#include <stdint.h>
#include "feature.h"
enum { TR_MENU_SQL=1, TR_MENU_TYPE, TR_MENU_STEP, TR_MENU_AUTO, TR_MENU_SYL,
 TR_MENU_TOT, TR_MENU_POWER, TR_MENU_CAL, TR_MENU_CHANNELS, TR_MENU_UART,
 TR_MENU_LED, TR_MENU_MIC, TR_MENU_DISPLAY, TR_MENU_ENGINEERING };
static const uint8_t tr_menu_root[]={9,7,1,12,13,11,14,
#if TR_FEATURE_TELEMETRY
10,
#endif
};
#define TR_MENU_ROOT_COUNT (sizeof tr_menu_root/sizeof tr_menu_root[0])
static const uint8_t tr_menu_engineering[]={2,3,4,5,6,8};
static inline unsigned tr_menu_index(uint8_t m,const uint8_t *a,unsigned n){
 for(unsigned i=0;i<n;i++)if(a[i]==m)return i;
 return 0;
}
static inline uint8_t tr_menu_move(uint8_t m,int d,bool eng){
 const uint8_t *a=eng?tr_menu_engineering:tr_menu_root;unsigned n=eng?6:TR_MENU_ROOT_COUNT;
 return a[(tr_menu_index(m,a,n)+n+d)%n];
}
static inline unsigned tr_menu_children(unsigned m){
 return m==8?13:m==10?2:m==11||m==13?3:5;
}
#endif
