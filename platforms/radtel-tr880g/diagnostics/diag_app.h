#ifndef DIAG_APP_H
#define DIAG_APP_H
#include "diag_stream.h"
#include "diag_events.h"
#include "diag_gsv.h"
#include "diag_probe.h"
#include "diag_learn.h"
typedef struct {
 diag_stream stream;diag_gsv gsv;diag_log log;diag_inputs inputs;diag_learn learn;
 diag_probe probes[PROBE_COUNT];uint32_t seq, now, lost_reported;
 uint16_t keys_seen,last_mask;int last_key;
} diag_app;
void diag_app_init(diag_app *,uint32_t);
void diag_app_gps(diag_app *,uint8_t,uint32_t);
void diag_app_inputs(diag_app *,uint64_t,uint64_t,uint32_t);
void diag_app_key(diag_app *,uint16_t,uint32_t);
void diag_app_probe_start(diag_app *,probe_id,uint32_t,int,probe_start_fn,void *);
void diag_app_probe_tick(diag_app *,probe_id,uint32_t,uint32_t,probe_poll_fn,void *);
void diag_app_report_losses(diag_app *,uint32_t);
#endif
