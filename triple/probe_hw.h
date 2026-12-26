#ifndef TR_PROBE_HW_H
#define TR_PROBE_HW_H
#include "probe.h"
/* Exclusive RX ownership required; caller must mute, inhibit TX and restore stock RX. */
typedef struct {uint32_t previous, us, remainder; } TrProbeHw;
void tr_probe_hw_init(TrProbeHw *hw, TrProbeIO *io);
#endif
