#ifndef RT_DIAG_CORE_H
#define RT_DIAG_CORE_H
#include <stdint.h>
#include <stddef.h>
#ifdef RT_AIS_LIVE
#define DIAG_NMEA_TYPES 8 /* production tracks only recent GPS evidence */
#else
#define DIAG_NMEA_TYPES 24
#endif
typedef struct { char name[16]; uint32_t count, last_ms, min_ms, max_ms; uint64_t total_ms; } diag_rate;
typedef struct { diag_rate rate[DIAG_NMEA_TYPES]; uint32_t valid, invalid, overflow; } diag_gps;
int diag_key(uint16_t mask);
int diag_nmea(diag_gps *gps, const char *line, size_t len, uint32_t ms);
#endif

