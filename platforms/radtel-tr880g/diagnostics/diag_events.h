#ifndef DIAG_EVENTS_H
#define DIAG_EVENTS_H
#include <stdint.h>
#include <stddef.h>
#define DIAG_LOG_CAP 8192u
#define DIAG_DEBOUNCE_MS 20u
#define DIAG_INPUTS 64u
typedef struct { uint8_t bytes[DIAG_LOG_CAP]; uint16_t head, used; uint32_t dropped; } diag_log;
int diag_log_push(diag_log *l,const char *record,size_t n);
size_t diag_log_peek(const diag_log *l,const uint8_t **data);
void diag_log_consume(diag_log *l,size_t n);
typedef struct { uint64_t valid, stable, pending; uint32_t changed[DIAG_INPUTS], down[DIAG_INPUTS]; } diag_inputs;
typedef void (*diag_edge_fn)(void *ctx,unsigned pin,unsigned level,uint32_t ms,uint32_t previous_ms);
void diag_inputs_sample(diag_inputs *s,uint64_t valid,uint64_t level,uint32_t ms,diag_edge_fn fn,void *ctx);
#endif
