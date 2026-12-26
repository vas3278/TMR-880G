#include "diag_learn.h"
void diag_learn_begin(diag_learn *l,uint64_t eligible,uint64_t baseline){l->eligible=eligible;l->baseline=baseline;l->changed=0;l->returned=0;l->active=1;}
void diag_learn_sample(diag_learn *l,uint64_t level){if(!l->active)return;uint64_t diff=(level^l->baseline)&l->eligible;l->changed|=diff;l->returned|=l->changed&~diff;}
int diag_learn_result(const diag_learn *l,unsigned *pin,unsigned *active_level){
 if(!l->active||!l->changed)return 0;
 if(l->changed&(l->changed-1))return -1;
 if(l->returned!=l->changed)return 0;
 for(unsigned i=0;i<64;i++)if(l->changed==(UINT64_C(1)<<i)){*pin=i;*active_level=!(l->baseline&l->changed);return 1;}
 return 0;
}
