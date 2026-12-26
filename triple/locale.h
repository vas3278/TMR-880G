#ifndef TR_LOCALE_H
#define TR_LOCALE_H
/* Only glyphs used by the compact menu. ASCII lookalikes and h/p/i reuse the existing font. */
static const uint8_t tr_cyrillic[][10]={
 {62,32,32,32,60,34,33,33,34,60}, /* Б */
 {63,32,32,32,32,32,32,32,32,32}, /* Г */
 {14,18,18,18,18,18,18,34,63,33}, /* Д */
 {37,37,37,21,14,14,21,37,37,37}, /* Ж */
 {30,33,1,1,14,1,1,1,33,30}, /* З */
 {18,12,33,35,37,41,49,33,33,33}, /* Й */
 {15,17,17,17,17,17,17,17,17,33}, /* Л */
 {33,33,33,33,31,1,1,1,2,28}, /* У */
 {34,34,34,34,34,34,34,34,63,1}, /* Ц */
 {37,37,37,37,37,37,37,37,37,63}, /* Ш */
 {42,42,42,42,42,42,42,42,63,1}, /* Щ */
 {33,33,33,57,37,37,37,37,37,57}, /* Ы */
 {32,32,32,32,62,33,33,33,33,62}, /* Ь */
 {31,33,33,33,31,5,9,17,33,33}, /* Я */
};
static const char tr_root_labels[][2][6]={{"\211p","SQL"},{"Tip","TYPE"},{"\211A\201","STEP"},{"AUTO","AUTO"},{"SYL","SYL"},{"TOT","TOT"},{"MO\212H","POWER"},{"KA\206i\200","CAL"},{"KAHA\206","CHAN"},{"TM","TM"},{"LED","LED"},{"MiK","MIC"},{"\202iCp","DISP"},{"iH\203","ENG"},{"AIS","AIS"},{"TX","TX"},{"REC","REC"}};
static const char tr_ais_labels[][2][6]={{"pO\206","BAND"},{"\211YM","NOISE"},{"Fi\206bT","FILT"},{"K-2","K-2"},{"K-1","K-1"},{"K0","K0"},{"K+1","K+1"},{"K+2","K+2"},{"C\200POC","RESET"}};
static const char tr_sql_labels[][2][6]={{"\207POB","LEVEL"},{"PE\203iM","MODE"},{"YCNL.","GAIN"}};
static const char tr_time_labels[][2][6]={{"\207CT","SET"},{"OKHO","WIN"},{"XBOCT","HANG"},{"H\207\206\214","ZERO"},{"\201\206\207\200","DEPTH"}};
static const char tr_norm_labels[][2][6]={{"QBASE","QBASE"},{"QFAST","QFAST"},{"GAIN","GAIN"},{"STABN","STABN"},{"STABG","STABG"},{"HOLD","HOLD"},{"ADD","ADD"},{"MUTE","MUTE"},{"UNMUT","UNMUT"},{"AFMIN","AFMIN"},{"BONUS","BONUS"},{"AFTIM","AFTIM"},{"RESET","RESET"},{"VGAIN","VGAIN"},{"VOFF","VOFF"},{"MGAIN","MGAIN"},{"MOFF","MOFF"},{"UGAIN","UGAIN"},{"UOFF","UOFF"},{"R-RST","R-RST"}};
static const char tr_led_labels[][2][6]={{"PE\203iM","MODE"},{"iMp\207\206","PULSE"},{"\210iK\206","CYCLE"}};
static const char tr_disp_labels[][2][6]={{"CBET","LIGHT"},{"BPEM\215","TIME"},{"\215\204\213K","LANG"}};
static const char tr_channel_labels[][2][6]={{"HOB\213\205","NEW"},{"PE\202AK","EDIT"},{"\207\202A\206","DEL"}};
static const char tr_fields_labels[][2][6]={{"iM\215","NAME"},{"RX","RX"},{"TX","TX"},{"MOD","MOD"},{"RCODE","RCODE"},{"TCODE","TCODE"},{"ROGER","ROGER"},{"SAVE","SAVE"}};
#endif

