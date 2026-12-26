#ifndef TR_AIR_SETTINGS_H
#define TR_AIR_SETTINGS_H
#include <stdbool.h>
#include <stdint.h>
/* Session-only laboratory settings. No changes to the persistent TMR journal. */
enum {TR_AIR_START=1,TR_AIR_FREQ,TR_AIR_COUNT,TR_AIR_RATE,TR_AIR_MODE,
 TR_AIR_GAIN,TR_AIR_GAIN1,TR_AIR_DAC,TR_AIR_ALC,
 TR_AIR_BW,TR_AIR_WEAK,TR_AIR_BWMODE,TR_AIR_FMGAIN,
 TR_AIR_HPF,TR_AIR_LPF,TR_AIR_DEEMPH,TR_AIR_COMP,
 TR_AIR_SETTLE};
#define TR_AIR_LAST TR_AIR_SETTLE
#define TR_AIR_MIN_HZ 64000010u
#define TR_AIR_MAX_HZ 600000000u
#define TR_AIR_MAX_COUNT 1000u
typedef struct {
 uint32_t hz;
 uint16_t count;
 uint8_t rate,mode,gain,gain1,dac,alc,bw,weak,bwmode,fmgain,hpf,lpf,deemph,comp,settle;
} TrAirSettings;
static inline TrAirSettings tr_air_defaults(void){
 return (TrAirSettings){.hz=161975000u,.count=20,.rate=4,.gain=22,.dac=8,
  .bw=7,.weak=7,.bwmode=2,.settle=10};
}
static inline int32_t tr_air_get(const TrAirSettings*s,unsigned j){
 switch(j){
 case TR_AIR_FREQ:return (int32_t)s->hz;
 case TR_AIR_COUNT:return s->count;
 case TR_AIR_RATE:return s->rate;
 case TR_AIR_MODE:return s->mode;
 case TR_AIR_GAIN:return (int32_t)s->gain-4; /* encoded below: default +18 */
 case TR_AIR_GAIN1:return s->gain1;
 case TR_AIR_DAC:return s->dac;
 case TR_AIR_ALC:return s->alc;
 case TR_AIR_BW:return s->bw;
 case TR_AIR_WEAK:return s->weak;
 case TR_AIR_BWMODE:return s->bwmode;
 case TR_AIR_FMGAIN:return s->fmgain;
 case TR_AIR_HPF:return s->hpf;
 case TR_AIR_LPF:return s->lpf;
 case TR_AIR_DEEMPH:return s->deemph;
 case TR_AIR_COMP:return s->comp;
 case TR_AIR_SETTLE:return s->settle;
 default:return 0;
 }
}
static inline int32_t tr_air_min(unsigned j){
 return j==TR_AIR_FREQ?(int32_t)TR_AIR_MIN_HZ:j==TR_AIR_GAIN?-4:j==TR_AIR_COUNT||j==TR_AIR_RATE?1:j==TR_AIR_SETTLE?10:0;
}
static inline int32_t tr_air_max(unsigned j){
 switch(j){
 case TR_AIR_FREQ:return TR_AIR_MAX_HZ;
 case TR_AIR_COUNT:return TR_AIR_MAX_COUNT;
 case TR_AIR_RATE:return 5;
 case TR_AIR_MODE:case TR_AIR_BWMODE:return 2;
 case TR_AIR_GAIN:return 26;
 case TR_AIR_GAIN1:return 3;
 case TR_AIR_DAC:return 15;
 case TR_AIR_BW:case TR_AIR_WEAK:return 7;
 case TR_AIR_SETTLE:return 100;
 default:return 1;
 }
}
static inline bool tr_air_set(TrAirSettings*s,unsigned j,int32_t v){
 if(j<=TR_AIR_START||j>TR_AIR_LAST||v<tr_air_min(j)||v>tr_air_max(j))return false;
 switch(j){
 case TR_AIR_FREQ:if(v%10)return false;s->hz=(uint32_t)v;break;
 case TR_AIR_COUNT:s->count=(uint16_t)v;break;
 case TR_AIR_RATE:s->rate=v;break;
 case TR_AIR_MODE:s->mode=v;break;
 case TR_AIR_GAIN:s->gain=v+4;break;
 case TR_AIR_GAIN1:s->gain1=v;break;
 case TR_AIR_DAC:s->dac=v;break;
 case TR_AIR_ALC:s->alc=v;break;
 case TR_AIR_BW:s->bw=v;break;
 case TR_AIR_WEAK:s->weak=v;break;
 case TR_AIR_BWMODE:s->bwmode=v;break;
 case TR_AIR_FMGAIN:s->fmgain=v;break;
 case TR_AIR_HPF:s->hpf=v;break;
 case TR_AIR_LPF:s->lpf=v;break;
 case TR_AIR_DEEMPH:s->deemph=v;break;
 case TR_AIR_COMP:s->comp=v;break;
 case TR_AIR_SETTLE:s->settle=v;break;
 default:return false;
 }
 return true;
}
static inline bool tr_air_valid(const TrAirSettings*s){
 for(unsigned j=TR_AIR_FREQ;j<=TR_AIR_LAST;j++){
  int32_t v=tr_air_get(s,j);if(v<tr_air_min(j)||v>tr_air_max(j))return false;
 }
 return s->hz%10u==0;
}
#endif
