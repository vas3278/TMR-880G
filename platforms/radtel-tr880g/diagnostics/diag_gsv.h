#ifndef DIAG_GSV_H
#define DIAG_GSV_H
#include <stdint.h>
#include <stddef.h>
#define GSV_GROUPS 16
typedef struct {
 char talker[3]; uint8_t signal, used, total, next;
 uint32_t cycles, incomplete, last_ms, min_ms, max_ms;
 uint64_t sum_ms;
} diag_gsv_group;
typedef struct {diag_gsv_group groups[GSV_GROUPS];uint32_t malformed,overflow;} diag_gsv;
int diag_gsv_feed(diag_gsv *,const char *,size_t,uint32_t);
#endif
