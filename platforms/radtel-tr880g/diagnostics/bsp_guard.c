#include "bsp_guard.h"
bsp_result bsp_guard(const bsp_identity *i){
 if(i->ipsr||(i->control&3u))return BSP_CONTEXT;
 if((i->pid!=0x700a3243u&&i->pid!=0x700a3246u)||(i->series&0xff07u)!=0x1200u||i->flash_kib!=256)return BSP_IDENTITY;
 if(i->lexten)return BSP_LEXT;
 if((i->locks_a&0x110u)||(i->locks_b&0x800u)||(i->locks_c&0x83f0u)||(i->locks_f&0x140u))return BSP_LOCK;
 return BSP_OK;
}
bsp_result bsp_quiesce(const bsp_identity *i,const bsp_io *io){
 bsp_result e=bsp_guard(i);if(e!=BSP_OK)return e;
 if(!io||!io->stop_masters||!io->low_outputs||!io->check_low||!io->rf_read||!io->rf_write)return BSP_IO;
 if(io->stop_masters(io->ctx))return BSP_IO;
 static const unsigned ports[]={2,1,5,0};
 static const uint16_t masks[]={0x8030,0x0800,0x0100,0x0010};
 for(unsigned j=0;j<4;j++)if(io->low_outputs(io->ctx,ports[j],masks[j]))return BSP_IO;
 for(unsigned j=0;j<4;j++)if(io->check_low(io->ctx,ports[j],masks[j]))return BSP_IO;
 return bsp_rf_verify_off(io);
}
bsp_result bsp_rf_verify_off(const bsp_io *io){
 if(!io||!io->rf_read||!io->rf_write)return BSP_IO;
 for(unsigned bus=0;bus<2;bus++){
  static const uint8_t regs[]={0x33,0x36,0x30,0x37};
  uint16_t v,values[]={0,0x007f,0,0x1d00};
  if(io->rf_read(io->ctx,bus,0x33,&v))return BSP_RF;
  if(v==0xffffu)return BSP_RF;
  values[0]=v&(bus?0xffe0u:0xffc0u);
  for(unsigned j=0;j<4;j++){
   if(io->rf_write(io->ctx,bus,regs[j],values[j])||io->rf_read(io->ctx,bus,regs[j],&v))return BSP_RF;
   if(v!=values[j])return BSP_RF;
  }
 }
 return BSP_OK;
}
