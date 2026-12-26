#ifndef TR_V3_FLASH_LAYOUT_H
#define TR_V3_FLASH_LAYOUT_H
#include <stdint.h>
#include <stdbool.h>
#define TR_V3_SECTOR 4096u
/* Physical addresses, NOT logical EEPROM addresses. Standalone Triple owns
 * four sectors in the unused tail of bank 0 of pinned upstream 83bb4dc1.
 * Upstream live config ends at 0x00A178 (exclusive); calibration is physical
 * 0x010000, NOT logical 0xB000. Do not enable multiboot with this layout. */
#define TR_V3_SETTINGS_A 0x00B000u
#define TR_V3_SETTINGS_B 0x00C000u
#define TR_V3_USERS_A 0x00D000u
#define TR_V3_USERS_B 0x00E000u
#define TR_V3_OWNED_BEGIN 0x00B000u
#define TR_V3_OWNED_END   0x00F000u
#define TR_V3_CAL_BEGIN   0x010000u
#define TR_V3_SETTINGS_BYTES 64u
#define TR_V3_OWNER_BYTES 16u
#define TR_V3_OWNER_OFFSET (TR_V3_SECTOR-TR_V3_OWNER_BYTES)
_Static_assert(TR_V3_SETTINGS_A==TR_V3_OWNED_BEGIN,"settings start");
_Static_assert(TR_V3_SETTINGS_B==TR_V3_SETTINGS_A+TR_V3_SECTOR,"settings overlap");
_Static_assert(TR_V3_USERS_A==TR_V3_SETTINGS_B+TR_V3_SECTOR,"users overlap");
_Static_assert(TR_V3_USERS_B==TR_V3_USERS_A+TR_V3_SECTOR,"users overlap");
_Static_assert(TR_V3_USERS_B+TR_V3_SECTOR==TR_V3_OWNED_END,"end");
_Static_assert(TR_V3_OWNED_BEGIN>=0x00B000u&&TR_V3_OWNED_END<=TR_V3_CAL_BEGIN,"protected sectors");
static inline bool tr_v3_flash_range(uint32_t a,uint32_t n){
 const uint32_t bases[]={TR_V3_SETTINGS_A,TR_V3_SETTINGS_B,TR_V3_USERS_A,TR_V3_USERS_B};
 if(!n||n>TR_V3_SECTOR)return false;
 for(unsigned i=0;i<4;i++)if(a>=bases[i]&&a-bases[i]<=TR_V3_SECTOR-n)return true;
 return false;
}
#endif
