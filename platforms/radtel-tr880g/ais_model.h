#ifndef RT_AIS_MODEL_H
#define RT_AIS_MODEL_H
#include "ais_decode.h"
enum { RT_AIS_ALARM=1,RT_AIS_XING=2,RT_AIS_CPA=4,RT_AIS_NEAR=8 };
#define RT_AIS_NONE 255u
#ifdef RT_AIS_UNIFIED
#define RT_AIS_TARGET_RES 6u
typedef enum {RT_MONITOR_NORMAL,RT_MONITOR_NEAR,RT_MONITOR_DANGER,RT_MONITOR_EMERGENCY} RtAisMonitor;
#endif
typedef struct {uint32_t mmsi,first_ms,last_rx_ms;RtFix fix;char name[21];bool emergency:1,sog_valid:1,cog_valid:1,stationary:1,aton:1,base:1,virtual_aid:1;
 uint16_t length_m;uint8_t beam_m;union {uint8_t ship_type,aton_type;};
#ifdef RT_AIS_UNIFIED
 /* Six independent SOTDMA occurrences, reset automatically upon MMSI eviction. */
 uint16_t reservations[RT_AIS_TARGET_RES];
 uint16_t reservation_misses; /* low 12: 2 bits/reservation; bits 12..13: cached RF priority */
 uint16_t last_zone; /* 1..1500 = channel * 750 + timer zone + 1; zero if unknown */
 /* One causal information recurrence per contact, independent of global
    phase and of the eight-entry duplicate history. Cleared on eviction. */
 uint32_t info_at,info_period;
 uint8_t info_tag,info_intervals; /* low 7 type (56 = 24B), high bit channel */
 uint8_t static_seen; /* fields actually reported (including unavailable zeros) */
#endif
} RtAisRecord;
 #ifdef RT_AIS_UNIFIED
#define RT_AIS_STATIC_CACHE 8u
#define RT_AIS_STATIC_TTL_MS 900000u
typedef struct {uint32_t mmsi,at;char name[21];uint16_t length_m;uint8_t beam_m,ship_type,seen;} RtAisStatic;
#endif
typedef struct {RtFix own;RtAisRecord records[RT_NAV_CAP];
#ifdef RT_AIS_UNIFIED
 uint32_t monitor_at;uint8_t monitor_cursor;
 RtAisStatic static_cache[RT_AIS_STATIC_CACHE];
#endif
} RtAisStore;
#ifdef RT_AIS_UNIFIED
static inline unsigned rt_ais_monitor_class(const RtAisRecord*a){return a->emergency?RT_MONITOR_EMERGENCY:(a->reservation_misses>>12)&3u;}
static inline void rt_ais_monitor_set(RtAisRecord*a,unsigned level){a->reservation_misses=(uint16_t)((a->reservation_misses&~0x3000u)|((level&3u)<<12));}
void rt_ais_monitor_refresh(RtAisStore*,unsigned,uint32_t);
void rt_ais_monitor_tick(RtAisStore*,uint32_t);
#endif
bool rt_ais_ingest(RtAisStore *,const RtAisMessage *,uint32_t);
typedef struct {uint32_t mmsi,first_age_ms,distance_m;uint16_t bearing_cdeg,sog_ckn;float x,y,vx,vy,cpa_m,tcpa_min,xing_min;uint8_t flags,slot;bool stale,position,motion,sog_valid,bearing_valid;} RtAisRow;
typedef struct {float horizon_min,cross_delta_min,cross_cpa_m;} RtAisPolicy;
typedef struct {RtAisRow rows[RT_NAV_CAP];uint8_t count,order[RT_NAV_CAP],top[2],leaders[4];float own_vx,own_vy;bool own_motion,own_fix;} RtAisView;
enum {RT_AIS_RANGE_COUNT=9,RT_AIS_RANGE_AUTO=9,RT_AIS_RANGE_DEFAULT=3};
typedef struct {uint32_t down_since;uint8_t effective,down_to;} RtAisRange;
float rt_ais_range_nm(unsigned);
unsigned rt_ais_range_update(RtAisRange *,unsigned,const RtAisView *,uint32_t,bool *);
unsigned rt_ais_find_selection(const RtAisView *,uint32_t,unsigned);
void rt_ais_analyze(const RtAisStore *,uint32_t,RtAisPolicy,RtAisView *);
/* Optional bounded I/O service between contacts. The caller must not
 * mutate the input store or analysis snapshot during the callback. */
void rt_ais_analyze_service(const RtAisStore *,uint32_t,RtAisPolicy,RtAisView *,void (*)(void));
float rt_ais_exit(float,float,float,float,float);
float rt_ais_horizon(const RtAisView *,float);
float rt_ais_vector_time(const RtAisView *,float,unsigned);
bool rt_ais_clip(float,float *,float *,float *,float *);
#endif



