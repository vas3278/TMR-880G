/* Link-only integration harness. No hardware access.
 * Reset_Handler deliberately traps; the harness is retained for linkage only.
 * No validated board startup, GPIO or RF control. NEVER flash this ELF. */
#include "../../triple/integration.h"
#include "../../triple/platform_io.h"
#include "../../triple/loop.h"
#include "../../triple/rx_store.h"
#include <stdint.h>
#include "navigation.h"
#include "survival.h"
extern uint32_t _stack_top;
void Reset_Handler(void);
static void fault(void){for(;;){}}
__attribute__((section(".vectors"),used))
const uintptr_t vectors[16]={(uintptr_t)&_stack_top,(uintptr_t)Reset_Handler,
 (uintptr_t)fault,(uintptr_t)fault,(uintptr_t)fault,(uintptr_t)fault,(uintptr_t)fault,
 0,0,0,0,(uintptr_t)fault,(uintptr_t)fault,0,(uintptr_t)fault,(uintptr_t)fault};
static TrRuntime runtime;
static RtNav nav;
static RtSurvival survival;
static TrLoop loop;
static TrDisplayView view;
static uint8_t frame[8][128],record[64];
static volatile uint32_t result;
static void mute(void *p,bool m){(void)p;(void)m;}
static bool tune(void *p,uint32_t hz,TrMod mod){(void)p;(void)hz;(void)mod;return false;}
static bool sample(void *p,TrProbeSample *s){(void)p;(void)s;return false;}
static bool tx_start(void *p,unsigned i,TrPower power){(void)p;(void)i;(void)power;return false;}
static bool tx_active(void *p){(void)p;return false;}
static void tx_stop(void *p){(void)p;}
/* -u rt880g_link_check retains this function without executing it on reset. */
void rt880g_link_check(void){
 TRIPLE_InitOnce();tr_runtime_init(&runtime);tr_loop_init(&loop,0);
 const TrRxIO rx={.mute=mute,.tune=tune,.sample=sample};
 const TrTxIO tx={.start=tx_start,.active=tx_active,.stop=tx_stop};
 uint32_t us=result+1000u;tr_loop_clock(&loop,us);
 tr_runtime_tick_tx(&runtime,&gTriple,&rx,&tx,us,loop.ms,KNONE,0,true);
 tr_runtime_view(&runtime,&gTriple,loop.ms,0,&view);
 tr_display(frame,&view);tr_store_encode(record,&gTriple,0);
 rt_nav_init(&nav);RtFix fix={.valid=true,.ms=us};rt_nav_own(&nav,&fix);
 rt_nav_mark(&nav,us);RtTarget target={.mmsi=123456789,.fix=fix};rt_nav_ingest(&nav,&target,us);
 rt_nav_select(&nav,target.mmsi,us);RtSolution sol;rt_nav_solution(&nav,us,&sol);
 uint8_t rank[RT_NAV_CAP];unsigned count=rt_nav_rank(&nav,us,rank);
 rt_survival_enter(&survival,us);RtSurvPolicy policy=rt_survival_policy(&survival,us,false,false,true);
 result=us+(frame[0][0]^record[0])+sol.distance_m+count+policy.display_sleep;
}
void Reset_Handler(void){for(;;){}}
