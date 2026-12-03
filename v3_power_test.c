#include "../platforms/uvk6-v3/power.h"
#include <assert.h>
int main(void){
 const unsigned ref[]={50,90,174};
 assert(tr_v3_power_reference(75,0)==50);
 assert(tr_v3_power_reference(120,1)==90);
 assert(tr_v3_power_reference(150,2)==174);
 assert(tr_v3_power_reference(250,2)==254);
 assert(tr_v3_power_target(145625000u,0,ref)==51);
 assert(tr_v3_power_target(145625000u,1,ref)==90);
 assert(tr_v3_power_target(145625000u,2,ref)==164);
 assert(tr_v3_power_target(156300000u,0,ref)==41);
 assert(tr_v3_power_target(156300000u,1,ref)==66);
 assert(tr_v3_power_target(156300000u,2,ref)==174);
 for(uint32_t f=137000000u;f<174000000u;f+=100000u){
  unsigned a=tr_v3_power_target(f,0,ref),b=tr_v3_power_target(f,1,ref),c=tr_v3_power_target(f,2,ref);
  assert(a<=b&&b<=c&&c<=ref[2]);
 }
 return 0;
}
