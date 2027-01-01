/* Production AIS monitor. Included by native TFT renderer to reuse its
 * stripe renderer, font, immutable Ui models and common voice cards. */
static RtAisPolicy policy(void){return (RtAisPolicy){30,2,500};}
static void distance(char *s,size_t n,uint32_t m){
 if(m==UINT32_MAX){snprintf(s,n,"--");return;}
 if(m<1000)snprintf(s,n,"%lum",(unsigned long)m);
 else{unsigned q=m/185u+(m%185u>=93u);if(q>9990u)snprintf(s,n,">999NM");else if(q>=1000u)snprintf(s,n,"%uNM",q/10);else snprintf(s,n,"%u.%uNM",q/10,q%10);}
}
/* AIS type code categories, compact enough for the native 10-glyph value. */
static const char *ship_type_name(unsigned t){
 switch(t){
  case 30:return "FISHING";case 31:case 32:return "TOWING";
  case 33:return "DREDGING";case 34:return "DIVING";case 35:return "MILITARY";
  case 36:return "SAILING";case 37:return "PLEASURE";case 50:return "PILOT";
  case 51:return "SAR";case 52:return "TUG";case 53:return "PORT";
  case 54:return "POLLUTION";case 55:return "LAW ENF";case 58:return "MEDICAL";case 59:return "NONCOMBAT";
 }
 if(t>=20&&t<30)return "WIG";
 if(t>=40&&t<50)return "HSC";
 if(t>=60&&t<70)return "PASSENGER";
 if(t>=70&&t<80)return "CARGO";
 if(t>=80&&t<90)return "TANKER";
 if(t>=90&&t<100)return "OTHER";
 return 0;
}
static const char *aton_name(unsigned t){
 static const char *const names[32]={
  0,"REF POINT","RACON","OFFSHORE",0,"LIGHT","SECT LIGHT","LEAD FRONT",
  "LEAD REAR","N CARD B","E CARD B","S CARD B","W CARD B","PORT B","STBD B",
  "PREF PRT B","PREF STB B","ISOL DNG B","SAFE WTR B","SPECIAL B",
  "N CARD F","E CARD F","S CARD F","W CARD F","PORT F","STBD F",
  "PREF PRT F","PREF STB F","ISOL DNG F","SAFE WTR F","SPECIAL F","LIGHT VSL"
 };
 return t<32?names[t]:0;
}
static const char *object_type(const RtAisRecord*r){
 if(r->emergency){unsigned p=r->mmsi/1000000u;if(p==970)return "SART";if(p==972)return "MOB";if(p==974)return "EPIRB";}
 if(r->aton)return r->virtual_aid?"VIRT ATON":"ATON";
 if(r->base)return "BASE";
 return ship_type_name(r->ship_type);
}
static void ship_dimensions(char*s,size_t n,const RtAisRecord*r){
 unsigned l=r->length_m&0x7fffu,b=r->beam_m&0x7fu;
 const char *ls=r->length_m&0x8000u?"+":"",*bs=r->beam_m&0x80u?"+":"";
 if(l&&b)snprintf(s,n,"%u%sx%u%s",l,ls,b,bs);
 else if(l)snprintf(s,n,"L %u%s",l,ls);
 else if(b)snprintf(s,n,"B %u%s",b,bs);
}
#ifdef RT_AIS_UNIFIED
static void closing_speed(char*s,size_t n,int cms){
 int mmin=(cms*3+(cms>=0?2:-2))/5;
 snprintf(s,n,"%+dm/min",mmin);
}
#endif
static const char *category(const RtAisRecord*r,const RtAisRow*a){
 if(a->flags&1){unsigned p=r->mmsi/1000000;return p==970?"SART":p==972?"MOB":"EPIRB";}
 return a->flags&2?"XING":a->flags&4?"CPA":a->flags&8?"NEAR":"";
}
static unsigned direction(const RtAisStore*s,const RtAisView*v,const RtAisRow*a,bool north){
 if(!a->bearing_valid)return 255;
 unsigned d=a->bearing_cdeg;
 if(!north&&v->own_motion&&s->own.sog_ckn>=100&&s->own.cog_cdeg<36000)d=(d+36000-s->own.cog_cdeg)%36000;
 return ((d+1125u)/2250u)%16u;
}
static void target_model(Ui*m,const RtAisStore*s,const RtAisView*v,unsigned index,bool north){
 memset(m,0,sizeof *m);m->kind=UI_AIS_ROW;m->bg=AIS_BG;m->fg=AIS_MUTED;m->cursor=255;
 if(index>=v->count)return;
 const RtAisRow*a=&v->rows[v->order[index]];const RtAisRecord*r=&s->records[a->slot];
 m->fg=ais_color(a->flags);m->cursor=(uint8_t)direction(s,v,a,north);
 if(r->name[0])snprintf(m->line1,24,"%.20s",r->name);else snprintf(m->line1,24,"%09lu",(unsigned long)r->mmsi);
 /* "stale" also covers contacts which have never supplied a valid fix. */
 bool have_fix=rt_fix_valid(&r->fix);
 if(a->stale&&!r->emergency){
  m->fg=AIS_MUTED;
  if(r->name[0])snprintf(m->line2,sizeof m->line2,"%09lu  %s",(unsigned long)r->mmsi,have_fix?"OLD":"NO POS");
  else copy(m->line2,have_fix?"OLD POSITION":"NO POSITION");
  return;
 }
 char metric[10]="",dist[10],speed[8]="--kn";if(a->sog_valid)snprintf(speed,sizeof speed,"%u.%ukn",a->sog_ckn/100u,a->sog_ckn%100u/10u);
 if(have_fix)distance(dist,sizeof dist,a->distance_m);else memcpy(dist,"NO POS",7);
 if(a->flags&1){unsigned minutes=a->first_age_ms/60000u;if(minutes>999)snprintf(metric,sizeof metric,">999m");else snprintf(metric,sizeof metric,"%um",minutes);}
 else if(a->flags&2){unsigned minutes=(unsigned)a->xing_min;snprintf(metric,sizeof metric,"%um",minutes);}
 else if(a->flags&4)distance(metric,sizeof metric,(uint32_t)fminf(a->cpa_m,UINT32_MAX-1u));
 /* 16-glyph data field plus compact separators, leaving room for bearing/OLD.
    Keep category, speed and distance; long risk metric remains in detail. */
 const char*cat=category(r,a);
 if(strlen(cat)+strlen(metric)+strlen(speed)+strlen(dist)+2u>18u&&a->sog_valid)
  snprintf(speed,sizeof speed,"%ukn",(a->sog_ckn+50u)/100u);
 if(strlen(cat)+strlen(metric)+strlen(speed)+strlen(dist)+2u>18u)metric[0]=0;
 if(*cat)snprintf(m->line2,sizeof m->line2,"%.5s%.7s %.7s %.6s",cat,metric,speed,dist);
 else snprintf(m->line2,sizeof m->line2,"%s %s",speed,dist);
 if(a->stale&&have_fix){m->fg=EDIT_EDGE;/* last-known alarm, never live */m->kind=UI_AIS_ROW;m->strength=1;}
}
static int live_footer(RtTmrUi*u,RtTmrAis*a,bool paused){
 Ui m={0};m.bg=AIS_BG;m.fg=AIS_MUTED;m.kind=UI_AIS_EMPTY;
 #ifdef RT_AIS_UNIFIED
 if(u->ais_rx_off){
  copy(m.line1,"AIS RX OFF");
  if(submit(5,(lcdq_rect){0,AIS_Y,RT_UI_W,RT_UI_TARGET_H},&m))return -1;
  memset(m.line1,0,sizeof m.line1);memset(m.line2,0,sizeof m.line2);
  return submit(29,(lcdq_rect){0,(uint16_t)(AIS_Y+RT_UI_TARGET_H),RT_UI_W,RT_UI_TARGET_H},&m);
 }
 #endif
 if(a&&paused)rt_ais_analyze(&a->store,u->now,policy(),&a->analysis);
 for(unsigned row=0;row<2;row++){
  memset(&m,0,sizeof m);m.bg=AIS_BG;m.fg=AIS_MUTED;m.kind=UI_AIS_EMPTY;
  if(a&&row<a->analysis.count)target_model(&m,&a->store,&a->analysis,row,a->north_up);
  else if(row==0){
#ifdef RT_AIS_UNIFIED
  copy(m.line1,"NO AIS TARGETS");copy(m.line2,u->ais_fault||(a&&a->fault)?"AIS ERROR":u->ais_diag?"AIS DIAG":u->ais_paused?"AIS PAUSE":"AUTO RX");
#else
  copy(m.line1,paused?"AIS PAUSE":"NO AIS TARGETS");copy(m.line2,paused?"VOICE RX/TX":"");
#endif
  }
  if(paused){m.bg=BG;if(m.fg==AIS_MUTED)m.fg=MUTED;if(m.fg==AIS_ALARM)m.fg=TX_RED;}
  if(submit(row?29:5,(lcdq_rect){0,(uint16_t)(AIS_Y+row*RT_UI_TARGET_H),RT_UI_W,RT_UI_TARGET_H},&m))return -1;
 }
 return 0;
}
static void point(float x,float y,float radius,uint8_t*px,uint8_t*py){
 *px=(uint8_t)lroundf(plot.cx+plot.radius*x/radius);*py=(uint8_t)lroundf(plot.cy-plot.radius*y/radius);
}
static void rotate(float*x,float*y,float c,float s){float a=*x,b=*y;*x=a*c-b*s;*y=a*s+b*c;}
static bool plot_add(PlotMark m){
 PlotMark *old=&plot.m[plot.count++];
 bool changed=old->x!=m.x||old->y!=m.y||old->ex!=m.ex||old->ey!=m.ey||
   old->flags!=m.flags||old->marker!=m.marker||old->path!=m.path||old->stale!=m.stale;
 *old=m;return changed;
}
static void make_plot(const RtAisView*v,const RtAisStore*store,float radius,float t,bool course,uint32_t selected,void (*service)(void)){
 float c=1,s=0;if(course){float angle=store->own.cog_cdeg*0.0001745329252f;rt_nav_sincos(angle,&s,&c);}
 unsigned old_count=plot.count;bool changed=false;plot.count=0;
 if(!v->own_fix){if(old_count)plot.generation++;return;}
 PlotMark own={.marker=true};point(0,0,radius,&own.x,&own.y);
 if(isfinite(t)&&v->own_motion&&(v->own_vx||v->own_vy)){float x=0,y=0,ex=v->own_vx*t,ey=v->own_vy*t;rotate(&ex,&ey,c,s);if(rt_ais_clip(radius,&x,&y,&ex,&ey)){own.path=true;point(ex,ey,radius,&own.ex,&own.ey);}}
 changed|=plot_add(own);
 for(unsigned i=0;i<v->count;i++){
  if(service&&!(i&3u))service();
  const RtAisRow*a=&v->rows[i];if(!a->position)continue;
  float x=a->x,y=a->y;rotate(&x,&y,c,s);
  if(x*x+y*y>radius*radius)continue;
  const RtAisRecord*r=&store->records[a->slot];
  PlotMark m={.flags=a->flags,.stale=a->stale,.marker=1};
  if(r->stationary)m.marker=3;
  else if(r->cog_valid&&r->fix.cog_cdeg<36000){
   unsigned d=(r->fix.cog_cdeg+36000u-(course?store->own.cog_cdeg:0))%36000u;
   m.flags|=(uint8_t)((((d+1125u)/2250u)%16u)<<4);m.marker=2;
  }
  if(a->mmsi==selected)m.marker|=128;
  float ex=a->x+a->vx*t,ey=a->y+a->vy*t;rotate(&ex,&ey,c,s);
  float qx=x,qy=y;
  if(!r->stationary&&a->motion&&!a->stale&&isfinite(t)&&(a->vx||a->vy)&&rt_ais_clip(radius,&qx,&qy,&ex,&ey)){m.path=true;point(ex,ey,radius,&m.ex,&m.ey);}
  point(x,y,radius,&m.x,&m.y);changed|=plot_add(m);
 }
 if(changed||old_count!=plot.count)plot.generation++;
}
/* Two 16px rows, independent battery zone, no condensed status font. */
#define AIS_LIST_Y RT_UI_LIST_Y
#define AIS_LIST_H RT_UI_LIST_H
static int live_header(RtTmrUi*u,RtTmrAis*a){
 static const TrDisplayView empty={.tx=-1,.rx=-1};
 u->ais_store=a;
 return status_rows(u,u->radio_view?u->radio_view:&empty,false,true,false,true);
}
#ifndef RT_AIS_UNIFIED /* superseded by the common STATUS menu */
static int live_stats(RtTmrUi*u,RtTmrAis*a){
 if(live_header(u,a))return -1;
 Ui m={0};m.bg=AIS_BG;m.fg=WHITE;
 m.kind=5;snprintf(m.line1,24,"AIS SQL %u",a->settings.sql);m.fg=SELECT_EDGE;
 if(submit(2,(lcdq_rect){0,32,RT_UI_W,48},&m))return -1;
 m.kind=6;m.fg=WHITE;copy(m.line1,a->settings.sql==0?"OPEN":a->settings.sql==3?"OPTIMUM":a->settings.sql==9?"STRONG ONLY":"SIGNAL FILTER");
 if(submit(3,(lcdq_rect){0,84,RT_UI_W,24},&m))return -1;
#if RT_ML_SPS==4
 m.kind=8;snprintf(m.line1,24,"FAST %lu",(unsigned long)a->fast_ok);
 snprintf(m.line2,24,"RESCUE %lu",(unsigned long)a->fast_rescued);
#else
 uint64_t n=(uint64_t)a->sql_ok+a->sql_bad;
 m.kind=8;if(n){unsigned ok=(unsigned)(((uint64_t)a->sql_ok*100+n/2)/n);snprintf(m.line1,24,"OK %u%%",ok);snprintf(m.line2,24,"FAIL %u%%",100-ok);}else{copy(m.line1,"OK --%");copy(m.line2,"FAIL --%");}
#endif
 if(submit(4,(lcdq_rect){0,120,RT_UI_W,32},&m))return -1;
 m.kind=8;snprintf(m.line1,24,"CRC OK %lu",(unsigned long)a->sql_ok);snprintf(m.line2,24,"BAD %lu",(unsigned long)a->crc_bad);
 if(submit(6,(lcdq_rect){0,152,RT_UI_W,32},&m))return -1;
 snprintf(m.line1,24,"SKIP %lu",(unsigned long)a->sql_skip);snprintf(m.line2,24,"GAP %lu",(unsigned long)a->gaps);
 if(submit(7,(lcdq_rect){0,184,RT_UI_W,32},&m))return -1;
 snprintf(m.line1,24,"ABORT %lu",(unsigned long)a->decode_abort);copy(m.line2,"");
#ifdef RT_AIS_UNIFIED
#if RT_ML_SPS==4
 if(u->tmr_rx_off){
  snprintf(m.line2,24,"ML %u T%u",a->fast_attempts>99999u?99999u:(unsigned)a->fast_attempts,a->rescue_timeout>99999u?99999u:(unsigned)a->rescue_timeout);
 }else
#endif
 if(u->rx_shared){
  unsigned age=u->rx_shared->max_age_us/1000u,miss=u->rx_shared->deadline_misses;
  snprintf(m.line2,24,"TMR %ums M%u",age>9999u?9999u:age,miss>999u?999u:miss);
 }
#endif
 if(submit(11,(lcdq_rect){0,216,RT_UI_W,32},&m))return -1;
 m.kind=7;m.cursor=0;
 bool en=!u->radio_view||u->radio_view->language;
 copy(m.line1,en?"HOLD":"УДЕРЖ.");copy(m.line2,en?"BACK / 6":"НАЗАД/6");
 return submit(24,(lcdq_rect){0,260,RT_UI_W,44},&m);
}
 #endif
/* The same selected contact footer on both maps. Each row is a bounded
 * immutable model; column offsets do not depend on field lengths. */
static int map_footer(const RtAisStore*s,const RtAisView*v,uint32_t selected,unsigned first){
 const RtAisRow*a=0;unsigned i=rt_ais_find_selection(v,selected,first);
 if(i<v->count)a=&v->rows[v->order[i]];
 const RtAisRecord*r=a?&s->records[a->slot]:0;
 Ui m={0};m.kind=UI_AIS_FOOT;m.bg=AIS_BG;m.fg=a?ais_color(a->flags):AIS_MUTED;
 if(r){
  const char *suffix=!rt_fix_valid(&r->fix)?" NO POS":a->stale?" OLD":"";
  if(r->name[0])snprintf(m.line1,24,"%.*s%s",(int)(20u-strlen(suffix)),r->name,suffix);
  else snprintf(m.line1,24,"%09lu%s",(unsigned long)r->mmsi,suffix);
 }
 else copy(m.line1,selected?"TARGET UNAVAILABLE":"NO AIS TARGETS");
 if(submit(5,(lcdq_rect){0,252,RT_UI_W,16},&m))return -1;
 memset(m.line1,0,sizeof m.line1);memset(m.line2,0,sizeof m.line2);m.cursor=1;
 if(a&&a->sog_valid)snprintf(m.line1,24,"%u.%ukn",a->sog_ckn/100u,a->sog_ckn%100u/10u);else copy(m.line1,"--");
 snprintf(m.line2,14,"C --");if(r&&!a->stale&&r->cog_valid&&r->fix.cog_cdeg<36000)snprintf(m.line2,14,"C %03u°",r->fix.cog_cdeg/100u);
 distance(m.line2+14,14,a?a->distance_m:UINT32_MAX);
 if(submit(29,(lcdq_rect){0,268,RT_UI_W,16},&m))return -1;
 m.cursor=2;copy(m.line1,"B --");if(a&&a->bearing_valid)snprintf(m.line1,24,"B %03u°",a->bearing_cdeg/100u);
 memcpy(m.line2,"CPA ",4);distance(m.line2+4,10,a&&isfinite(a->cpa_m)?(uint32_t)a->cpa_m:UINT32_MAX);
 snprintf(m.line2+14,14,"T --");
 if(a&&isfinite(a->tcpa_min)){
  if(a->tcpa_min<1)snprintf(m.line2+14,14,"T %us",(unsigned)(a->tcpa_min*60));
  else snprintf(m.line2+14,14,"T %um",(unsigned)a->tcpa_min);
 }
 return submit(28,(lcdq_rect){0,284,RT_UI_W,16},&m);
}
/* Zone zero fills the gaps as well as clearing a scene. */
static void render_ais(void *ctx,unsigned id,const uint8_t *data,lcdq_rect r,unsigned y,uint8_t *out){
 if(!id){for(unsigned i=0;i<r.w;i++)pixel(out,i,rt_ui_inside(r.x+i,y)?AIS_BG:0);return;}
 render(ctx,id,data,r,y,out);
}
int rt_tmr_ui_ais(RtTmrUi*u,RtTmrAis*a,unsigned first){
 bool full=false;
#ifdef RT_AIS_UNIFIED
 full=u->tmr_rx_off&&!u->ais_rx_off;
#endif
 int scene=a->page==3?17:a->page>=2?14:a->page?12:full?15:11;
#ifndef RT_AIS_UNIFIED
 if(a->stats_page)scene=13;
#endif
 if(u->scene!=scene){int e=bsp_panel_scene(render_ais,0);if(e)return e<0?e:0;bool initial=!u->scene;u->scene=scene;u->tx_known=false;u->ais_drawn=false;if(scene_background(initial))return -1;}
#ifndef RT_AIS_UNIFIED
 if(a->stats_page){a->range.down_to=RT_AIS_RANGE_AUTO;int e=live_stats(u,a);if(!e)u->ais_drawn=true;return e;}
#endif
 unsigned pending=0;bsp_panel_metrics(0,0,&pending);
 /* The diagram renderer sees one immutable snapshot until every previous
    stripe has completed. No asynchronous pointer into decoder scratch. */
 if(pending)return 0;
 void (*service)(void)=0;
#ifdef RT_AIS_UNIFIED
 service=u->work_service;
#endif
 rt_ais_analyze_service(&a->store,u->now,policy(),&a->analysis,service);
 const RtAisView*v=&a->analysis;a->list_count=v->count;
 bool outside=false;unsigned range=rt_ais_range_update(&a->range,a->scale,v,u->now,&outside);
 bool course=!a->north_up&&v->own_motion&&a->store.own.sog_ckn>=100&&a->store.own.cog_cdeg<36000;
#ifdef RT_AIS_UNIFIED
 if(u->rx_shared||u->ais_selection_mmsi){
  unsigned selected=rt_ais_find_selection(v,u->ais_selection_mmsi,first);
  if(selected<v->count){
   first=selected;u->ais_selection_index=selected;
   u->ais_selection_mmsi=v->rows[v->order[selected]].mmsi;
  }
  if(a->page==2)a->detail_mmsi=u->ais_selection_mmsi;
 }
#endif
 if(live_header(u,a))return -1;
 Ui m={0};m.kind=8;m.bg=AIS_BG;m.fg=WHITE;
 if(a->page>=2){
#ifdef RT_AIS_UNIFIED
  if(a->page==3){
   bool local=!a->rescue_mmsi;
   const RtAisRecord *r=0;
   if(!local)for(unsigned i=0;i<RT_NAV_CAP;i++)
    if(a->store.records[i].mmsi==a->rescue_mmsi){r=&a->store.records[i];break;}
   const RtFix *target=local?&a->mob:r?&r->fix:0;
   bool own=rt_fix_valid(&a->store.own)&&u->now-a->store.own.ms<=RT_FIX_AGE_MS;
   bool pos=rt_fix_valid(target),stale=!local&&pos&&u->now-target->ms>RT_TARGET_AGE_MS;
   RtSolution z;bool ok=rt_nav_fix_solution(&a->store.own,target,local,u->now,&z);
   m.kind=UI_RESCUE_TITLE;m.fg=AIS_ALARM;
   unsigned prefix=a->rescue_mmsi/1000000u;
   copy(m.line1,local?"LOCAL MOB":prefix==970?"AIS SART":prefix==972?"AIS MOB":"EPIRB");
   if(local)copy(m.line2,pos?"SAVED":"NO FIX");
   else snprintf(m.line2,24,"%09lu",(unsigned long)a->rescue_mmsi);
   if(submit(8,(lcdq_rect){0,34,RT_UI_W,43},&m))return -1;
   m.kind=UI_RESCUE_DIST;m.fg=WHITE;
   distance(m.line1,sizeof m.line1,ok?z.distance_m:UINT32_MAX);
   copy(m.line2,!pos?(local?"NO MOB POINT":"NO TARGET POS"):stale?"TARGET OLD":!own?"NO OWN GPS":"DIST");
   if(submit(9,(lcdq_rect){0,77,RT_UI_W,51},&m))return -1;
   m.kind=UI_RESCUE_ARROW;m.fg=AIS_ALARM;m.strength=ok&&z.distance_m>0;
   unsigned angle=z.relative_valid?(unsigned)((z.relative_cdeg+36000)%36000):z.bearing_cdeg;
   if(m.strength){
    float rad=angle*0.0001745329252f;
    float sn,cs;rt_nav_sincos(rad,&sn,&cs);
    m.cursor=(uint8_t)(128+(int)lroundf(100*sn));
    m.selected=(uint8_t)(128-(int)lroundf(100*cs));
   }
   copy(m.line1,m.strength?(z.relative_valid?"COG UP":"N UP"):ok?"AT POINT":"NO DIRECTION");
   if(submit(10,(lcdq_rect){0,128,RT_UI_W,118},&m))return -1;
   m.kind=UI_STATUS_ROW;m.fg=WHITE;m.cursor=m.selected=m.strength=0;
   copy(m.line1,"BRG");copy(m.line2,"--");
   if(ok&&z.distance_m)snprintf(m.line2,24,"%03u° N",z.bearing_cdeg/100u);
   if(submit(11,(lcdq_rect){0,246,RT_UI_W,19},&m))return -1;
   copy(m.line1,"CLOSE");copy(m.line2,"--");
   if(z.radial_valid)closing_speed(m.line2,sizeof m.line2,z.closing_cms);
   if(submit(12,(lcdq_rect){0,265,RT_UI_W,19},&m))return -1;
   m.fg=AIS_MUTED;
   /* Compact footer is a single ordinary status line. */
   m.kind=UI_AIS_STATUS;copy(m.line1,full?"HOLD 5 / EXIT":"HOLD RED / 5");
   int e=submit(24,(lcdq_rect){0,284,RT_UI_W,20},&m);if(!e)u->ais_drawn=true;return e;
  }
#endif
  if(!a->detail_mmsi&&v->count)a->detail_mmsi=v->rows[v->order[first<v->count?first:(unsigned)v->count-1u]].mmsi;
  const RtAisRecord *r=0;const RtAisRow *row=0;
  for(unsigned i=0;i<RT_NAV_CAP;i++)if(a->detail_mmsi&&a->store.records[i].mmsi==a->detail_mmsi){r=&a->store.records[i];break;}
  for(unsigned i=0;i<v->count;i++)if(v->rows[i].mmsi==a->detail_mmsi){row=&v->rows[i];break;}
  memset(&m,0,sizeof m);m.kind=UI_AIS_ROW;m.bg=AIS_BG;m.fg=WHITE;m.cursor=255;
  if(r){if(r->name[0]){snprintf(m.line1,24,"%.20s",r->name);snprintf(m.line2,sizeof m.line2,"MMSI %09lu",(unsigned long)r->mmsi);}
   else snprintf(m.line1,24,"MMSI %09lu",(unsigned long)r->mmsi);}
  else copy(m.line1,"TARGET UNAVAILABLE");
  if(submit(8,(lcdq_rect){0,32,RT_UI_W,40},&m))return -1;
#ifdef RT_AIS_UNIFIED
  RtSolution z;rt_nav_fix_solution(&a->store.own,r?&r->fix:0,false,u->now,&z);
#endif
  unsigned used=0;
  /* Fixed semantic order. Pack only known values; clear the unused rows
     with the same rectangles so navigating to a sparse contact leaves no ghosts. */
  for(unsigned i=0;i<13;i++){
   static const char *const labels[]={"TYPE","AID","SIZE m","AGE","POSITION","SOG","COG","DIST","BRG","CPA","TCPA","REL","CLOSE"};
   memset(&m,0,sizeof m);m.kind=UI_STATUS_ROW;m.bg=AIS_BG;m.fg=WHITE;
   copy(m.line1,labels[i]);
   switch(i){
    case 0:if(r){const char *name=object_type(r);if(name)copy(m.line2,name);else if(!r->stationary&&r->ship_type)snprintf(m.line2,sizeof m.line2,"AIS %u",r->ship_type);}break;
    case 1:if(r&&r->aton){const char *name=aton_name(r->aton_type);if(name)copy(m.line2,name);}break;
    case 2:if(r)ship_dimensions(m.line2,sizeof m.line2,r);break;
    case 3:if(r&&rt_fix_valid(&r->fix))snprintf(m.line2,24,"%lu s",(unsigned long)((u->now-r->fix.ms)/1000));break;
    case 4:if(r)copy(m.line2,rt_fix_valid(&r->fix)?row&&!row->stale?"OK":"OLD":"NO POS");break;
    case 5:if(r&&!r->stationary&&row&&row->sog_valid)snprintf(m.line2,24,"%u.%u kn",row->sog_ckn/100,(row->sog_ckn%100)/10);break;
    case 6:if(row&&!row->stale&&r&&!r->stationary&&r->cog_valid)snprintf(m.line2,24,"%u",r->fix.cog_cdeg/100);break;
    case 7:if(row&&row->distance_m!=UINT32_MAX)distance(m.line2,sizeof m.line2,row->distance_m);break;
    case 8:if(row&&row->bearing_valid)snprintf(m.line2,24,"%u N",row->bearing_cdeg/100);break;
    case 9:if(r&&!r->stationary&&row&&isfinite(row->cpa_m))distance(m.line2,sizeof m.line2,(uint32_t)row->cpa_m);break;
    case 10:if(r&&!r->stationary&&row&&isfinite(row->tcpa_min))snprintf(m.line2,24,"%u min",(unsigned)row->tcpa_min);break;
#ifdef RT_AIS_UNIFIED
    case 11:if(z.relative_valid)snprintf(m.line2,24,"%+d",(int)z.relative_cdeg/100);break;
    case 12:if(z.radial_valid)closing_speed(m.line2,sizeof m.line2,z.closing_cms);break;
#endif
   }
   if(!m.line2[0])continue;
   if(submit(9+used,(lcdq_rect){0,(uint16_t)(72+used*16u),RT_UI_W,16},&m))return -1;
   used++;
  }
  memset(&m,0,sizeof m);m.kind=UI_STATUS_ROW;m.bg=AIS_BG;m.fg=WHITE;
  while(used<12){
   if(submit(9+used,(lcdq_rect){0,(uint16_t)(72+used*16u),RT_UI_W,16},&m))return -1;
   used++;
  }
  m.kind=7;m.cursor=0;copy(m.line1,"");copy(m.line2,!u->radio_view||u->radio_view->language?"BACK":"НАЗАД");int e=submit(24,(lcdq_rect){0,264,RT_UI_W,40},&m);if(!e)u->ais_drawn=true;return e;
 }
 if(a->page){
  first=rt_tmr_ais_list_selection(v->count,first);
#ifdef RT_AIS_UNIFIED
  if(u->ais_selection_mmsi){
   unsigned selected=rt_ais_find_selection(v,u->ais_selection_mmsi,first);
   if(selected<v->count)first=selected;
  }
  u->ais_selection_index=first;
  /* The caller owns selection identity; zero allows index-driven test/initial view. */
  if(u->rx_shared&&!u->ais_selection_mmsi&&v->count)u->ais_selection_mmsi=v->rows[v->order[first]].mmsi;
#endif
  a->list_top=(uint8_t)rt_tmr_ais_list_top(v->count,first,a->list_top);
  for(unsigned i=0;i<RT_AIS_VISIBLE_TARGETS;i++){
   unsigned index=a->list_top+i;target_model(&m,&a->store,v,index,a->north_up);if(index==first&&first<v->count
#ifdef RT_AIS_UNIFIED
    &&(!u->ais_selection_mmsi||v->rows[v->order[index]].mmsi==u->ais_selection_mmsi)
#endif
   )m.bg=AIS_SELECTED_BG;
   if(submit(8+i,(lcdq_rect){0,(uint16_t)(AIS_LIST_Y+i*AIS_LIST_H),RT_UI_W,AIS_LIST_H},&m))return -1;
  }
  m.kind=UI_HINTS;m.bg=AIS_BG;m.fg=AIS_MUTED;
  bool en=!u->radio_view||u->radio_view->language;
  unsigned displayed=v->count?first+1:0;
#ifdef RT_AIS_UNIFIED
  if(u->ais_selection_mmsi&&rt_ais_find_selection(v,u->ais_selection_mmsi,first)==v->count)displayed=0;
#endif
  snprintf(m.line1,24,"%s %u/%u",en?"INFO":"ИНФО",displayed,v->count);
  snprintf(m.line2,24,"%s  %s",en?"BACK":"НАЗАД",course?"COG":"N");
  int e=submit(24,(lcdq_rect){0,284,RT_UI_W,20},&m);if(!e)u->ais_drawn=true;return e;
 }
 float radius=rt_ais_range_nm(range);
 /* The grid, contacts and vectors share the same immutable geometry. */
 plot.cx=full?RT_UI_W/2u:RT_UI_PLOT_X;
 plot.cy=150u;
 plot.radius=full?95u:RT_UI_PLOT_R;
 float t=rt_ais_vector_time(v,radius,plot.radius);
 uint32_t selected=first<v->count?v->rows[v->order[first]].mmsi:0;
#ifdef RT_AIS_UNIFIED
 if(u->ais_selection_mmsi)selected=u->ais_selection_mmsi;
#endif
 make_plot(v,&a->store,radius,t,course,selected,service);
 memset(&m,0,sizeof m);m.kind=UI_AIS_PLOT;m.bg=AIS_BG;
 snprintf(m.line1,24,"%lu",(unsigned long)plot.generation);
 unsigned left=full?0u:60u;
 if(submit(2,(lcdq_rect){left,48,RT_UI_W-left,252u-48u},&m))return -1;
 memset(&m,0,sizeof m);m.kind=UI_AIS_LABEL;m.bg=AIS_BG;m.fg=WHITE;
 const char *prefix=a->scale==RT_AIS_RANGE_AUTO?"A":"R";
 if(range==0)snprintf(m.line1,24,"%s0.25NM%s",prefix,outside?"+":"");
 else if(range==1)snprintf(m.line1,24,"%s0.5NM%s",prefix,outside?"+":"");
 else snprintf(m.line1,24,"%s%uNM%s",prefix,(unsigned)radius,outside?"+":"");
 if(submit(3,(lcdq_rect){left,32,full?84u:64u,16},&m))return -1;
 if(!isfinite(t))copy(m.line1,"T --");else if(t<1)snprintf(m.line1,24,"T %us",(unsigned)floorf(t*60+.001f));else snprintf(m.line1,24,"T %umin",(unsigned)t);
 if(submit(4,(lcdq_rect){full?84u:124u,32,full?76u:58u,16},&m))return -1;
 copy(m.line1,course?"COG UP":"N UP");if(submit(6,(lcdq_rect){full?160u:182u,32,full?64u:RT_UI_W-182u,16},&m))return -1;
 if(full){int e=map_footer(&a->store,v,selected,first);if(!e)u->ais_drawn=true;return e;}
 /* TMR channels retain their actual identities, not invented active RX. */
 for(unsigned i=0;i<3;i++){
  memset(&m,0,sizeof m);m.kind=UI_LEFT;m.bg=AIS_BG;m.fg=AIS_MUTED;m.cursor=(uint8_t)('A'+i);
  if(u->radio_view){const TrDisplayRow*r=&u->radio_view->row[i];
   if(r->mode==TR_DIRECT)copy(m.line1,"VFO");else if(r->mode==TR_MEMORY)snprintf(m.line1,24,"%.3s",r->name);
   else snprintf(m.line1,24,"%c%u",r->mode==TR_MARINE?'M':r->mode==TR_RIVER?'R':'A',r->channel%1000u);
   copy(m.line2,mod(r));
  }
#ifdef RT_AIS_UNIFIED
  if(u->tmr_rx_off){copy(m.line2,"RX OFF");m.fg=AIS_MUTED;}
  else if(u->radio_view){const TrDisplayRow*r=&u->radio_view->row[i];
    if(!r->enabled){copy(m.line2,"RX OFF");m.fg=AIS_MUTED;}
    else if(u->radio_view->rx==(int)i){copy(m.line2,"RX");m.fg=RX_GREEN;}
  }
#endif
  unsigned y=CONTENT_Y+i*CARD_H;
  m.top=y;m.height=CARD_H;
  if(safe_zone(8+i,(lcdq_rect){0,(uint16_t)y,60,CARD_H-RSSI_H},&m,sizeof m))return -1;
  Ui f={0};f.bg=m.bg;f.kind=10;
  if(submit(19+i,(lcdq_rect){0,(uint16_t)(y+CARD_H-RSSI_H),60-RSSI_W,RSSI_H},&f))return -1;
  f.kind=11;
#ifdef RT_AIS_UNIFIED
  if(!u->tmr_rx_off&&u->radio_view)f.strength=rssi_level(u->radio_view,i);
#else
  if(u->radio_view)f.strength=rssi_level(u->radio_view,i);
#endif
  if(submit(16+i,(lcdq_rect){60-RSSI_W,(uint16_t)(y+CARD_H-RSSI_H),RSSI_W,RSSI_H},&f))return -1;
 }
 int e=map_footer(&a->store,v,selected,first);if(!e)u->ais_drawn=true;return e;
}
