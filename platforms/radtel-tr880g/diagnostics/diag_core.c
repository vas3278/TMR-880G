#include "diag_core.h"
#include <string.h>
int diag_key(uint16_t mask) {
    static const uint8_t code[16]={1,4,7,14,2,5,8,0,3,6,9,15,10,11,12,13};
    if (!mask || (mask & (mask-1u))) return -1;
    for (unsigned i=0;i<16;i++) if (mask==(1u<<i)) return code[i];
    return -1;
}
static int hex(char c) {
    if(c>='0' && c<='9') return c-'0';
    if(c>='A' && c<='F') return c-'A'+10;
    if(c>='a' && c<='f') return c-'a'+10;
    return -1;
}
int diag_nmea(diag_gps *g,const char *s,size_t n,uint32_t ms) {
    size_t i=1, end=0; unsigned sum=0;
    while(n && (s[n-1]=='\r'||s[n-1]=='\n')) n--;
    if(n<5 || s[0]!='$') goto bad;
    for(;i<n && s[i]!='*';i++){ if(s[i]==',' && !end) end=i; sum^=(unsigned char)s[i]; }
    if(i+3!=n || !end || end<2 || end>15) goto bad;
    int a=hex(s[i+1]), b=hex(s[i+2]);
    if(a<0||b<0||sum!=(unsigned)(a*16+b)) goto bad;
    g->valid++;
    for(unsigned k=0;k<DIAG_NMEA_TYPES;k++){
        diag_rate *r=&g->rate[k];
        if(!r->count){memcpy(r->name,s+1,end-1);r->name[end-1]=0;r->count=1;r->last_ms=ms;return 1;}
        if(strlen(r->name)==end-1 && !memcmp(r->name,s+1,end-1)){
            uint32_t d=ms-r->last_ms;
            if(r->count==1||d<r->min_ms)r->min_ms=d;
            if(d>r->max_ms)r->max_ms=d;
            r->total_ms+=d;r->last_ms=ms;r->count++;return 1;
        }
    }
    g->overflow++;return 0;
bad: g->invalid++;return -1;
}
