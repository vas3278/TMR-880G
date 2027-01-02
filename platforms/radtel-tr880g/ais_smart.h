#ifndef RT_AIS_SMART_H
#define RT_AIS_SMART_H
#include <stdbool.h>
#include <stdint.h>
#include "time_sync.h"
#ifdef RT_AIS_UNIFIED
#include "ais_model.h"
#define RT_AIS_WINDOW_SLOTS 39u
#define RT_AIS_HINT 255u
#define RT_AIS_WATCH 8u
typedef struct {uint32_t slot,mmsi,last_rx_ms;} RtAisWatch;
#endif
/* Small sparse reservations, two quotas. No heap and no full slot map. */
#define RT_AIS_SMART_PER_CH 10u
typedef struct {uint32_t slot,mmsi;uint8_t repeats,type;} RtAisReservation;
#define RT_AIS_HISTORY 8u
#define RT_AIS_DUP_MS 5000u
#define RT_AIS_PROBE_MS 250u
typedef struct {uint32_t mmsi,hash,last_ms,period_ms;uint8_t type,channel,intervals;bool duplicate;} RtAisHistory;
typedef struct {
#ifdef RT_AIS_UNIFIED
 RtAisStore *store;
 uint32_t cursor,hint[2];
 bool cursor_valid;
 RtAisWatch watch[RT_AIS_WATCH];
 uint32_t watch_slot;
 uint8_t watch_channel;
 bool watch_valid;
#else
 RtAisReservation map[2][RT_AIS_SMART_PER_CH];
#endif
 RtAisHistory history[RT_AIS_HISTORY];
 uint32_t probe_ms[2];
 RtTimeSync *time;
 uint64_t capture_us,tune_us,lock_us,retry_us;
 uint32_t generation,phase_epoch;
 uint16_t worst_ready_us;
 uint8_t ready_mask;
 bool capture_valid,tune_pending,locked,active,rf_slow;
} RtAisSmart;
#ifdef RT_AIS_UNIFIED
/* owner 0: unknown; 1..RT_NAV_CAP: slot in target store; 255: weak DLM hint. */
/* Encoded navigation rank (class*2); 1 is weak information activity.
 * Highest class of actual announced occurrences in each nearby 3-slot zone.
 * No global owner map is constructed by the production scheduler. */
#define RT_AIS_ZONE_LOOK 8u
void rt_ais_smart_zone_ranks_mask(RtAisSmart*,uint32_t slot,uint32_t first_zone,uint8_t ranks[2][RT_AIS_ZONE_LOOK],bool include_info,unsigned bands);
static inline void rt_ais_smart_zone_ranks(RtAisSmart*s,uint32_t slot,uint32_t first_zone,uint8_t ranks[2][RT_AIS_ZONE_LOOK],bool include_info){rt_ais_smart_zone_ranks_mask(s,slot,first_zone,ranks,include_info,3u);}
/* Value 1 = activity of an incomplete contact; 2/3 = observed message
 * type that can actually carry missing fields/name. No navigation rank. */
unsigned rt_ais_smart_info_value(const RtAisRecord*,unsigned type);
void rt_ais_smart_info_observe(RtAisRecord*,unsigned channel,unsigned type,uint32_t raw_ms);
unsigned rt_ais_smart_info_next(const RtAisRecord*,uint32_t raw_ms,uint32_t *delta_ms,unsigned *channel);
void rt_ais_smart_project(RtAisSmart*,uint32_t slot,uint8_t owners[2][RT_AIS_WINDOW_SLOTS]);
void rt_ais_smart_reserve(RtAisSmart*,uint32_t mmsi,unsigned channel,uint32_t slot,unsigned timeout,unsigned offset);
unsigned rt_ais_smart_misses(const RtAisRecord*,unsigned channel,uint32_t slot);
void rt_ais_smart_watch_reset(RtAisSmart*);
void rt_ais_smart_watch(RtAisSmart*,unsigned channel,uint32_t slot);
void rt_ais_smart_watch_packet(RtAisSmart*,unsigned channel,uint32_t slot,uint32_t mmsi);
void rt_ais_smart_watch_finish(RtAisSmart*,unsigned channel,uint32_t first,uint32_t end,uint32_t now);
#endif
void rt_ais_smart_reset(RtAisSmart*);
void rt_ais_smart_bind(RtAisSmart*,RtTimeSync*);
void rt_ais_smart_quality(RtAisSmart*);
uint64_t rt_ais_smart_clock(RtAisSmart*,uint32_t);
void rt_ais_smart_tune(RtAisSmart*,uint32_t);
void rt_ais_smart_ready(RtAisSmart*,unsigned,uint32_t); /* RF ready, before intentional slot wait */
void rt_ais_smart_capture(RtAisSmart*,unsigned,uint32_t);
void rt_ais_smart_packet(RtAisSmart*,unsigned,const uint8_t*,unsigned,uint32_t,int32_t);
#ifdef RT_AIS_UNIFIED
void rt_ais_smart_packet_index(RtAisSmart*,unsigned,const uint8_t*,unsigned,uint32_t,int32_t,unsigned index);
#endif
uint16_t rt_ais_smart_reward(const RtAisSmart*,unsigned,uint32_t,unsigned,uint32_t);
bool rt_ais_smart_cool(const RtAisSmart*,unsigned,uint32_t);
uint64_t rt_ais_smart_slot(const RtAisSmart*,uint64_t,uint32_t*);
#endif

