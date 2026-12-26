#include "../../emulator/bridge.c"
/* Host-only V3 profile. No physical RF or GPIO. */
void manual_init(void){sim_init();tr_mic_configure(&s,8,4);}
int manual_menu(void){return rt.keys.menu;}
int manual_submenu(void){return rt.keys.submenu;}
int manual_editor(void){return rt.keys.channel_open;}
int manual_item(void){return rt.keys.channel_editor.item;}
int manual_users(void){return s.user_count;}
int manual_rx(void){TrDisplayView v;tr_runtime_view(&rt,&s,us/1000,4,&v);return v.rx;}
void manual_fixture(void){
 /* Distinct marine simplex channels for synthetic RX and virtual TX only. */
 for(unsigned i=0;i<3;i++){tr_select(&s,i);tr_channel_select(&s,6+i*2);}
 tr_select(&s,0);
}

/* Explicit display fixtures, not simulated reception measurements. */
const uint8_t *manual_overview(unsigned variant){
 TrDisplayView v={0};v.rx=v.tx=-1;v.battery=4;v.selected=1;
 for(unsigned i=0;i<3;i++){v.row[i].enabled=true;v.row[i].sql_level=3;v.row[i].age=-1;v.row[i].mod=TR_FMW;}
 v.row[0].mode=TR_RIVER;v.row[0].channel=5;
 v.row[1].mode=TR_MARINE;v.row[1].channel=16;v.row[1].hz=156800000;v.row[1].tx_hz=156800000;v.row[1].strength=75;v.row[1].age=12;v.row[1].dbm=-90;v.row[1].dbm_valid=true;
 v.row[2].mode=TR_MEMORY;memcpy(v.row[2].name,"REPEATER",9);v.row[2].hz=145600000;v.row[2].tx_hz=145000000;
 if(variant==1)v.rx=1;
 if(variant==2){v.tx=1;v.menu_blink=true;}
 if(variant==3)v.row[1].enabled=false;
 if(variant==4){v.row[1].tone_pending=true;v.row[1].signal=true;v.row[1].received_type=1;v.row[1].received_code=0;}
 if(variant==5){v.diagnostic=true;v.row[1].mode=TR_DIRECT;v.row[1].hz=v.row[1].tx_hz=156650000;}
 if(variant==6){v.diagnostic=true;v.selected=2;v.row[2].dbm=-90;v.row[2].dbm_valid=true;v.row[2].rx_type=1;v.row[2].tx_type=2;}
 if(variant==7)v.row[1].age=180;
 if(variant==8){v.row[2].mode=TR_DIRECT;v.row[2].hz=v.row[2].tx_hz=156650000;v.selected=2;}
 if(variant==9){v.selected=2;v.edit=2;v.n=6;v.digits=156650;}
 tr_display(lcd,&v);return &lcd[0][0];
}
