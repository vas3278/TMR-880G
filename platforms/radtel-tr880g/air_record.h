#ifndef RT_AIR_RECORD_H
#define RT_AIR_RECORD_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "../../triple/air_settings.h"
#define RT_AIR_BLOCK 128u
#define RT_AIR_HEADER 58u
#define RT_AIR_BK_BYTES 16u
#define RT_AIR_TIMER_HZ 75000000u
#define RT_AIR_REGS 12u
enum {AIR_IDLE,AIR_WAIT,AIR_CAPTURE,AIR_EXPORT,AIR_DONE,AIR_ERROR};
enum {AIR_GAP=1,AIR_ADC_ERROR=2,AIR_TIMEOUT=4,AIR_STOP=8};
typedef struct {
 uint8_t header[RT_AIR_HEADER];
 uint32_t offset,ms;
 uint16_t capacity,count,step,rows,rate,divider,seq,sent,batch,crc,last_row;
 uint8_t state,flags;
 bool stop;
} RtAirRecord;
typedef size_t (*RtAirWrite)(void*,const uint8_t*,size_t);
unsigned rt_air_capacity(size_t,unsigned step);
void rt_air_begin(RtAirRecord*,uint8_t*,size_t,const TrAirSettings*,uint16_t divider,
                  const uint16_t regs[RT_AIR_REGS],uint32_t ms);
bool rt_air_block(RtAirRecord*,uint8_t*,const uint16_t*);
void rt_air_reg(RtAirRecord*,uint8_t*,unsigned row,unsigned index,uint32_t sample,uint16_t);
void rt_air_seal(RtAirRecord*,uint8_t);
bool rt_air_drain(RtAirRecord*,uint8_t*,RtAirWrite,void*);
#endif

