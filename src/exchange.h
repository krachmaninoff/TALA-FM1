#ifndef TALA_EXCHANGE_H
#define TALA_EXCHANGE_H
#include "tala.h"
#include "room.h"

/* Foreground only. One independent, latest-share-wins lane per origin.
   A host reuses the validated receive bytes for the downstream copies. */
typedef struct {
    uint32_t address[BAND_SEATS],nonce[BAND_SEATS],serial,receipt,sum;
    unsigned size,received,audience,send,part,pass;
    uint8_t bytes[7+7*T_LIVE_MAX+4*T_CURVE_MAX];
} ExchangeLane;
typedef struct {
    BandPhrase inbox,scratch;
    ExchangeLane lane[BAND_SEATS];
    uint32_t epoch,nonce,sequence;
    unsigned next;
} Exchange;

/* Reset at initialization or teardown, not between shares (replay state). */
void exchange_reset(Exchange *x);
/* Explicit group consent. Returns 1 if queued; delivery is best effort. */
int exchange_share(Exchange *x,const Room *r,const BandPhrase *song);
/* 0 ignored, 1 incomplete, 2 new validated inbox. No playback or storage. */
int exchange_rx(Exchange *x,const Room *r,uint32_t ip,const uint8_t *p,unsigned n);
/* Once per foreground frame, not a drain loop. BAND_MTU buffer; 0 upstream IP. */
int exchange_tx(Exchange *x,const Room *r,uint32_t now,uint32_t *ip,uint8_t *p);
#endif
