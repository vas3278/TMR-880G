#ifndef DIAG_STREAM_H
#define DIAG_STREAM_H
#include "diag_core.h"
#ifdef RT_AIS_LIVE
#define DIAG_LINE_CAP 96 /* NMEA RMC <=82 characters */
#else
#define DIAG_LINE_CAP 256
#endif
typedef struct {
 diag_gps gps;
 char line[DIAG_LINE_CAP];
 uint16_t len;
 uint32_t bytes, truncated, resync;
 uint32_t epoch_count, epoch_last_ms, epoch_min_ms, epoch_max_ms;
 uint64_t epoch_total_ms;
 uint32_t utc_ms;
 uint8_t active, utc_valid;
} diag_stream;
typedef void (*diag_sentence_fn)(void *,const char *,size_t,uint32_t,int);
void diag_stream_byte(diag_stream *,uint8_t,uint32_t,diag_sentence_fn,void *);
#endif

