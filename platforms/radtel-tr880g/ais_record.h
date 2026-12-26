#ifndef RT_AIS_RECORD_H
#define RT_AIS_RECORD_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define RT_REC_BLOCK 256u
#define RT_REC_STEP 48u
#define RT_REC_BK_BYTES 16u
#define RT_REC_HEADER 32u
#define RT_REC_BATCH 1000u
#define RT_REC_PRE 768u /* LCM of DMA block and BK slot: 16–32 ms history */
#define RT_REC_SEARCH_MS 2000u
#define RT_REC_KEY_MS 40u
enum {RT_REC_IDLE,RT_REC_WAIT,RT_REC_CAPTURE,RT_REC_EXPORT,RT_REC_DONE,RT_REC_ERROR,RT_REC_SEARCH};
enum {RT_REC_GAP=1,RT_REC_ADC_ERROR=2,RT_REC_TIMEOUT=4,RT_REC_TAIL_ACTIVE=8};
typedef struct {
 uint32_t seq,ms,offset,consumed,start,slot_epoch,wait_until;
 uint16_t capacity,count,rows,slot,crc,sent;
 uint16_t bg_rssi_q4,bg_noise_q4,bg_glitch_q4;
 uint8_t state,flags,channel,profile,wide;
 uint8_t quiet,hit;
 bool enabled,stop,triggered,bg_ready,active;
} RtPa5Record;
typedef size_t (*RtRecWrite)(void *,const uint8_t *,size_t);
unsigned rt_rec_capacity(size_t bytes);
void rt_rec_begin(RtPa5Record *,uint8_t *,size_t,uint32_t);
void rt_rec_arm(RtPa5Record *,uint8_t *,size_t,uint32_t);
bool rt_rec_event(RtPa5Record *,uint32_t,uint16_t,uint16_t,uint16_t);
bool rt_rec_block(RtPa5Record *,uint8_t *,const uint16_t *);
void rt_rec_slot(RtPa5Record *,uint8_t *,uint32_t);
void rt_rec_bk(RtPa5Record *,uint8_t *,uint32_t,unsigned,uint32_t,uint16_t);
void rt_rec_seal(RtPa5Record *,uint8_t);
bool rt_rec_drain(RtPa5Record *,const uint8_t *,RtRecWrite,void *);
#endif
