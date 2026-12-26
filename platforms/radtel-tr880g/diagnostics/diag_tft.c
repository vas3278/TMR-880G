#include "diag_tft.h"
static void pack(uint8_t *b,unsigned a,unsigned z){b[0]=(uint8_t)(a>>8);b[1]=(uint8_t)a;b[2]=(uint8_t)(z>>8);b[3]=(uint8_t)z;}
int diag_tft_window(diag_tft_cmd cmd,void *ctx,unsigned x,unsigned y,unsigned w,unsigned h){
 if(!cmd||!w||!h||x>=240||y>=320||w>240-x||h>320-y)return -1;
 uint8_t b[4];pack(b,x,x+w-1);if(cmd(ctx,0x2a,b,4))return -1;
 pack(b,y,y+h-1);if(cmd(ctx,0x2b,b,4))return -1;
 return cmd(ctx,0x2c,0,0);
}
int diag_tft_solid(diag_tft_cmd cmd,diag_tft_pixels pixels,void *ctx,unsigned x,unsigned y,unsigned w,unsigned h,uint16_t color){
 if(!pixels||diag_tft_window(cmd,ctx,x,y,w,h))return -1;
 uint8_t block[128];for(unsigned i=0;i<sizeof block;i+=2){block[i]=(uint8_t)(color>>8);block[i+1]=(uint8_t)color;}
 unsigned left=w*h;while(left){unsigned count=left>64?64:left;if(pixels(ctx,block,count*2u))return -1;left-=count;}return 0;
}
