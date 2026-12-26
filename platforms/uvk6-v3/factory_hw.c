/* Factory calibration and battery measurement, derived from pinned reference
 * SETTINGS_LoadCalibration and BATTERY_GetReadings (Apache-2.0).
 * Only physical calibration is read; no legacy settings or VFO records. */
#include "factory_hw.h"
#include "board.h"
#include "driver/py25q16.h"
#include "driver/bk4819.h"
#include "helper/battery.h"
#include "settings.h"
#include "frequencies.h"
#include "misc.h"
uint8_t tr_v3_volume_gain=58,tr_v3_dac_gain=8;
void tr_v3_battery_update(void){
 unsigned raw=((uint32_t)gBatteryVoltages[0]+gBatteryVoltages[1]+gBatteryVoltages[2]+gBatteryVoltages[3])/4;
 unsigned mv=raw*760u/gBatteryCalibration[3];
 gBatteryVoltageAverage=mv;
 if(mv>890){gBatteryDisplayLevel=7;return;}
 if(mv<630){gBatteryDisplayLevel=0;return;}
 /* Fixed conservative 2S battery curve, independent of stored battery type. */
 static const uint16_t thresholds[]={682,707,740,780,813};
 unsigned level=1;for(unsigned i=0;i<5;i++)if(mv>=thresholds[i])level++;
 gBatteryDisplayLevel=level;
}
void tr_v3_factory_init(void){
 uint8_t misc[8];
 PY25Q16_ReadBufferSafe(0x010140u,gBatteryCalibration,12);
 if(gBatteryCalibration[3]<1500||gBatteryCalibration[3]>3500)gBatteryCalibration[3]=2000;
 PY25Q16_ReadBufferSafe(0x010188u,misc,8);
 int16_t xtal=(int16_t)((uint16_t)misc[0]|((uint16_t)misc[1]<<8));
 if(xtal<-1000||xtal>1000)xtal=0;
 BK4819_WriteRegister(BK4819_REG_3B,22656+xtal);
 tr_v3_volume_gain=misc[6]<64?misc[6]:58;tr_v3_dac_gain=misc[7]<16?misc[7]:8;
 /* The borrowed frequency guard is fixed to its standard policy, not EEPROM. */
 gSetting_F_LOCK=F_LOCK_DEF;
 for(unsigned i=0;i<4;i++)BOARD_ADC_GetBatteryInfo(&gBatteryVoltages[i],&gBatteryCurrent);
 tr_v3_battery_update();
}
