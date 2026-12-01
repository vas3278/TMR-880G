#include "platform_io.h"
#include <assert.h>
static uint32_t clock_us(void *p){(void)p;return 0;}
static TrKey keys(void *p,uint8_t *raw){(void)p;*raw=0;return KNONE;}
static unsigned battery(void *p){(void)p;return 5;}
static bool flag(void *p){(void)p;return false;}
static void byte(void *p,uint8_t v){(void)p;(void)v;}
static bool page(void *p,unsigned n,const uint8_t d[128]){(void)p;(void)n;(void)d;return true;}
static bool rd(void *p,uint32_t a,uint8_t *d,size_t n){(void)p;(void)a;(void)d;(void)n;return false;}
static bool wr(void *p,uint32_t a,const uint8_t *d,size_t n){(void)p;(void)a;(void)d;(void)n;return false;}
static void mute(void *p,bool v){(void)p;(void)v;}
static bool tune(void *p,uint32_t f,TrMod m){(void)p;(void)f;(void)m;return false;}
static bool sample(void *p,TrProbeSample *s){(void)p;(void)s;return false;}
static bool start(void *p,unsigned i,TrPower w){(void)p;(void)i;(void)w;return false;}
static void stop(void *p){(void)p;}
int main(void){
 TrPlatformIO p={.clock_us=clock_us,.poll_keys=keys,.battery_level=battery,.tx_inhibit=flag,.backlight=byte,.led=byte,.display_page=page,.storage_read=rd,.storage_write=wr,.rx={mute,tune,sample,0,0},.tx={0,start,flag,stop}};
 assert(!tr_platform_ready(0));assert(tr_platform_ready(&p));
 p.tx.stop=0;assert(!tr_platform_ready(&p));return 0;
}
