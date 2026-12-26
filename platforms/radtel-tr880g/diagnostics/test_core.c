#include "diag_core.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
int main(void){
    const int expected[]={1,4,7,14,2,5,8,0,3,6,9,15,10,11,12,13};
    for(unsigned i=0;i<16;i++)assert(diag_key(1u<<i)==expected[i]);
    assert(diag_key(0)==-1 && diag_key(3)==-1 && diag_key(0x1111)==-1);
    diag_gps g={0};
    const char *s="$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W*6A";
    assert(diag_nmea(&g,s,strlen(s),100)==1);
    assert(diag_nmea(&g,s,strlen(s),1100)==1);
    assert(diag_nmea(&g,s,strlen(s),2105)==1);
    assert(g.rate[0].count==3 && g.rate[0].min_ms==1000 && g.rate[0].max_ms==1005 && g.rate[0].total_ms==2005);
    assert(diag_nmea(&g,"$GPRMC,X*00",11,2200)==-1);
    assert(g.valid==3 && g.invalid==1);
    puts("PASS: 16 keyboard masks, invalid masks, NMEA checksum and intervals");
}
