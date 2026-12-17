#include "rf_manager.h"
RtRfDecision rt_rf_step(RtRfManager*s,RtRfCaps c,RtRfInput i,uint32_t now){
 RtRfDecision o={.status=RT_RF_BLOCKED};
 if(!i.enabled||i.fault){s->tx_seen=i.tx_active;s->recovering=false;return o;}
 o.tmr_rx=c.main_verified&&!i.tx_active;
 bool aux=c.aux_rx_verified&&c.aux_source_verified;
 bool transmit=i.ptt_pending||i.tx_active;
 if(transmit){s->tx_seen=true;s->recovering=false;
  o.status=aux?RT_RF_PAUSE:RT_RF_BLOCKED;
  /* A potentially active auxiliary circuit must confirm quiet before PA.
     Unqualified isolation never implies safe simultaneous TX/RX. */
  o.tmr_tx_permit=c.main_verified&&c.main_tx_verified&&!i.survival&&i.aux_quiet;
  return o;
 }
 if(s->tx_seen){s->tx_seen=false;s->recovering=true;s->recovery_since=now;}
 if(s->recovering&&(uint32_t)(now-s->recovery_since)<c.recovery_ms){o.status=aux?RT_RF_RECOVER:RT_RF_BLOCKED;return o;}
 s->recovering=false;
 if(!aux||!c.aux_isolation_verified||!i.aux_path_available)return o;
 o.aux=i.survival&&i.special_request?RT_RF_SURVIVAL_RX:RT_RF_AIS;
 o.status=o.aux==RT_RF_AIS?(i.aux_ready?RT_RF_WATCH:RT_RF_RECOVER):RT_RF_SPECIAL;
 o.ais_listen=o.aux==RT_RF_AIS&&i.aux_ready;
 return o;
}
