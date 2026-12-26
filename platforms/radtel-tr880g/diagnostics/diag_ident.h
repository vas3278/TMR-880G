#ifndef DIAG_IDENT_H
#define DIAG_IDENT_H
#include <stddef.h>
#include <stdint.h>
typedef enum {IDENT_UBLOX,IDENT_PMTK,IDENT_QUECTEL,IDENT_COUNT} ident_kind;
/* No transport or automatic dispatch: caller must validate family and TX wiring. */
size_t diag_ident_request(ident_kind,uint8_t *,size_t);
#endif
