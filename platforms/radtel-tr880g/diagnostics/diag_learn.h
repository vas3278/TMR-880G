#ifndef DIAG_LEARN_H
#define DIAG_LEARN_H
#include <stdint.h>
typedef struct { uint64_t eligible, baseline, changed, returned; uint8_t active; } diag_learn;
void diag_learn_begin(diag_learn *,uint64_t,uint64_t);
void diag_learn_sample(diag_learn *,uint64_t);
int diag_learn_result(const diag_learn *,unsigned *,unsigned *);
#endif
