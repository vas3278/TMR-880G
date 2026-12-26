#ifndef TR_V3_PROBE_HW_H
#define TR_V3_PROBE_HW_H
#include "triple/probe.h"
uint32_t tr_v3_clock_us(void *);
/* Measurement callbacks only; RF tuning and initialization not yet bound. */
void tr_v3_probe_bind(TrProbeIO *);
#endif
