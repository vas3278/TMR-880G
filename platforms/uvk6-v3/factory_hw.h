#ifndef TR_V3_FACTORY_HW_H
#define TR_V3_FACTORY_HW_H
#include <stdint.h>
extern uint8_t tr_v3_volume_gain,tr_v3_dac_gain;
void tr_v3_factory_init(void);
void tr_v3_battery_update(void);
#endif
