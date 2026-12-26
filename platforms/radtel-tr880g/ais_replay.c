/* Offline host tool only. Signed 16-bit little-endian discriminator, 48 kHz. */
#include "ais_demod.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>
#include <inttypes.h>
#include <string.h>
int main(int argc,char**argv){
 if(argc<2||argc>4){fprintf(stderr,"usage: %s capture.s16le [adaptive|adaptive-long|baseline|both|slow|fast] [hint_sample]\n",argv[0]);return 2;}
 FILE*fp=fopen(argv[1],"rb");if(!fp){perror(argv[1]);return 2;}
 RtAisDemod d;rt_ais_demod_reset(&d);RtAisMessage m;
 if(argc>=3){if(!strcmp(argv[2],"adaptive"))d.baseline_disabled=true;else if(!strcmp(argv[2],"adaptive-long")){d.baseline_disabled=true;d.short_disabled=true;}else if(!strcmp(argv[2],"slow")){d.baseline_disabled=true;d.agile_disabled=true;}else if(!strcmp(argv[2],"fast")){d.baseline_disabled=true;d.slow_disabled=true;}else if(!strcmp(argv[2],"baseline"))d.adaptive_disabled=true;else if(strcmp(argv[2],"both"))return 2;}
 uint32_t hint=argc==4?(uint32_t)strtoul(argv[3],0,10):0;
 uint64_t n=0,clipped=0,frames=0;int min=32767,max=-32768;double sum=0,sq=0;
 int a,b;
 while((a=fgetc(fp))!=EOF){
  b=fgetc(fp);if(b==EOF){fprintf(stderr,"odd PCM length\n");fclose(fp);return 2;}
  unsigned word=(unsigned)a|((unsigned)b<<8);int x=word>=32768?(int)word-65536:(int)word;
  if(x<min)min=x;
  if(x>max)max=x;
  if(x==-32768||x==32767)clipped++;
  sum+=x;sq+=(double)x*x;n++;
  if(argc==4&&n==hint)rt_ais_demod_hint(&d,(uint32_t)n);
  if(rt_ais_demod_sample(&d,(int16_t)x,(uint32_t)(n/48),&m)>0){
   frames++;printf("FRAME sample=%" PRIu64 " type=%u mmsi=%09" PRIu32 " position=%u sog_valid=%u cog_valid=%u lat_e7=%" PRId32 " lon_e7=%" PRId32 " sog_ckn=%u cog_cdeg=%u\n",n,m.type,m.mmsi,m.fix.valid,m.sog_valid,m.cog_valid,m.fix.lat_e7,m.fix.lon_e7,m.fix.sog_ckn,m.fix.cog_cdeg);
  }
 }
 if(ferror(fp)||!n){fclose(fp);return 2;}fclose(fp);
 double dc=sum/n,rms=sqrt(fmax(0,sq/n-dc*dc));
 printf("SYNC preambles=%" PRIu32 " assisted=%" PRIu32 " hints=%" PRIu32 " adaptive_frames=%" PRIu32 " baseline_frames=%" PRIu32 "\n",d.preambles,d.assisted_preambles,d.modem_hints,d.adaptive_frames,d.baseline_frames);
 printf("ACQUISITION short=%" PRIu32 " candidates=%" PRIu32 "\n",d.short_preambles,d.candidates);
 printf("PATH slow=%" PRIu32 " fast=%" PRIu32 " delta=%" PRIu32 "\n",d.slow_frames,d.agile_frames,d.delta_frames);
 printf("HDLC flags=%" PRIu32 " closed=%" PRIu32 " format_bad=%" PRIu32 " fcs_bad=%" PRIu32 " fcs_ok=%" PRIu32 " payload_bad=%" PRIu32 " overflow=%" PRIu32 " no_flag=%" PRIu32 " timeout=%" PRIu32 "\n",d.bit_stats.flags,d.bit_stats.closed,d.bit_stats.format_bad,d.bit_stats.fcs_bad,d.bit_stats.fcs_ok,d.bit_stats.payload_bad,d.bit_stats.overflow,d.bit_stats.no_flag,d.bit_stats.timeout);
 printf("SUMMARY samples=%" PRIu64 " frames=%" PRIu64 " rejected_hypotheses=%" PRIu32 " min=%d max=%d dc=%.3f ac_rms=%.3f clipped=%" PRIu64 "\n",n,frames,d.bad,min,max,dc,rms,clipped);
 return 0;
}

