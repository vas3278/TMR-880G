#ifndef DIAG_PROBE_H
#define DIAG_PROBE_H
#include <stdint.h>
#include <stddef.h>
typedef enum {PROBE_IDLE,PROBE_WAIT,PROBE_PASSED,PROBE_FAILED,PROBE_TIMEOUT,PROBE_UNKNOWN,PROBE_SKIPPED} probe_status;
typedef enum {PROBE_NOR,PROBE_BKA,PROBE_BKB,PROBE_APRS,PROBE_SI47,PROBE_GNSS,PROBE_COUNT} probe_id;
typedef struct {probe_status status;uint32_t start,elapsed;uint8_t response[64],length;} diag_probe;
typedef int (*probe_start_fn)(void *,probe_id);
typedef int (*probe_poll_fn)(void *,probe_id,uint8_t *,size_t *);
typedef probe_status (*probe_validate_fn)(probe_id,const uint8_t *,size_t);
void diag_probe_begin(diag_probe *,probe_id,uint32_t,int,probe_start_fn,void *);
void diag_probe_tick(diag_probe *,probe_id,uint32_t,uint32_t,probe_poll_fn,probe_validate_fn,void *);
probe_status diag_probe_validate(probe_id,const uint8_t *,size_t);
#endif
