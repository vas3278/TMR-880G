#include "ais_cal.h"
#include "ais_cal_ref.h"
#include "ais_bits.h"
#include <string.h>
#define ANCHOR_END (AIS_CAL_ANCHOR_FIRST+AIS_CAL_ANCHOR_N-1u)
#define BEGIN 8u
#define END (AIS_CAL_SYMBOLS-8u)
#define N (END-BEGIN)
#define PERIOD 1280
#define TRIALS 54u
#define BLIND_TRIALS 12u
_Static_assert(AIS_CAL_ANCHOR_N==RT_AIS_CAL_ANCHOR_N,"anchor storage");
_Static_assert(AIS_CAL_SYMBOLS*5u+64u<RT_AIS_TRACE_N,"capture fits scratch");
enum {SEARCH,PEAK,COLLECT,FIT};
static void search_reset(RtAisCal*c){
 memset(c->sum,0,sizeof c->sum);memset(c->sq,0,sizeof c->sq);
 memset(c->pos,0,sizeof c->pos);memset(c->fill,0,sizeof c->fill);
 c->started=false;c->state=SEARCH;c->peak_score=0;c->anchor_ready=c->noise_valid=false;
}
bool rt_ais_cal_searching(const RtAisCal*c){return c->state==SEARCH;}
void rt_ais_cal_reset(RtAisCal*c,bool clear){
 search_reset(c);c->trial=0;c->best_score=0;
 if(clear){memset(c->row,0,sizeof c->row);c->level=0;c->table=false;}
 memset(c->crc_hits,0,sizeof c->crc_hits);c->crc_other=false;
}
void rt_ais_cal_crc_mode(RtAisCal*c,bool enabled,const TrAisBandSettings *f){
 uint8_t level=c->level;
 rt_ais_cal_reset(c,true);c->level=level;c->crc_mode=enabled;c->crc_budget=RT_AIS_CRC_BUDGET;
 c->crc_filter=tr_ais_filter_valid(f)?*f:tr_ais_defaults().band[1];
}
static uint16_t score(int64_t dot,int64_t e,int64_t ref_e){
 if(e<=0||ref_e<=0)return 0;
 int64_t s=1000*dot*dot/(e*ref_e);
 return (uint16_t)(s>1000?1000:s);
}
static uint16_t anchor(RtAisCal*c,unsigned p,uint16_t x){
 unsigned i=c->pos[p];uint16_t old=c->fill[p]==AIS_CAL_ANCHOR_N?c->hist[p][i]:0;
 c->hist[p][i]=x;c->sum[p]+=x-old;c->sq[p]+=(uint32_t)x*x-(uint32_t)old*old;
 if(++i==AIS_CAL_ANCHOR_N)i=0;
 c->pos[p]=(uint8_t)i;
 if(c->fill[p]<AIS_CAL_ANCHOR_N){c->fill[p]++;if(c->fill[p]<AIS_CAL_ANCHOR_N)return 0;}
 int32_t dot=0;
 for(unsigned j=0;j<AIS_CAL_ANCHOR_N;j++){
  int32_t v=c->hist[p][i];dot+=ais_cal_ref[AIS_CAL_ANCHOR_FIRST+j]>0?v:-v;
  if(++i==AIS_CAL_ANCHOR_N)i=0;
 }
 /* balanced anchor: sum(ref)==0. Compare without divide on quiet samples. */
 int64_t e=(int64_t)AIS_CAL_ANCHOR_N*c->sq[p]-(int64_t)c->sum[p]*c->sum[p];
 if(e<(int64_t)AIS_CAL_ANCHOR_N*AIS_CAL_ANCHOR_N*4)return 0;
 int64_t num=1000LL*dot*dot;uint16_t *amax=c->crc_mode?&c->crc.anchor_max:&c->row[c->level].anchor_max;
 if(num>(int64_t)*amax*e)*amax=score(dot,e,1);
 if(num<420*e)return 0;
 return score(dot,e,1);
}
void rt_ais_cal_sample(RtAisCal*c,uint16_t raw[RT_AIS_TRACE_N],uint32_t k,uint16_t x){
 if(!c->enabled||c->state==FIT||(c->crc_mode&&c->crc.completed>=RT_AIS_CRC_MAX_SCANS))return;
 raw[k%RT_AIS_TRACE_N]=x;
 if(!c->started){c->first=k;c->started=true;}
 if(c->state==COLLECT){
  if((int32_t)(k-c->finish)>=0){c->state=FIT;c->trial=0;c->best_score=0;c->blind_score=0;c->blind_phase=64;c->blind_period=1284;memset(c->crc_hits,0,sizeof c->crc_hits);c->crc_other=false;}
  return;
 }
 if(k-c->first<2u)return;
 uint16_t f=(uint16_t)((x+raw[(k-1u)%RT_AIS_TRACE_N]+raw[(k-2u)%RT_AIS_TRACE_N])/3u);
 uint16_t s=anchor(c,k%5u,f);
 /* Need history for the entire known packet, not only the anchor. */
 if(k-c->first<ANCHOR_END*5u+16u)return;
 if(c->state==SEARCH&&s>=420u){
  c->peak=k-1u;c->peak_score=s;c->deadline=k+12u;c->state=PEAK;
 }else if(c->state==PEAK){
  if(s>c->peak_score){c->peak=k-1u;c->peak_score=s;}
  if((int32_t)(k-c->deadline)>=0){
   c->finish=c->peak+(AIS_CAL_SYMBOLS-1u-ANCHOR_END)*5u+20u;
   c->state=COLLECT;c->anchor_ready=true;
  }
 }
}
/* Relative Q8 offset from anchor center. Use relative arithmetic rather than
 * an overflowing absolute Q8 clock; raw buffer indexing uses epoch samples. */
static int32_t sample(const uint16_t*raw,uint32_t peak,int32_t offset){
 int32_t i=offset/256,frac=offset%256;
 if(frac<0){i--;frac+=256;}
 uint32_t at=peak+(uint32_t)i;
 int32_t a=raw[at%RT_AIS_TRACE_N],b=raw[(at+1u)%RT_AIS_TRACE_N];
 return a+((b-a)*frac+128)/256-2048;
}
static int32_t position(unsigned j,int phase,int period){
 return ((int32_t)j-(int32_t)ANCHOR_END)*period+phase;
}
static uint16_t fit(const RtAisCal*c,const uint16_t*raw,int phase,int period){
 int32_t sx=0,sy=0,sxy=0;int64_t sq=0;
 for(unsigned j=BEGIN;j<END;j++){
  int32_t x=sample(raw,c->peak,position(j,phase,period)),y=ais_cal_ref[j];
  sx+=x;sy+=y;sxy+=x*y;sq+=(int64_t)x*x;
 }
 int64_t dot=sxy-(int64_t)sx*sy/N,e=sq-(int64_t)sx*sx/N,ref_e=N-(int64_t)sy*sy/N;
 return score(dot,e,ref_e);
}
/* Train a regularized 5-tap linear discriminator on even symbols, evaluate
 * sign on the held-out odd symbols. No replacement of live decoder bits. */
static void analyze(RtAisCal*c,const uint16_t*raw){
 RtAisCalRow*r=&c->row[c->level];
 if(c->best_score<350u){if(r->rejected<100000u)r->rejected++;return;}
 if(r->count>=10000u)return;
 int32_t sums[5]={0},cross[5]={0},sumy=0,n=0;
 int64_t xx[5][5]={{0}};
 int32_t plus=0,minus=0,np=0,nm=0;
 for(unsigned j=BEGIN;j<END;j++){
  int q=position(j,c->best_phase,c->best_period),y=ais_cal_ref[j];
  int x=sample(raw,c->peak,q);
  if(y>0){plus+=x;np++;}else{minus+=x;nm++;}
  if(j&1u)continue;
  int32_t v[5];
  for(unsigned i=0;i<5;i++){v[i]=sample(raw,c->peak,q+((int)i-2)*256);sums[i]+=v[i];cross[i]+=v[i]*y;}
  for(unsigned i=0;i<5;i++)for(unsigned k=i;k<5;k++)xx[i][k]+=(int64_t)v[i]*v[k];
  sumy+=y;n++;
 }
 int32_t hi=plus/np,lo=minus/nm,dc=(hi+lo)/2;bool inverse=hi<lo,prev=false;
 unsigned errors=0;
 for(unsigned j=BEGIN;j<END;j++){
  bool level=(sample(raw,c->peak,position(j,c->best_phase,c->best_period))>=dc)!=inverse;
  if(j>BEGIN&&((level==prev)!=(ais_cal_ref[j]==ais_cal_ref[j-1u])))errors++;
  prev=level;
 }
 float m[5][6],diag=0;
 for(unsigned i=0;i<5;i++){
  for(unsigned k=0;k<5;k++){
   int64_t v=i<=k?xx[i][k]:xx[k][i];
   m[i][k]=(float)(v-(int64_t)sums[i]*sums[k]/n);
  }
  diag+=m[i][i];m[i][5]=(float)(cross[i]-(int64_t)sums[i]*sumy/n);
 }
 /* 1% diagonal regularization, avoid singular nearly constant input. */
 float ridge=diag*.002f+1.f;
 for(unsigned i=0;i<5;i++)m[i][i]+=ridge;
 for(unsigned i=0;i<5;i++){
  float d=m[i][i];if(d<1.f)d=1.f;
  for(unsigned k=i;k<6;k++)m[i][k]/=d;
  for(unsigned j=0;j<5;j++)if(j!=i){
   float t=m[j][i];for(unsigned k=i;k<6;k++)m[j][k]-=t*m[i][k];
  }
 }
 float norm=0;for(unsigned i=0;i<5;i++)norm+=m[i][5]<0?-m[i][5]:m[i][5];
 int32_t taps[5]={0};unsigned hold=0,hold_n=0;
 if(norm>0.00000001f){
  for(unsigned i=0;i<5;i++)taps[i]=(int32_t)(m[i][5]*1000.f/norm*(inverse?-1.f:1.f));
  /* Centered fitted intercept: compare held-out symbols to the real sign. */
  for(unsigned j=BEGIN+1;j<END;j+=2){
   int q=position(j,c->best_phase,c->best_period);float y=(float)sumy/n;
   for(unsigned i=0;i<5;i++)y+=m[i][5]*(sample(raw,c->peak,q+((int)i-2)*256)-(float)sums[i]/n);
   hold+=(y>=0)!=(ais_cal_ref[j]>0);hold_n++;
  }
 }
 r->count++;r->dc_sum+=(uint32_t)(dc+2048);r->amp_sum+=(uint32_t)(hi>=lo?hi-lo:lo-hi)/2u;
 if(c->noise_valid){r->noise_n++;r->noise_sum+=c->noise_value;}
 r->score_sum+=c->best_score;r->bit_errors+=errors;r->bits+=N-1u;
 r->phase_sum+=c->best_phase;r->ppm_sum+=(c->best_period-PERIOD)*1000000/PERIOD;
 for(unsigned i=0;i<5;i++)r->tap_sum[i]+=taps[i];
 r->hold_errors+=hold;r->hold_symbols+=hold_n;
}
/* Same frozen capture for every hypothesis; no modification of ADC data.
 * Interpolation and filter output retain Q4 precision. */
static int32_t sample_q4(const uint16_t*raw,uint32_t peak,int32_t offset){
 int32_t i=offset/256,frac=offset%256;if(frac<0){i--;frac+=256;}
 uint32_t at=peak+(uint32_t)i;
 int32_t a=raw[at%RT_AIS_TRACE_N],b=raw[(at+1u)%RT_AIS_TRACE_N];
 return (a-2048)*16+(b-a)*frac/16;
}
static int32_t slicer(const RtAisCal*c,const uint16_t*raw,int32_t q,unsigned kind){
 if(kind==0)return sample(raw,c->peak,q)*16;
 if(kind==1)return sample_q4(raw,c->peak,q);
 if(kind==2)return (sample_q4(raw,c->peak,q-256)+sample_q4(raw,c->peak,q)+sample_q4(raw,c->peak,q+256))/3;
 int32_t sum=0;
 for(unsigned i=0;i<5;i++){
  int delta=(i==2u?62:(i==0u||i==4u?-31:0));
  int tap=c->crc_filter.tap[i]+(kind==4u?-delta:kind==5u?delta:0);
  sum+=sample_q4(raw,c->peak,q+((int)i-2)*256)*tap;
 }
 return sum/tr_ais_tap_sum(&c->crc_filter);
}
static void crc_trial(RtAisCal*c,const int32_t *v,unsigned t,int32_t dc,const uint8_t *decisions){
 RtAisBits bits={0};RtAisBitStats st={0};RtAisMessage m;bool prev=false;unsigned errors=0;
 /* Both NRZI polarities yield the identical bit stream; no duplicate trials. */
 for(unsigned j=0;j<AIS_CAL_SYMBOLS;j++){
  bool level=decisions?decisions[j]!=0:v[j]>=dc;
  if(j>BEGIN&&j<END)errors+=(level==prev)!=(ais_cal_ref[j]==ais_cal_ref[j-1u]);
  prev=level;
  uint32_t old=st.fcs_ok;int r=rt_ais_symbol_observed(&bits,level,0,&m,&st);
  if(st.fcs_ok!=old){
   if(r>0&&m.mmsi==1u&&m.type==1u&&m.fix.valid&&m.fix.lat_e7==599500000&&m.fix.lon_e7==300000000&&m.fix.sog_ckn==1230u&&m.fix.cog_cdeg==9000u)c->crc_hits[t/8u]|=(uint8_t)(1u<<(t%8u));
   else c->crc_other=true;
  }
 }
 c->crc.pending_errors[t]=(uint8_t)errors;c->crc.pending_dc[t]=dc;
}
static void crc_group(RtAisCal*c,const uint16_t *raw,unsigned group){
 int32_t v[AIS_CAL_SYMBOLS],pre=0,plus=0,minus=0,np=0,nm=0;
 unsigned kind=group%RT_AIS_CRC_SLICERS;
 int ph=group<RT_AIS_CRC_SLICERS?64:c->best_phase;
 int period=group<RT_AIS_CRC_SLICERS?1284:c->best_period;
 for(unsigned j=0;j<AIS_CAL_SYMBOLS;j++){
  v[j]=slicer(c,raw,position(j,ph,period),kind);
  if(j>=8u&&j<32u)pre+=v[j];
  if(j>=BEGIN&&j<END){if(ais_cal_ref[j]>0){plus+=v[j];np++;}else{minus+=v[j];nm++;}}
 }
 pre/=24;
 /* Exact legacy CAL integer rounding for its oracle baseline. All other
  * slicers retain fractions of an ADC count. */
 int32_t hi=plus/np,lo=minus/nm,oracle=(hi+lo)/2;
 if(kind==0){hi=plus/(np*16);lo=minus/(nm*16);oracle=((hi+lo)/2)*16;hi*=16;lo*=16;}
 int32_t blind=pre;
 for(unsigned i=0;i<4;i++){
  int32_t a=0,b=0,na=0,nb=0;
  for(unsigned j=BEGIN;j<END;j++){if(v[j]>=blind){a+=v[j];na++;}else{b+=v[j];nb++;}}
  if(!na||!nb)break;
  blind=(a/na+b/nb)/2;
 }
 c->crc.pending_shift[group]=(uint32_t)(pre>=oracle?pre-oracle:oracle-pre);
 c->crc.pending_amp[group]=(uint32_t)((hi>=lo?hi-lo:lo-hi)/2);
 crc_trial(c,v,group*3u,pre,0);crc_trial(c,v,group*3u+1u,blind,0);crc_trial(c,v,group*3u+2u,oracle,0);
}
/* Blind two-level estimates from actual samples, no reference signs.
 * A local window missing one level falls back to the global estimate. */
typedef struct {int32_t lo,hi;} Centers;
static int32_t absv(int32_t x){return x<0?-x:x;}
static Centers clusters(const int32_t*v,unsigned first,unsigned end,Centers seed){
 Centers out=seed;
 for(unsigned i=0;i<4;i++){
  int32_t a=0,b=0,na=0,nb=0,dc=(out.lo+out.hi)/2;
  for(unsigned j=first;j<end;j++){if(v[j]>=dc){a+=v[j];na++;}else{b+=v[j];nb++;}}
  if(na<3||nb<3)return seed;
  out=(Centers){b/nb,a/na};
 }
 if(out.hi-out.lo<(seed.hi-seed.lo)/4)return seed;
 return out;
}
static Centers global_clusters(const int32_t *v){
 int32_t dc=0;for(unsigned j=BEGIN;j<END;j++)dc+=v[j];dc/=(int32_t)N;
 return clusters(v,BEGIN,END,(Centers){dc,dc});
}
static void fill_symbols(const RtAisCal*c,const uint16_t*raw,int32_t*v,int ph,int period,unsigned kind){
 for(unsigned j=0;j<AIS_CAL_SYMBOLS;j++)v[j]=slicer(c,raw,position(j,ph,period),kind);
}
static void blind_fit(RtAisCal*c,const uint16_t*raw,unsigned trial){
 int ph=-128+(int)(trial%4u)*128,period=1281+(int)(trial/4u)*2;
 int32_t v[AIS_CAL_SYMBOLS];fill_symbols(c,raw,v,ph,period,3);
 Centers m=global_clusters(v);int32_t dc=(m.lo+m.hi)/2;int64_t total=0,res=0;
 for(unsigned j=BEGIN;j<END;j++){
  int32_t x=v[j]-dc,e=v[j]-(v[j]>=dc?m.hi:m.lo);
  total+=(int64_t)x*x;res+=(int64_t)e*e;
 }
 uint16_t quality=total>res?(uint16_t)((total-res)*1000/total):0;
 if(quality>c->blind_score){c->blind_score=quality;c->blind_phase=(int16_t)ph;c->blind_period=(int16_t)period;}
}
#define LOCAL_STEP 24u
#define LOCAL_N (AIS_CAL_SYMBOLS/LOCAL_STEP+1u)
static void local_centers(const int32_t*v,Centers global,unsigned width,Centers*out){
 for(unsigned i=0;i<LOCAL_N;i++){
  unsigned at=i*LOCAL_STEP;
  unsigned first=at>width/2u?at-width/2u:BEGIN,end=at+width/2u;
  if(first<BEGIN)first=BEGIN;
  if(end>END)end=END;
  out[i]=clusters(v,first,end,global);
 }
}
static Centers local_at(const Centers *m,unsigned j){
 unsigned i=j/LOCAL_STEP,k=j%LOCAL_STEP;
 return (Centers){m[i].lo+(m[i+1].lo-m[i].lo)*(int)k/(int)LOCAL_STEP,
                  m[i].hi+(m[i+1].hi-m[i].hi)*(int)k/(int)LOCAL_STEP};
}
static int32_t local_decode(const int32_t*v,const Centers*m,uint8_t*decisions,bool soft){
 uint8_t path[AIS_CAL_SYMBOLS];int32_t costs[2]={0,0},dc_sum=0;
 Centers last=local_at(m,0);
 for(unsigned j=0;j<AIS_CAL_SYMBOLS;j++){
  Centers now=local_at(m,j);int32_t levels[2]={now.lo,now.hi},prior[2]={last.lo,last.hi};
  int32_t dc=(now.lo+now.hi)/2;dc_sum+=dc;
  if(!soft){decisions[j]=v[j]>=dc;continue;}
  int32_t next[2];uint8_t from=0;
  for(unsigned b=0;b<2;b++){
   int32_t a=costs[0],z=costs[1];
   if(j){int32_t delta=v[j]-v[j-1u];
    a+=absv(delta-(levels[b]-prior[0]))/2;
    z+=absv(delta-(levels[b]-prior[1]))/2;
   }
   if(z<a){from|=(uint8_t)(1u<<b);a=z;}
   next[b]=a+absv(v[j]-levels[b]);
  }
  path[j]=from;int32_t base=next[0]<next[1]?next[0]:next[1];
  costs[0]=next[0]-base;costs[1]=next[1]-base;last=now;
 }
 if(soft){unsigned b=costs[1]<costs[0];for(unsigned j=AIS_CAL_SYMBOLS;j>0;j--){decisions[j-1u]=(uint8_t)b;b=(path[j-1u]>>b)&1u;}}
 return dc_sum/(int)AIS_CAL_SYMBOLS;
}
static void crc_new_group(RtAisCal*c,const uint16_t *raw,unsigned group,bool second){
 unsigned timing=group/3u,kind=3u+group%3u;
 unsigned g=RT_AIS_CRC_OLD_GROUPS+group,t=RT_AIS_CRC_OLD_TRIALS+group*4u;
 int ph=timing==0?64:timing==1?c->best_phase:c->blind_phase;
 int period=timing==0?1284:timing==1?c->best_period:c->blind_period;
 int32_t v[AIS_CAL_SYMBOLS];fill_symbols(c,raw,v,ph,period,kind);
 Centers global=global_clusters(v);int32_t dc=(global.lo+global.hi)/2,pre=0;
 int32_t plus=0,minus=0,np=0,nm=0;
 /* Reference only for comparative diagnostic counters, not decisions. */
 for(unsigned j=BEGIN;j<END;j++){
  if(j<32u)pre+=v[j];
  if(ais_cal_ref[j]>0){plus+=v[j];np++;}else{minus+=v[j];nm++;}
 }
 if(!second){
  c->crc.pending_shift[g]=(uint32_t)absv(pre/24-(plus/np+minus/nm)/2);
  c->crc.pending_amp[g]=(uint32_t)(absv(plus/np-minus/nm)/2);
  crc_trial(c,v,t,dc,0);
 }
 Centers local[LOCAL_N];uint8_t decisions[AIS_CAL_SYMBOLS];
 if(!second){
  local_centers(v,global,48,local);dc=local_decode(v,local,decisions,false);crc_trial(c,v,t+1u,dc,decisions);
 }else{
  local_centers(v,global,96,local);dc=local_decode(v,local,decisions,false);crc_trial(c,v,t+2u,dc,decisions);
  dc=local_decode(v,local,decisions,true);crc_trial(c,v,t+3u,dc,decisions);
 }
}
static void crc_finish(RtAisCal*c){
 RtAisCrcScan*r=&c->crc;bool any[2]={false,false},blind=false;
 if(r->completed>=RT_AIS_CRC_MAX_SCANS)return;
 r->completed++;r->score_sum+=c->best_score;r->phase_sum+=c->best_phase;r->period_sum+=c->best_period;r->blind_phase_sum+=c->blind_phase;r->blind_period_sum+=c->blind_period;r->blind_score_sum+=c->blind_score;
 for(unsigned i=0;i<RT_AIS_CRC_TRIALS;i++){
  unsigned timing,kind,threshold;rt_ais_crc_param(i,&timing,&kind,&threshold);unsigned b=kind>=3u;
  if(c->crc_hits[i/8u]&(1u<<(i%8u))){any[b]=true;r->wins[i]++;if(timing==2u)blind=true;}
  r->errors[i]+=r->pending_errors[i];r->dc_sum[i]+=r->pending_dc[i];
 }
 for(unsigned i=0;i<RT_AIS_CRC_GROUPS;i++){r->shift_sum[i]+=r->pending_shift[i];r->amp_sum[i]+=r->pending_amp[i];}
 r->best[0]=0;r->best[1]=9;
 for(unsigned i=0;i<RT_AIS_CRC_TRIALS;i++){
  unsigned timing,kind,threshold;rt_ais_crc_param(i,&timing,&kind,&threshold);unsigned b=kind>=3u,best=r->best[b];
  if(r->wins[i]>r->wins[best]||(r->wins[i]==r->wins[best]&&r->errors[i]<r->errors[best]))r->best[b]=(uint16_t)i;
 }
 r->blind_ok+=blind;r->raw_ok+=any[0];r->fir_ok+=any[1];r->either_ok+=any[0]||any[1];r->other_crc+=c->crc_other;
}
void rt_ais_cal_work(RtAisCal*c,uint16_t raw[RT_AIS_TRACE_N]){
 if(!c->enabled||c->state!=FIT)return;
 if(c->crc_mode&&c->trial>=TRIALS){
  unsigned t=c->trial-TRIALS;
  if(t<RT_AIS_CRC_OLD_GROUPS)crc_group(c,raw,t);
  else if(t<RT_AIS_CRC_OLD_GROUPS+BLIND_TRIALS)blind_fit(c,raw,t-RT_AIS_CRC_OLD_GROUPS);
  else {unsigned k=t-RT_AIS_CRC_OLD_GROUPS-BLIND_TRIALS;crc_new_group(c,raw,k/2u,(k%2u)!=0);}
  if(++c->trial==TRIALS+RT_AIS_CRC_OLD_GROUPS+2u*RT_AIS_CRC_NEW_GROUPS+BLIND_TRIALS){crc_finish(c);search_reset(c);}
  return;
 }
 /* Fixed budget: max six 224-symbol hypotheses per completed ADC half. */
 for(unsigned i=0;i<(c->crc_mode?c->crc_budget:6u)&&c->trial<TRIALS;i++,c->trial++){
  unsigned t=c->trial;int ph,period;
  if(t<45u){ph=((int)(t%9u)-4)*128;period=PERIOD+((int)(t/9u)-2)*2;}
  else{
   if(t==45u){c->refine_phase=c->best_phase;c->refine_period=c->best_period;}
   ph=c->refine_phase+((int)((t-45u)%3u)-1)*64;
   period=c->refine_period+(int)((t-45u)/3u)-1;
  }
  uint16_t s=fit(c,raw,ph,period);
  if(s>c->best_score){c->best_score=s;c->best_phase=(int16_t)ph;c->best_period=(int16_t)period;}
 }
 if(c->trial==TRIALS){
  if(!c->crc_mode){analyze(c,raw);search_reset(c);}
  else if(c->best_score<350u){c->crc.rejected++;search_reset(c);}
 }
}
