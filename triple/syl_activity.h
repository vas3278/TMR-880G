#ifndef TR_SYL_ACTIVITY_H
#define TR_SYL_ACTIVITY_H
#include <stdint.h>
#include <stdbool.h>
typedef struct {uint32_t last,first,until;unsigned prev;uint8_t hits;bool valid;} TrSylActivity;
static inline bool tr_syl_activity(TrSylActivity *a,bool candidate,bool available,unsigned mean,unsigned span,unsigned threshold,uint32_t us){
 if(!candidate){*a=(TrSylActivity){0};return false;}
 if(!available)return false;
 if(a->valid&&us-a->last>700000u)*a=(TrSylActivity){0};
 unsigned delta=mean>a->prev?mean-a->prev:a->prev-mean;
 bool event=span>=threshold||(a->valid&&delta>=threshold);
 if(a->hits&&us-a->first>700000u)a->hits=0;
 if(event){if(!a->hits)a->first=us;if(a->hits<2)a->hits++;if(a->hits>=2){a->until=us+800000u;a->first=us;}}
 a->valid=true;a->last=us;a->prev=mean;
 return a->until!=0&&(int32_t)(a->until-us)>0;
}
#endif
