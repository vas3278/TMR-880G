#ifndef DIAG_UI_H
#define DIAG_UI_H
#include "diag_app.h"
#define DIAG_UI_W 240
#define DIAG_UI_HGT 320
#define DIAG_UI_COLS 30
#define DIAG_UI_ROWS 20
typedef struct {char line[DIAG_UI_ROWS][DIAG_UI_COLS+1];} diag_ui;
void diag_ui_dashboard(diag_ui *,const diag_app *);
void diag_ui_gps(diag_ui *,const diag_app *,unsigned page);
void diag_ui_keys(diag_ui *,const diag_app *);
#endif
