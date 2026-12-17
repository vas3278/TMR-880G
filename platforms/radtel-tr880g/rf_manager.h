#ifndef RT_RF_MANAGER_H
#define RT_RF_MANAGER_H
#include <stdbool.h>
#include <stdint.h>
/* Logical ownership. A/B wiring is not implied by logical role. */
typedef enum {RT_RF_OFF,RT_RF_AIS,RT_RF_SURVIVAL_RX} RtRfAux;
typedef enum {RT_RF_BLOCKED,RT_RF_WATCH,RT_RF_PAUSE,RT_RF_RECOVER,RT_RF_SPECIAL} RtRfStatus;
typedef struct {
 bool main_verified,aux_rx_verified,aux_isolation_verified,aux_source_verified;
 bool main_tx_verified; uint32_t recovery_ms;
} RtRfCaps;
typedef struct {
 bool enabled,survival,special_request,ptt_pending,tx_active,aux_quiet,aux_ready,fault;
 /* True only on a measured compatible, settled common RF route. */
 bool aux_path_available;
} RtRfInput;
typedef struct {bool tx_seen,recovering;uint32_t recovery_since;} RtRfManager;
typedef struct {RtRfAux aux;RtRfStatus status;bool tmr_rx,tmr_tx_permit,ais_listen;} RtRfDecision;
/* Pure policy only. Never keys PA. Caller must enforce fresh PTT and TX FSM. */
RtRfDecision rt_rf_step(RtRfManager *,RtRfCaps,RtRfInput,uint32_t);
#endif
