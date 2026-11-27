#ifndef TR_DETECTOR_H
#define TR_DETECTOR_H
#include "environment.h"
typedef struct {TrWindowHistory history;TrEnvironment env;unsigned auto_score,syl_score;uint32_t last;bool valid; unsigned quiet_run;} TrDetector;
void tr_detector_reset(TrDetector *,uint32_t hz);
/* quiet_reference is an optional independently established quiet observation.
 * Automatic learning uses conservative provisional gates, independent of SQL. */
bool tr_detector_push(TrDetector *,const TrWindow *,bool quiet_reference);
bool tr_detector_open(const TrDetector *,bool syl,unsigned level,uint32_t now);
#endif
