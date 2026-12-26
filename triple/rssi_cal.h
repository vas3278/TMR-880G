#ifndef TR_RSSI_CAL_H
#define TR_RSSI_CAL_H
#include <stdint.h>
/* Centered linear conversion: dBm = anchor + (raw-154)*slope/100.
 * Three frequency regions, independent of channel mode. Defaults provisional. */
typedef struct {uint8_t slope; int8_t anchor;} TrRssiCal;
static inline unsigned tr_rssi_band(uint32_t hz){return hz<200000000u?0:hz<350000000u?1:2;}
static inline TrRssiCal tr_rssi_default(void){return (TrRssiCal){50,-100};}
static inline int tr_rssi_valid(TrRssiCal c){return c.slope>=25&&c.slope<=100&&c.anchor>=-125&&c.anchor<=-75;}
static inline int tr_rssi_dbm(TrRssiCal c,unsigned raw){
 int d=((int)raw-154)*c.slope;
 return c.anchor+(d>=0?(d+50)/100:(d-50)/100);
}
#endif
