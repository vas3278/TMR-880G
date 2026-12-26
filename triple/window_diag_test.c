#include "window_diag.h"
#include <assert.h>
int main(void){
 TrWindowDiag d={0};tr_wd_start(&d,UINT32_MAX-500u,156800000,0,2,3,1,10,20,2,1,650);
 assert(d.head==28&&d.ring[0]==0x57&&d.ring[1]==0x83);
 uint16_t crc=0xffff;for(unsigned i=0;i<26;i++)crc=tr_wd_crc(crc,d.ring[i]);assert(d.ring[26]==(uint8_t)crc&&d.ring[27]==crc>>8);
 tr_wd_sample(&d,(TrProbeSample){511,65535,127,255},127,true,499,3);
 assert(d.len==8&&d.samples[0]==255&&d.samples[1]==255&&d.samples[2]==255&&d.samples[3]==255&&d.samples[4]==255&&d.samples[5]==255&&d.samples[7]==127);
 tr_wd_sample(&d,(TrProbeSample){0},0,false,2499,0);assert(d.len==20&&d.samples[15]==255&&d.samples[16]==208&&d.samples[17]==7);
 tr_wd_end(&d,2499,1,0,0);assert(!d.capture&&!d.len);
 unsigned head=d.head;uint8_t p[255]={0};assert(tr_wd_packet(&d,4,p,255));assert(!tr_wd_packet(&d,4,p,255));assert(d.drops==1&&d.head==((head+265)&511));
 TrWindowDiag e={0};tr_wd_event(&e,0x12345678,2,WD_MUTE);assert(e.head==16&&e.ring[2]==4&&e.ring[3]==6&&e.ring[8]==0x78&&e.ring[12]==2&&e.ring[13]==WD_MUTE);
 return 0;
}
