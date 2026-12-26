#ifndef RT_TMR_BATTERY_H
#define RT_TMR_BATTERY_H
#include <stdbool.h>
#include <stdint.h>
/* RT880 1.16 observed display scale: floor(ADC / 17) + 2 decivolts.
 * This is a voltage-based estimate, not a calibrated coulomb counter. */
typedef struct {
 uint32_t at;
 uint16_t previous;
 uint8_t dv,level;
 bool valid;
} RtBattery;
static inline unsigned rt_battery_dv(unsigned raw){return raw/17u+2u;}
static inline unsigned rt_battery_ordinal(unsigned dv){
 if(dv<62u)return 0;
 if(dv<66u)return 1u+(dv>=64u);
 if(dv<69u)return 3u+(dv>=67u);
 return dv>=82u?19u:dv-63u;
}
static inline unsigned rt_battery_level(unsigned dv){
 return (rt_battery_ordinal(dv)+4u)/5u;
}
static inline void rt_battery_invalidate(RtBattery *b){b->valid=false;}
static inline bool rt_battery_observe(RtBattery *b,uint32_t now,unsigned raw){
 unsigned dv=rt_battery_dv(raw);
 if(raw>4095u||dv<40u||dv>90u){rt_battery_invalidate(b);return false;}
 /* Average successive real readings; first sample is visible immediately. */
 unsigned filtered=b->valid?(b->previous+raw)/2u:raw;
 b->previous=(uint16_t)raw;b->at=now;b->dv=(uint8_t)rt_battery_dv(filtered);
 b->level=(uint8_t)rt_battery_level(b->dv);b->valid=true;
 return true;
}
static inline bool rt_battery_available(const RtBattery *b,uint32_t now,bool hold_rx){
 /* Hold the most recent resting estimate during TX, rather than interpreting
    PA voltage sag as actual discharged capacity. In RX expire missing data. */
 return b->valid&&(hold_rx||now-b->at<=3000000u);
}
#endif
