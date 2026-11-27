#ifndef TR_SQUELCH_H
#define TR_SQUELCH_H
#include <stdbool.h>
#include <stdint.h>
/* Inputs are normalized 0..100 by a future calibrated hardware adapter. */
typedef enum { TR_SQL, TR_AUTO, TR_SYL } TrSqlType;
typedef struct { uint8_t strength, noise, voice; bool voice_valid; } TrSample;
typedef struct { bool signal, open, history, pending, hang, floor_valid; uint8_t strength, floor; uint32_t last_signal_ms,last_rx_end_ms, since, hang_since; } TrSquelch;
void tr_sq_reset(TrSquelch *q);
void tr_sq_sample(TrSquelch *q, TrSqlType type, unsigned level, TrSample s, uint32_t now);
void tr_sq_leave(TrSquelch *q,uint32_t now);
void tr_sq_disable(TrSquelch *q,uint32_t now);
void tr_sq_expire(TrSquelch *q,uint32_t now);
int tr_sq_age(const TrSquelch *q,uint32_t now);
#endif
