#ifndef TR_ENVIRONMENT_H
#define TR_ENVIRONMENT_H
#include "window.h"
#define TR_FEATURES 5
typedef struct {uint32_t mean[TR_FEATURES],dev[TR_FEATURES]; unsigned count;} TrEnvironment;
void tr_features(const TrWindow *,uint32_t f[TR_FEATURES]);
void tr_env_update(TrEnvironment *,const uint32_t f[TR_FEATURES]);
unsigned tr_env_excess(const TrEnvironment *,unsigned i,uint32_t value);
#endif
