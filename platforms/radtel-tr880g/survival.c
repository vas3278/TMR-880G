#include "survival.h"
void rt_survival_enter(RtSurvival*s,uint32_t now){s->mode=RT_SURV_WATCH;s->entered_ms=s->last_activity_ms=now;}
void rt_survival_leave(RtSurvival*s){s->mode=RT_SURV_OFF;}
RtSurvPolicy rt_survival_policy(RtSurvival*s,uint32_t now,bool activity,bool alarm,bool fix){
 if(activity||alarm)s->last_activity_ms=now;
 bool active=s->mode==RT_SURV_WATCH;
 /* Receive-only policy. No distress encoder, RF transmission or periodic beacon. */
 return (RtSurvPolicy){.gps_request=active&&!fix,.display_sleep=active&&!alarm&&(uint32_t)(now-s->last_activity_ms)>=15000u,.voice_watch=true,.ais_watch=active,.tx_allowed=false};
}
