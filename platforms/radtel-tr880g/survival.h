#ifndef RT880_SURVIVAL_H
#define RT880_SURVIVAL_H
#include <stdbool.h>
#include <stdint.h>
typedef enum { RT_SURV_OFF, RT_SURV_WATCH } RtSurvMode;
typedef struct { RtSurvMode mode; uint32_t entered_ms,last_activity_ms; } RtSurvival;
typedef struct { bool gps_request,display_sleep,voice_watch,ais_watch,tx_allowed; } RtSurvPolicy;
void rt_survival_enter(RtSurvival *,uint32_t);
void rt_survival_leave(RtSurvival *);
RtSurvPolicy rt_survival_policy(RtSurvival *,uint32_t,bool,bool,bool);
#endif
