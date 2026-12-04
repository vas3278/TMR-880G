#include "rx_store.h"
#include "cal_store.h"
#include "plans.h"
#include <assert.h>
int main(void){
 TrState a,b;tr_init(&a);tr_init(&b);
 assert(tr_install_builtin_plans(&a));assert(tr_install_builtin_plans(&b));
 assert(tr_channel_select(&a,16));assert(tr_select(&a,1));assert(tr_mode_short(&a));assert(tr_channel_select(&a,5));
 assert(tr_select(&a,2));assert(tr_direct_commit(&a,156625000));a.slot[2].rx_enabled=false;
 a.auto_zero_s=0;a.syl_zero_s=60;a.slot[1].sql=2;a.sql_level=7;a.syl=true;a.evidence=4;a.syl_evidence=16;a.settle_ms=10;a.window_ms=15;a.auto_hang_ms=200;a.syl_hang_ms=700;a.syl_settle_ms=10;a.syl_window_ms=39;a.default_power=TR_MID;a.power=TR_HIGH;
 assert(tr_set_step(&a,25000));
 uint8_t data[64],out[64];tr_store_encode(data,&a,42);assert(tr_store_decode(data,&b));
 assert(b.slot[2].profile[TR_DIRECT].tx_allowed&&b.slot[2].profile[TR_DIRECT].tx_hz==156625000);assert(b.auto_zero_s==0&&b.syl_zero_s==60&&b.slot[1].sql==2&&b.sql_level==7);assert(b.evidence==4&&b.syl_evidence==16&&b.syl_settle_ms==10&&b.syl_window_ms==39&&b.power==TR_MID&&b.default_power==TR_MID);tr_store_encode(out,&b,42);assert(!memcmp(data,out,64));
 /* Legacy V3 records restore the global SQL and retain zero timers. */
 tr_store_put(out,4,0x33585254u);out[26]&=15u;out[38]&=15u;for(unsigned i=0;i<3;i++){out[25+i*12]&=3u;out[27+i*12]&=1u;}tr_store_put(out+60,4,tr_store_crc(out));assert(tr_store_decode(out,&b));assert(b.evidence==10&&b.syl_evidence==10&&b.slot[1].sql==7&&b.auto_zero_s==0&&b.syl_zero_s==60);
 data[24]^=1;assert(!tr_store_decode(data,&b));data[24]^=1;
 data[9]=10;tr_store_put(data+60,4,tr_store_crc(data));assert(!tr_store_decode(data,&b));assert(b.sql_level==7);
 a.window_ms=100;a.syl_window_ms=10;tr_store_encode(data,&a,43);assert(tr_store_decode(data,&b)&&b.window_ms==40&&b.syl_window_ms==10);
 a.window_ms=5;tr_store_encode(data,&a,44);assert(tr_store_decode(data,&b)&&b.window_ms==5);
 a.window_ms=13;tr_store_encode(data,&a,45);assert(tr_store_decode(data,&b)&&b.window_ms==13);
 a.window_ms=105;tr_store_encode(data,&a,46);assert(!tr_store_decode(data,&b));
 for(unsigned i=0;i<7;i++){a.window_ms=20;a.baud_index=i;tr_store_encode(data,&a,47);assert(tr_store_decode(data,&b)&&b.baud_index==i);}
 assert(tr_uart_baud(6)==460800u);
 tr_store_payload(out,&a,47);assert(!memcmp(data,out,60));assert(tr_store_get(out+60,4)==0);
 for(unsigned i=0;i<4;i++){a.diag_mode=i;tr_store_encode(data,&a,48);assert(tr_store_decode(data,&b)&&b.diag_mode==i&&b.baud_index==6);}
 TrSqlCal cal=tr_sql_cal_default(),decoded=tr_sql_cal_default();
 cal.base=55;cal.af_time_50ms=16;tr_cal_encode(data,&cal,99);
 assert(tr_cal_decode(data,&decoded)&&!memcmp(&cal,&decoded,sizeof cal));
 data[10]^=1;assert(!tr_cal_decode(data,&decoded)&&decoded.base==55);
 memset(data,255,64);assert(!tr_cal_decode(data,&decoded));
 uint8_t snap[TR_SETTINGS_SNAPSHOT_SIZE],snap2[TR_SETTINGS_SNAPSHOT_SIZE];
 tr_settings_snapshot(snap,&a);a.sql_cal.base=55;tr_settings_snapshot(snap2,&a);
 assert(!memcmp(snap,snap2,64)&&memcmp(snap,snap2,sizeof snap));
 a.rssi_cal[1]=(TrRssiCal){55,-103};tr_cal_state_encode(data,&a,100);
 assert(tr_cal_state_decode(data,&b)&&b.rssi_cal[1].slope==55&&b.rssi_cal[1].anchor==-103);
 assert(tr_rssi_dbm(tr_rssi_default(),154)==-100&&tr_rssi_dbm(tr_rssi_default(),214)==-70);
 assert(tr_rssi_band(145000000)==0&&tr_rssi_band(300000000)==1&&tr_rssi_band(433000000)==2);
 tr_cal_encode(data,&cal,101);assert(tr_cal_state_decode(data,&b)&&b.rssi_cal[1].slope==50);
 return 0;
}
