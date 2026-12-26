#ifndef RT_TMR_STORE_H
#define RT_TMR_STORE_H
#include "../../triple/triple.h"
/* Private, linker-reserved internal flash. No external NOR addresses. */
#define RT_NV_START 0x0803c000u
#define RT_NV_END   0x08040000u
#define RT_NV_PAGE  2048u
#define RT_NV_BYTES (RT_NV_END-RT_NV_START)
#define RT_NV_HEADER 16u
#define RT_NV_FIXED (RT_NV_HEADER+64u+64u)
#define RT_NV_MAX (RT_NV_FIXED+24u*TR_USER_MAX)
typedef struct {
 void *ctx;
 int (*read)(void *,uint32_t offset,uint32_t *);
 int (*program)(void *,uint32_t offset,uint32_t);
 int (*erase)(void *,uint32_t offset);
} RtNvIO;
typedef struct {
 RtNvIO io;
 uint32_t seq,active,saved_hash,hash,destination;
 uint16_t length,cursor;
 bool have,writing,erase_pending,failed;
 uint8_t bytes[RT_NV_MAX];
} RtNv;
/* Blank storage leaves caller defaults intact. A valid snapshot restores
 * all committed settings and users as one transaction. */
bool rt_nv_open(RtNv *,RtNvIO,TrState *);
/* Prepare a byte-exact snapshot; never call while writing. */
bool rt_nv_snapshot(RtNv *,const TrState *);
/* 1 = already saved, 0 = save started, -1 = failure.
 * A new snapshot is appended; only a page without the latest valid record
 * can be erased. No erase of unidentified data before first valid commit. */
int rt_nv_begin(RtNv *,bool force);
/* Exactly one word program OR one page erase per call; magic written last.
 * 1 = verified commit, 0 = busy, -1 = failure. */
int rt_nv_step(RtNv *);
#endif
