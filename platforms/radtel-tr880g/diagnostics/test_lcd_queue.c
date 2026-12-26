#include "lcd_queue.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static lcdq q;
static struct {const uint8_t *inflight;uint8_t saved[LCDQ_BYTES];size_t n;unsigned remaining,starts,done,renders;int fail;unsigned rows[320];unsigned model_at[320];} f;
static int start(void *ctx,lcdq_rect r,const uint8_t *p,size_t n,uint32_t now){
 (void)ctx;(void)now;assert(!f.inflight&&n==(size_t)r.w*r.h*2u&&n<=LCDQ_BYTES);
 f.inflight=p;f.n=n;memcpy(f.saved,p,n);f.remaining=8;f.starts++;
 for(unsigned y=0;y<r.h;y++){f.rows[r.y+y]++;f.model_at[r.y+y]=p[2u*r.w*y];}
 return 0;
}
static int poll(void *ctx,uint32_t now){
 (void)ctx;(void)now;assert(f.inflight&&!memcmp(f.saved,f.inflight,f.n));
 if(f.fail)return -99;
 if(--f.remaining)return 0;
 f.inflight=0;f.done++;return 1;
}
static void render(void *ctx,unsigned id,const uint8_t *model,lcdq_rect r,unsigned y,uint8_t *out){
 (void)ctx;(void)id;assert(y>=r.y&&y<r.y+r.h);memset(out,model[0],r.w*2u);f.renders++;
}
static void init(void){memset(&f,0,sizeof f);lcdq_init(&q,(lcdq_bus){0,start,poll},render,0);}
static int step(unsigned now){unsigned n=f.renders;int e=lcdq_service(&q,now);assert(f.renders-n<=1);return e;}
static void drain(void){for(unsigned i=0;i<5000&&lcdq_pending(&q);i++)assert(!step(i));assert(!lcdq_pending(&q)&&!f.inflight);}
int main(void){
 init();uint8_t v=1;
 assert(!lcdq_submit(&q,0,(lcdq_rect){0,0,240,320},&v,1));
 assert(lcdq_submit(&q,32,(lcdq_rect){0,0,1,1},&v,1)<0);
 assert(lcdq_submit(&q,1,(lcdq_rect){239,0,2,1},&v,1)<0);
 drain();assert(q.bytes==153600&&q.strips==(320u+lcdq_strip_rows(240)-1u)/lcdq_strip_rows(240)&&f.renders==320);
 for(unsigned i=0;i<320;i++)assert(f.rows[i]==1&&f.model_at[i]==1);
 assert(!lcdq_submit(&q,0,(lcdq_rect){0,0,240,320},&v,1)&&!lcdq_pending(&q));
 /* Latest pending model, fixed geometry, update during DMA. */
 init();lcdq_rect r={7,10,12,9};
 assert(!lcdq_submit(&q,1,r,&v,1));
 for(unsigned i=0;i<10;i++){assert(!step(i));}
 assert(f.inflight);
 for(unsigned i=2;i<30;i++){v=(uint8_t)i;assert(!lcdq_submit(&q,1,r,&v,1));assert(!step(i+5));}
 drain();for(unsigned y=10;y<19;y++)assert(f.model_at[y]==29);
 assert(q.coalesced>0&&q.strips>=2&&q.strips<30);
 assert(lcdq_submit(&q,1,(lcdq_rect){0,0,1,1},&v,1)<0);
 /* Small TX/RX indicator can overtake queued large zones, but never
    mutate the active buffer. Initial background still goes first. */
 init();v=7;
 assert(!lcdq_submit(&q,1,(lcdq_rect){0,40,240,68},&v,1));
 assert(!step(0));assert(!step(1));assert(!step(2));assert(!step(3));assert(!step(4));
 for(unsigned i=5;!f.inflight&&i<=LCDQ_ROWS;i++)assert(!step(i));
 assert(f.inflight);
 v=9;assert(!lcdq_submit(&q,25,(lcdq_rect){184,0,56,12},&v,1));lcdq_priority(&q,25);
 for(unsigned i=5;i<60&&!f.rows[11];i++)assert(!step(i));
 assert(f.rows[11]&&f.model_at[11]==9&&f.rows[107]==0);
 drain();
 /* A 16x16 RSSI is one transaction, even with the old 1920-byte buffer.
    It need not start at a global 16-row screen boundary. */
 init();v=3;assert(!lcdq_submit(&q,16,(lcdq_rect){40,76,16,16},&v,1));
 drain();assert(q.strips==1&&q.bytes==512&&f.renders==16);
 v=10;assert(!lcdq_submit(&q,16,(lcdq_rect){40,76,16,16},&v,1));
 drain();assert(q.strips==2&&q.bytes==1024&&f.renders==32);
 /* Fault must freeze live buffer; never render or launch again. */
 init();assert(!lcdq_submit(&q,2,(lcdq_rect){0,0,4,4},&v,1));
 for(unsigned i=0;i<5;i++)assert(!step(i));
 assert(f.inflight);f.fail=1;assert(step(6)==-99);
 unsigned starts=f.starts,renders=f.renders;
 assert(step(7)==-99&&f.starts==starts&&f.renders==renders);
 assert(lcdq_submit(&q,3,r,&v,1)==-99);
 puts("PASS: async full frame, one-row work bound, immutable DMA buffer, fixed zones, latest coalescing and fault freeze");
}

