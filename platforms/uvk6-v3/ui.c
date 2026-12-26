#include "ui.h"
#include "driver/keyboard.h"
#include "driver/gpio.h"
#include "driver/st7565.h"
#include "driver/backlight.h"
#include "helper/battery.h"
#include "probe_hw.h"
#include "driver/systick.h"
#include <string.h>
/* Restore only dedicated keypad/PTT pins, never the entire GPIO port.
 * Reassert the reference board configuration before every poll so a lost
 * mode/pull setting cannot persist until a power cycle. */
static void keypad_restore(void){
 const uint32_t cols=LL_GPIO_PIN_6|LL_GPIO_PIN_5|LL_GPIO_PIN_4|LL_GPIO_PIN_3;
 const uint32_t inputs=LL_GPIO_PIN_15|LL_GPIO_PIN_14|LL_GPIO_PIN_13|LL_GPIO_PIN_12|LL_GPIO_PIN_10;
 LL_GPIO_SetOutputPin(GPIOB,cols);
 for(unsigned i=3;i<=15;i++){
  uint32_t pin=1u<<i;
  if(inputs&pin){
   LL_GPIO_SetPinMode(GPIOB,pin,LL_GPIO_MODE_INPUT);
   LL_GPIO_SetPinPull(GPIOB,pin,LL_GPIO_PULL_UP);
  }else if(cols&pin){
   LL_GPIO_SetPinPull(GPIOB,pin,LL_GPIO_PULL_UP);
   LL_GPIO_SetPinOutputType(GPIOB,pin,LL_GPIO_OUTPUT_PUSHPULL);
   LL_GPIO_SetPinMode(GPIOB,pin,LL_GPIO_MODE_OUTPUT);
  }
 }
}
static TrKey keys(void *ctx,uint8_t *raw){
 (void)ctx;
 /* Reference V3 matrix: with every column high, PB15/PB14 are SIDE1/2.
  * Sample all three PTT inputs simultaneously; unstable readings block TX. */
 keypad_restore();
 const uint32_t mask=LL_GPIO_PIN_15|LL_GPIO_PIN_14|LL_GPIO_PIN_10;
 uint32_t bits=0;unsigned stable=0;
 for(unsigned i=0;i<8;i++){SYSTICK_DelayUs(10);uint32_t v=LL_GPIO_ReadInputPort(GPIOB)&mask;if(i&&v==bits){if(++stable>=2)break;}else stable=0;bits=v;}
 if(stable<2){*raw=255;return KNONE;}
 *raw=(bits&LL_GPIO_PIN_10?0:1u)|(bits&LL_GPIO_PIN_15?0:2u)|(bits&LL_GPIO_PIN_14?0:4u);
 if(*raw)return KNONE;
 KEY_Code_t k=KEYBOARD_Poll();
 /* Keep the idle matrix state explicit even if the reference driver changes. */
 LL_GPIO_SetOutputPin(GPIOB,LL_GPIO_PIN_6|LL_GPIO_PIN_5|LL_GPIO_PIN_4|LL_GPIO_PIN_3);
 if(k<=KEY_9)return (TrKey)k;
 switch(k){case KEY_MENU:return KM;case KEY_UP:return KUP;case KEY_DOWN:return KDOWN;case KEY_EXIT:return KEXIT;case KEY_STAR:return KSTAR;case KEY_F:return KF;default:return KNONE;}
}
static unsigned battery(void *ctx){(void)ctx;return gBatteryDisplayLevel;}
static void light(void *ctx,uint8_t level){
 (void)ctx;static uint32_t last;uint32_t now=tr_v3_clock_us(0);
 gBacklightCountdown_500ms=0;
 if(level>10)level=10;
 if(BACKLIGHT_GetBrightness()!=level)BACKLIGHT_SetBrightness(level);
 if(now-last>=10000u){last=now;BACKLIGHT_Update();}
}
static bool page(void *ctx,unsigned n,const uint8_t data[128]){
 (void)ctx;if(n>=8)return false;
 if(n==0){if(data!=gStatusLine)memcpy(gStatusLine,data,128);ST7565_BlitStatusLine();}
 else{if(data!=gFrameBuffer[n-1])memcpy(gFrameBuffer[n-1],data,128);ST7565_BlitLine(n-1);}
 return true;
}
void tr_v3_ui_bind(TrPlatformIO *p){p->poll_keys=keys;p->battery_level=battery;p->backlight=light;p->display_page=page;}
