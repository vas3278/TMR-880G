#include "diag_tft.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
typedef struct {unsigned calls,bytes;uint8_t first[4],second[4];} fixture;
static int cmd(void *ctx,uint8_t c,const uint8_t *b,size_t n){fixture *f=ctx;f->calls++;if(c==0x2a){assert(n==4);memcpy(f->first,b,4);}else if(c==0x2b){assert(n==4);memcpy(f->second,b,4);}else assert(c==0x2c&&!n);return 0;}
static int pixels(void *ctx,const uint8_t *b,size_t n){fixture *f=ctx;assert(n<=128&&!(n%2));for(size_t i=0;i<n;i+=2)assert(b[i]==0xf8&&b[i+1]==0);f->bytes+=(unsigned)n;return 0;}
int main(void){fixture f={0};assert(!diag_tft_solid(cmd,pixels,&f,0,0,240,320,0xf800));assert(f.calls==3&&f.bytes==153600);assert(f.first[2]==0&&f.first[3]==239&&f.second[2]==1&&f.second[3]==63);assert(diag_tft_window(cmd,&f,239,319,2,1)<0);assert(f.calls==3);assert(!diag_tft_window(cmd,&f,7,23,11,13));assert(f.first[1]==7&&f.first[3]==17&&f.second[1]==23&&f.second[3]==35);puts("PASS: portrait bounds, portrait axis windows, RGB565 byte order and full fill");}
