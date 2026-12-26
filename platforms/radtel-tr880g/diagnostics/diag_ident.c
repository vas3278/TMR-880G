#include "diag_ident.h"
#include <string.h>
size_t diag_ident_request(ident_kind kind,uint8_t *out,size_t cap){
 static const uint8_t ubx[]={0xB5,0x62,0x0A,0x04,0,0,0x0E,0x34};
 if(kind==IDENT_UBLOX){if(cap<sizeof ubx)return 0;memcpy(out,ubx,sizeof ubx);return sizeof ubx;}
 const char *body=kind==IDENT_PMTK?"PMTK605":kind==IDENT_QUECTEL?"PQTMVERNO":0;
 if(!body)return 0;
 size_t n=strlen(body);if(cap<n+6)return 0;
 unsigned cs=0;out[0]='$';for(size_t i=0;i<n;i++){out[i+1]=(uint8_t)body[i];cs^=out[i+1];}
 static const char hex[]="0123456789ABCDEF";
 out[n+1]='*';out[n+2]=(uint8_t)hex[cs>>4];out[n+3]=(uint8_t)hex[cs&15];out[n+4]='\r';out[n+5]='\n';return n+6;
}
