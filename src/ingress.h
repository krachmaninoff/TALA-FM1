#ifndef TALA_INGRESS_H
#define TALA_INGRESS_H
#include "tala.h"
#include <stdbool.h>

enum { INGRESS_CAPACITY=128, INGRESS_RESERVE=16, INGRESS_MAX_BLOCK=256 };
typedef struct {
    uint32_t frame, us;
    int32_t delta;
    uint8_t kind, code, a, b;
} IngressCommand;

/* Static storage; private except for counters (read on owning side or stopped). */
typedef struct {
    IngressCommand slots[INGRESS_CAPACITY];
    unsigned head, tail, request, ack, cursor;
    uint32_t last_frame, last_us;
    struct { uint32_t peak, overflow, unordered, invalid, blocked, emergency; } tx;
    struct { uint32_t applied, late, max_late, stale_us, flushed, panics, peak; } rx;
} Ingress;

/* Quiescent setup, alongside tala_init. Times wrap modulo 2^32. */
void ingress_init(Ingress *q, uint32_t frame, uint32_t us);
uint32_t ingress_frame(const Ingress *q);

/* Single producer. Absolute frames, FIFO ties. False means not enqueued.
   A failed critical admission latches emergency panic. */
bool ingress_control(Ingress *q, uint32_t frame, int control, int delta);
bool ingress_key(Ingress *q, uint32_t frame, int note, int velocity);
bool ingress_midi(Ingress *q, uint32_t frame, uint32_t us, int port,
                  int status, int a, int b);
void ingress_panic(Ingress *q); /* bypass FIFO, flush at next block snapshot */

/* Single audio owner. False for null output or frames outside 1..256;
   no writes or advancement on failure. poll_us is the block end watermark. */
bool ingress_render(Ingress *q, int32_t *lr, unsigned frames,
                    unsigned master_q12, uint32_t poll_us);
#endif
