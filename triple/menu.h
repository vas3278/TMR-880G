#ifndef TR_MENU_H
#define TR_MENU_H
#include <stdint.h>
#include "feature.h"
#include "ais_settings.h"
#ifdef RT_AIS_UNIFIED
#include "air_settings.h"
#endif
enum { TR_MENU_SQL=1, TR_MENU_TYPE, TR_MENU_STEP, TR_MENU_AUTO, TR_MENU_SYL,
 TR_MENU_TOT, TR_MENU_POWER, TR_MENU_CAL, TR_MENU_CHANNELS, TR_MENU_UART,
 TR_MENU_LED, TR_MENU_MIC, TR_MENU_DISPLAY, TR_MENU_ENGINEERING, TR_MENU_AIS, TR_MENU_TX, TR_MENU_AIR, TR_MENU_EXPERIMENTAL, TR_MENU_SETTLE, TR_MENU_STATUS };
static const uint8_t tr_menu_root[]={
#ifdef RT_AIS_UNIFIED
 TR_MENU_CHANNELS,TR_MENU_SQL,TR_MENU_TX,TR_MENU_AIS,TR_MENU_DISPLAY,TR_MENU_ENGINEERING,TR_MENU_STATUS,
#if TR_FEATURE_TELEMETRY
 TR_MENU_EXPERIMENTAL,
#endif
#else
 9,7,1,12,13,11,14,
#if TR_FEATURE_AIS || defined(RT_AIS_LIVE)
TR_MENU_AIS,
#endif
#if TR_FEATURE_TELEMETRY
10,
#endif
#endif
};
#ifdef RT_AIS_MONO
#define TR_STATUS_PAGES 7u
enum { TR_STATUS_DISPATCH=1, TR_STATUS_SCAN, TR_STATUS_AIS, TR_STATUS_GPS, TR_STATUS_TIME, TR_STATUS_SYSTEM, TR_STATUS_HEAT_A };
#else
#define TR_STATUS_PAGES 9u
enum { TR_STATUS_DISPATCH=1, TR_STATUS_SCAN, TR_STATUS_AIS, TR_STATUS_GPS, TR_STATUS_TIME, TR_STATUS_RF, TR_STATUS_SYSTEM, TR_STATUS_HEAT_A, TR_STATUS_HEAT_B };
#endif
#define TR_MENU_ROOT_COUNT (sizeof tr_menu_root/sizeof tr_menu_root[0])
static const uint8_t tr_menu_engineering[]={
#ifdef RT_AIS_UNIFIED
 TR_MENU_AUTO,TR_MENU_SYL,TR_MENU_SETTLE,TR_MENU_AIS,TR_MENU_AIR,
#else
 TR_MENU_STEP,TR_MENU_AUTO,TR_MENU_SYL,TR_MENU_TOT,TR_MENU_CAL,
#endif
};
#define TR_MENU_ENGINEERING_COUNT (sizeof tr_menu_engineering/sizeof tr_menu_engineering[0])
/* SQL has one default level and one global detector type. Keep stable IDs. */
enum { TR_SQL_MENU_LEVEL=1, TR_SQL_MENU_MODE, TR_SQL_MENU_DAC };
static inline unsigned tr_menu_index(uint8_t m,const uint8_t *a,unsigned n){
 for(unsigned i=0;i<n;i++)if(a[i]==m)return i;
 return 0;
}
#ifdef RT_AIS_UNIFIED
static const uint8_t tr_menu_experimental[]={TR_MENU_CAL,
#if TR_FEATURE_TELEMETRY
 TR_MENU_UART,
#endif
};
#endif
static inline const uint8_t *tr_menu_order(unsigned level,unsigned *n){
#ifdef RT_AIS_UNIFIED
 if(level==2){*n=sizeof tr_menu_experimental/sizeof tr_menu_experimental[0];return tr_menu_experimental;}
#endif
 *n=level?TR_MENU_ENGINEERING_COUNT:TR_MENU_ROOT_COUNT;
 return level?tr_menu_engineering:tr_menu_root;
}
static inline uint8_t tr_menu_move(uint8_t m,int d,unsigned eng){
 unsigned n;const uint8_t *a=tr_menu_order(eng,&n);
 return a[(tr_menu_index(m,a,n)+n+d)%n];
}
/* Shared menu IDs remain unchanged; grouped fields use the same setters. */
static inline unsigned tr_menu_field(unsigned m,unsigned sub){
#ifdef RT_AIS_UNIFIED
 if(m==TR_MENU_TX&&sub){static const uint8_t tx[]={TR_MENU_POWER,TR_MENU_MIC,TR_MENU_TOT};return sub<=3?tx[sub-1]:m;}
 if(m==TR_MENU_CHANNELS&&sub==4)return TR_MENU_STEP;
#else
 (void)sub;
#endif
 return m;
}
static inline unsigned tr_menu_children(unsigned m){
 switch(m){
 case TR_MENU_CAL:return 20;
 case TR_MENU_AIS:
#ifdef RT_AIS_LIVE
 return TR_AIS_LIVE_MENU_RANGE;
#else
 return TR_AIS_MENU_RESET;
#endif
 case TR_MENU_UART:return 2;
 case TR_MENU_SQL:
#ifdef RT_AIS_UNIFIED
 return 3;
#else
 return 2;
#endif
 case TR_MENU_CHANNELS:
#ifdef RT_AIS_UNIFIED
 return 4;
#else
 return 3;
#endif
 case TR_MENU_TX:case TR_MENU_LED:case TR_MENU_DISPLAY:return 3;
 case TR_MENU_AUTO:case TR_MENU_SYL:return 5;
 default:return 0;
 }
}
static inline unsigned tr_menu_children_context(unsigned m,unsigned engineering){
#ifdef RT_AIS_UNIFIED
 if(m==TR_MENU_STATUS)return TR_STATUS_PAGES;
 if(m==TR_MENU_AIS)return 2;
 if(m==TR_MENU_AUTO||m==TR_MENU_SYL)return 4;
 if(m==TR_MENU_UART&&engineering)return 3;
 if(m==TR_MENU_AIR&&engineering)return TR_AIR_LAST;
#else
 (void)engineering;
#endif
 return tr_menu_children(m);
}
/* Visible row IDs are distinct from storage/setter IDs. */
static inline unsigned tr_menu_setting_id(unsigned m,unsigned sub,unsigned level){
#ifdef RT_AIS_UNIFIED
 if(sub&&(m==TR_MENU_AUTO||m==TR_MENU_SYL))return sub+1u;
 if(sub&&m==TR_MENU_AIS)return level?(sub==1?TR_AIS_LIVE_MENU_SQL:TR_AIS_LIVE_MENU_GAIN):(sub==1?TR_AIS_LIVE_MENU_RX:TR_AIS_LIVE_MENU_RANGE);
#else
 (void)m;(void)level;
#endif
 return sub;
}
#endif



