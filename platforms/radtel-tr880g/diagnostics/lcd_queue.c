#include "lcd_queue.h"
#include <string.h>
enum {FREE,RENDER,READY,FLIGHT};
static int valid(lcdq_rect r){return r.w&&r.h&&r.x<LCDQ_W&&r.y<LCDQ_H&&r.w<=LCDQ_W-r.x&&r.h<=LCDQ_H-r.y;}
void lcdq_init(lcdq *q,lcdq_bus b,lcdq_render render,void *ctx){
 memset(q,0,sizeof *q);q->bus=b;q->render=render;q->ctx=ctx;q->active=-1;q->priority=-1;
 #ifdef RT_AIS_LIVE
 q->work_id[0]=q->work_id[1]=-1;
#endif
 if(!b.start||!b.poll||!render)q->fault=-1;
}
int lcdq_submit(lcdq *q,unsigned id,lcdq_rect r,const void *model,size_t n){
 if(q->fault)return q->fault;
 if(id>=LCDQ_ZONES||!valid(r)||n>LCDQ_MODEL||(n&&!model))return -1;
 lcdq_zone *z=&q->zone[id];uint8_t data[LCDQ_MODEL]={0};
 if(n)memcpy(data,model,n);
 if(z->gen&&(z->rect.x!=r.x||z->rect.y!=r.y||z->rect.w!=r.w||z->rect.h!=r.h))return -2;
 if(z->gen&&!memcmp(z->model,data,sizeof data))return 0;
 if(q->dirty&(1u<<id))q->coalesced++;
 z->rect=r;memcpy(z->model,data,sizeof data);if(!++z->gen)z->gen=1;
 q->dirty|=1u<<id;
 /* Snapshot a whole zone revision at its first strip. Do not restart a
    partly rendered zone on every producer update: that could starve it.
    Subsequent submissions only replace the pending latest value. */
 return 0;
}
static int choose(lcdq *q){
 /* Zone zero is reserved for initial full scene; complete its ordered strips
    before updates to overlapping detail zones. Remaining zones round-robin. */
 if(q->dirty&1u){
#ifdef RT_AIS_LIVE
  if(q->work_id[0]>=0)return q->work_id[0];
#endif
  return 0;
 }
 #ifdef RT_AIS_LIVE
 if(q->work_id[1]>=0)return q->work_id[1];
#endif
 if(q->priority>0&&(q->dirty&(1u<<(unsigned)q->priority)))return q->priority;
#ifdef RT_AIS_LIVE
 if(q->work_id[0]>=0)return q->work_id[0];
#endif
 for(unsigned i=0;i<LCDQ_ZONES-1;i++){
  unsigned k=1+(q->rr+i)%(LCDQ_ZONES-1);
  if(q->dirty&(1u<<k)){q->rr=k%(LCDQ_ZONES-1);return (int)k;}
 }
 return -1;
}
int lcdq_service(lcdq *q,uint32_t now){
 if(q->fault)return q->fault;
 if(q->active>=0){
  int e=q->bus.poll(q->bus.ctx,now);
  if(e<0)return q->fault=e;
  if(e>0){lcdq_slot *s=&q->slot[q->active];q->bytes+=(uint32_t)s->rect.w*s->rect.h*2u;q->strips++;s->state=FREE;q->active=-1;}
 }
 /* A READY slot is always older than any RENDER slot. Only one of each
    can exist. Never start another transaction before SPI has drained. */
 if(q->active<0)for(unsigned i=0;i<2;i++)if(q->slot[i].state==READY){
  lcdq_slot *s=&q->slot[i];
  int e=q->bus.start(q->bus.ctx,s->rect,s->pixels,(size_t)s->rect.w*s->rect.h*2u,now);
  if(e<0)return q->fault=e;
  s->state=FLIGHT;q->active=(int)i;break;
 }
 int render=-1,free_slot=-1;
 for(unsigned i=0;i<2;i++){
  if(q->slot[i].state==RENDER)render=(int)i;
  else if(q->slot[i].state==FREE)free_slot=(int)i;
 }
 /* At most one prepared stripe in addition to the active one. */
 if(render<0&&free_slot>=0&&q->dirty){
  for(unsigned i=0;i<2;i++)if(q->slot[i].state==READY)return 0;
  int id=choose(q);
  if(id>=0){
   lcdq_zone *z=&q->zone[id];lcdq_slot *s=&q->slot[free_slot];
   #ifdef RT_AIS_LIVE
   unsigned wi=q->work_id[0]==id?0u:q->work_id[1]==id?1u:id==q->priority?1u:0u;
   uint8_t *work=q->work_model[wi];
   if(!z->work_gen)q->work_id[wi]=id;
#else
   uint8_t *work=z->work_model;
#endif
   if(!z->work_gen){z->work_gen=z->gen;memcpy(work,z->model,LCDQ_MODEL);z->next=0;}
   s->zone=(unsigned)id;s->gen=z->work_gen;s->rect=z->rect;s->rect.y+=z->next;
   unsigned rem=z->rect.h-z->next,limit=lcdq_strip_rows(s->rect.w);
   s->rect.h=(uint16_t)(rem>limit?limit:rem);
   memcpy(s->model,work,LCDQ_MODEL);s->rows=0;s->state=RENDER;render=free_slot;
   z->next+=s->rect.h;
   if(z->next==z->rect.h){if(z->work_gen==z->gen)q->dirty&=~(1u<<id);z->work_gen=0;z->next=0;
#ifdef RT_AIS_LIVE
    q->work_id[wi]=-1;
#endif
   }
  }
 }
 if(render>=0){
  lcdq_slot *s=&q->slot[render];
  q->render(q->ctx,s->zone,s->model,s->rect,s->rect.y+s->rows,s->pixels+2u*s->rect.w*s->rows);
  if(++s->rows==s->rect.h)s->state=READY;
 }
 return 0;
}
unsigned lcdq_pending(const lcdq *q){
 unsigned n=0;uint32_t d=q->dirty;while(d){d&=d-1;n++;}
 for(unsigned i=0;i<2;i++)if(q->slot[i].state!=FREE)n++;
 return n;
}

void lcdq_priority(lcdq *q,unsigned id){q->priority=id>0&&id<LCDQ_ZONES?(int)id:-1;}

