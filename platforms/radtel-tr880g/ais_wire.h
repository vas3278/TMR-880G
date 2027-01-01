#ifndef RT_AIS_WIRE_H
#define RT_AIS_WIRE_H
#include <stdint.h>
/* Caller validates the message length/type before extracting fields.
 * n <= 32; read exactly the bytes touched by the field. */
static inline uint32_t rt_ais_wire_bits(const uint8_t*p,unsigned at,unsigned n){
 p+=at/8u;unsigned off=at%8u;uint32_t v=0;
 while(n){
  unsigned take=8u-off;if(take>n)take=n;
  v=(v<<take)|((uint32_t)(*p++>>(8u-off-take))&((1u<<take)-1u));
  n-=take;off=0;
 }
 return v;
}
/* Reflected CRC-16/CCITT, same polynomial 0x8408 and initial 0xffff.
 * Algebraic byte update (no LUT, no 8-step loop). */
static inline uint16_t rt_ais_crc_byte(uint16_t c,uint8_t v){
 uint8_t x=(uint8_t)(c^v);x^=(uint8_t)(x<<4);
 return (uint16_t)((c>>8)^((uint16_t)x<<8)^((uint16_t)x<<3)^(x>>4));
}
#endif
