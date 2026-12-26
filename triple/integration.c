#include "integration.h"
#include "plans.h"
#include "squelch.h"
TrSquelch gTripleSquelch[TR_COUNT];
TrState gTriple;
void TRIPLE_InitOnce(void)
{
    static bool initialized;
    if (!initialized) {
        tr_init(&gTriple);
        initialized = tr_install_builtin_plans(&gTriple);
    }
}
