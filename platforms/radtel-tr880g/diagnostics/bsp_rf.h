#ifndef BSP_RF_H
#define BSP_RF_H
#include "bsp_mmio.h"
typedef struct {const bsp_mmio *io;void (*delay_us)(void *,unsigned);uint8_t ready;} bsp_rf;
/* Diagnostic-only bus. Requires serialized access, verified clocks/board and external LOW requests. */
int bsp_rf_prepare(bsp_rf *,const bsp_mmio *,void (*)(void *,unsigned));
int bsp_rf_read(void *,unsigned,uint8_t,uint16_t *);
int bsp_rf_off_write(void *,unsigned,uint8_t,uint16_t);
#include <stdbool.h>
/* Cold preparation of primary A only; verified 26 MHz defaults.
 * Caller must keep TX disabled and supply accurate bounded delay. */
int bsp_rf_cold_init(bsp_rf *);
int bsp_rf_rx_guard(bsp_rf *);
int bsp_rf_rx_read(bsp_rf *,uint8_t,uint16_t *);
int bsp_rf_rx_write(bsp_rf *,uint8_t,uint16_t);
int bsp_rf_rx_route(bsp_rf *);
int bsp_rf_rx_audio(bsp_rf *,bool);
/* Primary ordinary FM TX only; external HF/secondary gates stay LOW. */
int bsp_rf_tx_prepare(bsp_rf *);
int bsp_rf_tx_guard(bsp_rf *);
int bsp_rf_tx_write(bsp_rf *,uint8_t,uint16_t);
int bsp_rf_tx_read(bsp_rf *,uint8_t,uint16_t *);
int bsp_rf_tx_shutdown(bsp_rf *);
typedef struct {uint16_t filters,compander;bool saved;} bsp_rf_ais_state;
int bsp_rf_ais_begin(bsp_rf *,bsp_rf_ais_state *);
/* 0=voice, 1=RX filter bypass, 2=bypass+DISC; PA remains off. */
int bsp_rf_ais_config(bsp_rf *,const bsp_rf_ais_state *,unsigned profile);
int bsp_rf_ais_end(bsp_rf *,bsp_rf_ais_state *);
#endif
