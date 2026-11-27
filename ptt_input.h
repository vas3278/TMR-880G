#ifndef TR_PTT_INPUT_H
#define TR_PTT_INPUT_H
#include <stdint.h>
typedef struct { uint8_t candidate, stable; uint32_t since; } TrPttInput;
void tr_ptt_input_init(TrPttInput *p);
/* 0xff inhibits PTT during unstable input; release is immediate. */
uint8_t tr_ptt_input_tick(TrPttInput *p, uint8_t raw, uint32_t now);
#endif
