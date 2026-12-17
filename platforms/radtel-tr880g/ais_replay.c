/* Offline host tool only. Signed 16-bit little-endian discriminator, 48 kHz. */
#include "ais_demod.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>
#include <inttypes.h>
int main(int argc,char**argv){
 if(argc!=2){fprintf(stderr,"usage: %s capture.s16le (48000 samples/s)\n",argv[0]);return 2;}
 FILE*fp=fopen(argv[1],"rb");if(!fp){perror(argv[1]);return 2;}
 RtAisDemod d;rt_ais_demod_reset(&d);RtAisMessage m;
 uint64_t n=0,clipped=0,frames=0;int min=32767,max=-32768;double sum=0,sq=0;
 int a,b;
 while((a=fgetc(fp))!=EOF){
  b=fgetc(fp);if(b==EOF){fprintf(stderr,"odd PCM length\n");fclose(fp);return 2;}
  unsigned word=(unsigned)a|((unsigned)b<<8);int x=word>=32768?(int)word-65536:(int)word;
  if(x<min)min=x;
  if(x>max)max=x;
  if(x==-32768||x==32767)clipped++;
  sum+=x;sq+=(double)x*x;n++;
  if(rt_ais_demod_sample(&d,(int16_t)x,(uint32_t)(n/48),&m)>0){
   frames++;printf("FRAME sample=%" PRIu64 " type=%u mmsi=%09" PRIu32 " position=%u sog_valid=%u cog_valid=%u\n",n,m.type,m.mmsi,m.fix.valid,m.sog_valid,m.cog_valid);
  }
 }
 if(ferror(fp)||!n){fclose(fp);return 2;}fclose(fp);
 double dc=sum/n,rms=sqrt(fmax(0,sq/n-dc*dc));
 printf("SUMMARY samples=%" PRIu64 " frames=%" PRIu64 " rejected_hypotheses=%" PRIu32 " min=%d max=%d dc=%.3f ac_rms=%.3f clipped=%" PRIu64 "\n",n,frames,d.bad,min,max,dc,rms,clipped);
 return 0;
}
