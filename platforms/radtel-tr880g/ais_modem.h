#ifndef RT_AIS_MODEM_H
#define RT_AIS_MODEM_H
#include "ais_bits.h"
#define RT_MODEM_PHASES 5u
/* CMX E6.b0 is a sampled frequency discriminator, NOT decoded AIS bits.
 * Host timestamps in us; 1250/12 us per nominal AIS symbol. Independent
 * phase hypotheses; no ADC level or decision can enter this decoder. */
typedef struct {
 RtAisBits phase[RT_MODEM_PHASES];
 uint16_t due[RT_MODEM_PHASES]; /* ticks remaining at last poll */
 uint32_t last_us;
 bool valid,level;
} RtAisModem;
void rt_ais_modem_reset(RtAisModem *);
/* -1: missing sample interval (discard all unfinished frames); +1: FCS
 * and supported payload valid. A long gap starts a NEW timing epoch. */
int rt_ais_modem_poll(RtAisModem *,uint32_t,bool,uint32_t,RtAisMessage *);
#endif
