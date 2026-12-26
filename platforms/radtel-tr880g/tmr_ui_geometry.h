#ifndef RT_TMR_UI_GEOMETRY_H
#define RT_TMR_UI_GEOMETRY_H
/* RT-880G housing obscures at least five pixels on each edge.
 * LCD/DMA physical geometry remains 240x320; all application coordinates
 * are logical, translated only at submission and render boundaries. */
#define RT_UI_INSET 8u
#define RT_UI_W 224u
#define RT_UI_H 304u
#define RT_UI_PHYS_W 240u
#define RT_UI_PHYS_H 320u
#define RT_UI_STATUS_ROW 16u
#define RT_UI_CONTENT_Y 36u
#define RT_UI_CARD_H 60u
#define RT_UI_TARGET_H 44u
#define RT_UI_AIS_Y (RT_UI_H-2u*RT_UI_TARGET_H)
#define RT_UI_MENU_H 28u
#define RT_UI_MENU_LEFT 96u
#define RT_UI_MENU_RIGHT_X (RT_UI_MENU_LEFT+8u)
#define RT_UI_MENU_FOOT_Y (RT_UI_CONTENT_Y+8u*RT_UI_MENU_H)
#define RT_UI_DETAIL_X 56u
#define RT_UI_NOTICE_X (RT_UI_W-92u)
#define RT_UI_TX_X (RT_UI_W-32u)
#define RT_UI_BATT_X (RT_UI_W-36u)
#define RT_UI_LIST_Y 32u
#define RT_UI_LIST_H 42u
#define RT_UI_PLOT_X 142
#define RT_UI_PLOT_Y 132
#define RT_UI_PLOT_R 76
static inline int rt_ui_inside(unsigned x,unsigned y){
 return x>=RT_UI_INSET&&y>=RT_UI_INSET&&x<RT_UI_INSET+RT_UI_W&&y<RT_UI_INSET+RT_UI_H;
}
#endif
