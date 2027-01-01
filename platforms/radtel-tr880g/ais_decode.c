#include "ais_wire.h"
#include "ais_decode.h"
#include <string.h>
static int32_t signbits(const uint8_t*p,unsigned at,unsigned n){uint32_t v=rt_ais_wire_bits(p,at,n);uint32_t sign=1u<<(n-1u);return (int32_t)(v^sign)-(int32_t)sign;}
static int32_t coord_e7(int32_t v){return (v/3)*50+(v%3)*50/3;}
static void getname(const uint8_t*p,unsigned at,char*out){unsigned n=0;for(;n<20;n++){unsigned c=rt_ais_wire_bits(p,at+6*n,6);if(!c)break;out[n]=(char)(c<32?c+64:c);}while(n&&out[n-1]==' ')n--;out[n]=0;}
static void dimensions(const uint8_t*p,unsigned at,RtAisMessage*m){
 unsigned a=rt_ais_wire_bits(p,at,9),b=rt_ais_wire_bits(p,at+9,9),c=rt_ais_wire_bits(p,at+18,6),d=rt_ais_wire_bits(p,at+24,6);
 m->length_m=(uint16_t)((a+b)|((a==511||b==511)?0x8000u:0));
 m->beam_m=(uint8_t)((c+d)|((c==63||d==63)?0x80u:0));
}
int rt_ais_decode(const uint8_t*p,size_t n,uint32_t now,RtAisMessage*m){
 if(!p||!m||n<38||n>1008)return -1;
 memset(m,0,sizeof *m);m->type=(uint8_t)rt_ais_wire_bits(p,0,6);m->mmsi=rt_ais_wire_bits(p,8,30);
 if(!m->mmsi||m->mmsi>999999999)return -1;
 unsigned t=m->type,a;
 if(t>=1&&t<=3){if(n!=168)return -1;a=50;}
 else if(t==18||t==19){if(n!=(t==18?168u:312u))return -1;a=46;}
 else if(t==4||t==11||t==21||t==27){
  if((t==21?(n<272||n>360):n!=(t==27?96u:168u)))return -1;
  unsigned at=t==21?164u:t==27?44u:79u;
  unsigned w=t==27?18u:28u;
  int32_t lon=signbits(p,at,w),lat=signbits(p,at+w,w-1);
  /* Type 27 uses 1/600 degree, normal positions 1/600000 degree. */
  int32_t scale=t==27?1000:1;lon*=scale;lat*=scale;
  m->position=true;m->fix.ms=now;
  m->fix.valid=lon>=-108000000&&lon<=108000000&&lat>=-54000000&&lat<=54000000;
  if(m->fix.valid){m->fix.lon_e7=coord_e7(lon);m->fix.lat_e7=coord_e7(lat);}
  m->fix.sog_ckn=m->fix.cog_cdeg=UINT16_MAX;
  if(t==21){
   getname(p,43,m->name);m->named=true;m->aton_type=(uint8_t)rt_ais_wire_bits(p,38,5);
   m->virtual_aid=rt_ais_wire_bits(p,269,1)!=0;
   if(!m->virtual_aid)dimensions(p,219,m);
  }
  if(t==27){unsigned speed=rt_ais_wire_bits(p,79,6),course=rt_ais_wire_bits(p,85,9);
   m->sog_valid=speed<63;m->cog_valid=course<360;
   if(m->sog_valid)m->fix.sog_ckn=(uint16_t)(speed*100);
   if(m->cog_valid)m->fix.cog_cdeg=(uint16_t)(course*100);
   m->fix.motion_valid=m->sog_valid&&(m->cog_valid||speed==0);
  }
  return 1;
 }
 else if(t==5){if(n<420||n>424)return -1;getname(p,112,m->name);m->named=true;m->ship_type=(uint8_t)rt_ais_wire_bits(p,232,8);dimensions(p,240,m);return 1;}
 else if(t==24){
  if(n<40)return -1;
  unsigned part=rt_ais_wire_bits(p,38,2);
  if(part==0){if(n!=160&&n!=168)return -1;getname(p,40,m->name);m->named=true;return 1;}
  if(part==1){if(n!=168)return -1;m->ship_type=(uint8_t)rt_ais_wire_bits(p,40,8);
   /* Auxiliary craft use the dimension field for the mothership MMSI. */
   if(m->mmsi/10000000u!=98u)dimensions(p,132,m);
   return 1;}
  return 0;
 }
 else return 0;
 unsigned speed=rt_ais_wire_bits(p,a,10),course=rt_ais_wire_bits(p,a+66,12);
 int32_t lon=signbits(p,a+11,28),lat=signbits(p,a+39,27);
 m->position=true;m->fix.ms=now;
 m->fix.valid=lon>=-108000000&&lon<=108000000&&lat>=-54000000&&lat<=54000000;
 if(m->fix.valid){m->fix.lon_e7=coord_e7(lon);m->fix.lat_e7=coord_e7(lat);}
 m->sog_valid=speed<1022;m->cog_valid=course<3600;
 m->fix.sog_ckn=m->sog_valid?(uint16_t)(speed*10):UINT16_MAX;
 m->fix.cog_cdeg=m->cog_valid?(uint16_t)(course*10):UINT16_MAX;
 m->fix.motion_valid=m->sog_valid&&(m->cog_valid||speed==0);
 if(t==19){getname(p,143,m->name);m->named=true;m->ship_type=(uint8_t)rt_ais_wire_bits(p,263,8);dimensions(p,271,m);}
 return 1;
}
static int hex(char c){if(c>='0'&&c<='9')return c-'0';if(c>='A'&&c<='F')return c-'A'+10;if(c>='a'&&c<='f')return c-'a'+10;return -1;}
static int armor(char c){if(c>='0'&&c<='W')return c-'0';if(c>=96&&c<='w')return c-96+40;return -1;}
static int unpack(const char*s,unsigned n,unsigned fill,uint32_t now,RtAisMessage*m){
 uint8_t p[126]={0};if(!n||n>168||fill>5||n*6<=fill)return -1;
 for(unsigned i=0;i<n;i++){int a=armor(s[i]);if(a<0)return -1;for(unsigned j=0;j<6;j++){unsigned k=i*6+j;if(k<n*6-fill&&((unsigned)a>>(5-j)&1u))p[k/8]|=(uint8_t)(1u<<(7-k%8));}}
 if(fill&&((unsigned)armor(s[n-1])&((1u<<fill)-1)))return -1;
 return rt_ais_decode(p,n*6-fill,now,m);
}
static int parse(RtAisNmea*s,uint32_t now,RtAisMessage*m){
 char*p=s->line,*star=strchr(p,'*');if(!star||strlen(star)!=3)return -1;
 int h=hex(star[1]),l=hex(star[2]);unsigned sum=0;for(char*q=p+1;q<star;q++)sum^=(unsigned char)*q;
 if(h<0||l<0||sum!=(unsigned)(16*h+l))return -1;
 *star=0;char*f[7];f[0]=p;unsigned nf=1;
 for(char*q=p;*q;q++)if(*q==','){if(nf==7)return -1;*q=0;f[nf++]=q+1;}
 if(nf!=7||strlen(f[0])!=6||strcmp(f[0]+3,"VDM"))return 0;
 if(strlen(f[1])!=1||strlen(f[2])!=1||strlen(f[3])>1||strlen(f[4])!=1||strlen(f[6])!=1)return -1;
 int total=f[1][0]-'0',num=f[2][0]-'0',fill=f[6][0]-'0';char seq=f[3][0],ch=f[4][0];unsigned len=(unsigned)strlen(f[5]);
 if(total<1||total>9||num<1||num>total||fill<0||fill>5||!len||len>168||(ch!='A'&&ch!='B')||(seq&&(seq<'0'||seq>'9'))||(num<total&&fill))return -1;
 for(unsigned i=0;i<len;i++)if(armor(f[5][i])<0)return -1;
 if(total==1)return unpack(f[5],len,(unsigned)fill,now,m);
 RtAisPart*a=&s->part[ch=='B'];
 if(num==1){memset(a,0,sizeof *a);a->total=(uint8_t)total;a->next=1;a->seq=seq;a->ms=now;a->talker[0]=f[0][1];a->talker[1]=f[0][2];}
 if(a->total!=total||a->next!=num||a->seq!=seq||a->talker[0]!=f[0][1]||a->talker[1]!=f[0][2]||now-a->ms>5000||a->len+len>168){a->total=0;return -1;}
 memcpy(a->data+a->len,f[5],len);a->len=(uint8_t)(a->len+len);a->next++;
 if(num<total)return 0;
 a->total=0;return unpack(a->data,a->len,(unsigned)fill,now,m);
}
int rt_ais_nmea_byte(RtAisNmea*s,uint8_t c,uint32_t now,RtAisMessage*m){
 if(c=='!'){s->len=1;s->line[0]='!';return 0;}if(!s->len)return 0;
 if(c=='\r'||c=='\n'){s->line[s->len]=0;s->len=0;int r=parse(s,now,m);if(r>0)s->ok++;if(r<0)s->bad++;return r;}
 if(c<32||c>126||s->len>=82){s->len=0;s->bad++;return -1;}s->line[s->len++]=(char)c;return 0;
}
bool rt_ais_fcs_ok(const uint8_t*p,size_t n){
 if(!p||n<7||n>128)return false;
 uint16_t crc=0xffff;
 for(size_t i=0;i<n;i++)crc=rt_ais_crc_byte(crc,p[i]);
 return crc==0xf0b8;
}
int rt_ais_frame(const uint8_t*p,size_t n,uint32_t now,RtAisMessage*m){
 if(!rt_ais_fcs_ok(p,n))return -1;
 return rt_ais_decode(p,(n-2)*8,now,m);
}
