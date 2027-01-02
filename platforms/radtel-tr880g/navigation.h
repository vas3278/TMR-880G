#ifndef RT880_NAVIGATION_H
#define RT880_NAVIGATION_H
#include <stdbool.h>
#include <stdint.h>
#define RT_NAV_CAP 72u
#define RT_FIX_AGE_MS 15000u
#define RT_TARGET_AGE_MS 180000u
typedef enum { RT_TARGET_SHIP, RT_TARGET_MOB, RT_TARGET_SART, RT_TARGET_EPIRB } RtTargetKind;
typedef struct { int32_t lat_e7,lon_e7; uint32_t ms; uint16_t cog_cdeg,sog_ckn; bool valid,motion_valid; } RtFix;
typedef struct { uint32_t mmsi; RtTargetKind kind; RtFix fix; char name[21]; } RtTarget;
typedef enum { RT_SEARCH_NONE, RT_SEARCH_POINT, RT_SEARCH_AIS } RtSearch;
typedef struct { bool valid,relative_valid,radial_valid; uint32_t distance_m,age_ms; uint16_t bearing_cdeg; int16_t relative_cdeg,closing_cms; } RtSolution;
typedef struct { RtFix own,point; RtTarget targets[RT_NAV_CAP]; uint8_t count; RtSearch search; uint32_t selected,alarm_mmsi; bool alarm; } RtNav;
void rt_nav_init(RtNav *);
bool rt_fix_valid(const RtFix *);
bool rt_nav_own(RtNav *,const RtFix *);
bool rt_nav_ingest(RtNav *,const RtTarget *,uint32_t);
bool rt_nav_mark(RtNav *,uint32_t);
bool rt_nav_select(RtNav *,uint32_t,uint32_t);
void rt_nav_ack(RtNav *);
bool rt_nav_clear_search(RtNav *);
/* Bounded navigation angles: |rad| <= 3*pi, finite.
 * Compute only requested components; shared range reduction for pairs. */
void rt_nav_sincos(float rad,float*s,float*c);
static inline float rt_nav_sin(float rad){float s;rt_nav_sincos(rad,&s,0);return s;}
static inline float rt_nav_cos(float rad){float c;rt_nav_sincos(rad,0,&c);return c;}
/* All navigation vectors are finite and bounded (far below sqrt(FLT_MAX)). */
void rt_nav_geometry(const RtFix *,const RtFix *,float *distance_nm,float *bearing_rad);
bool rt_nav_fix_solution(const RtFix *,const RtFix *,bool local_point,uint32_t,RtSolution *);
bool rt_nav_solution(const RtNav *,uint32_t,RtSolution *);
unsigned rt_nav_rank(const RtNav *,uint32_t,uint8_t out[RT_NAV_CAP]);
#endif
