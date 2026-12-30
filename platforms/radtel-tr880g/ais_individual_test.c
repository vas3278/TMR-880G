#include "ais_smart.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void){
 static RtAisStore store;RtAisSmart s={.store=&store};
 uint8_t owner[2][RT_AIS_WINDOW_SLOTS];
 store.records[0].mmsi=1234567;store.records[1].mmsi=9876543;
 rt_ais_smart_reserve(&s,1234567,0,100,2,0);
 rt_ais_smart_reserve(&s,1234567,0,120,1,0);
 rt_ais_smart_reserve(&s,1234567,1,130,3,0);
 rt_ais_smart_reserve(&s,9876543,1,131,1,0);
 rt_ais_smart_project(&s,2350,owner);
 assert(owner[0][0]==1&&owner[0][20]==1&&owner[1][30]==1&&owner[1][31]==2);
 rt_ais_smart_project(&s,4600,owner);
 assert(owner[0][0]==1&&!owner[0][20]&&owner[1][30]==1&&!owner[1][31]);
 rt_ais_smart_reserve(&s,1234567,0,4600,0,2300);
 rt_ais_smart_project(&s,4650,owner);assert(!owner[0][0]);
 rt_ais_smart_project(&s,6900,owner);assert(owner[0][0]==1);
 /* Natural record memset during eviction cannot leave a prediction for the new MMSI. */
 memset(&store.records[0],0,sizeof store.records[0]);store.records[0].mmsi=2222222;
 rt_ais_smart_project(&s,6901,owner);
 for(unsigned q=0;q<2;q++)for(unsigned k=0;k<RT_AIS_WINDOW_SLOTS;k++)assert(!owner[q][k]);
 rt_ais_smart_reserve(&s,2222222,0,7000,0,15);
 rt_ais_smart_project(&s,7010,owner);assert(owner[0][5]==1);
 rt_ais_smart_project(&s,7016,owner);assert(!owner[0][0]);
 rt_ais_smart_reset(&s);assert(s.store==&store&&!s.cursor_valid);
 puts("PASS individual SOTDMA occurrences, expiry, new slot, record eviction and reset");
}
