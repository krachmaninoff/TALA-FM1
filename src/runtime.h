#ifndef TALA_RUNTIME_H
#define TALA_RUNTIME_H
#include "ingress.h"

typedef struct {
    TalaView view;
    uint32_t frame, blocks, rejected, stopped_panics;
    uint32_t applied, late, flushed, panics;
} TalaSnapshot;

/* One static, naturally aligned instance for the singleton engine. Only
   input (producer API) and skipped (foreground) are public while running. */
typedef struct {
    Ingress input;
    TalaSnapshot slots[3];
    unsigned middle, writer, reader;
    uint32_t blocks, rejected, stopped_panics, skipped;
} TalaRuntime;

/* Both endpoints stopped. Panic preserves cursor and discards queued input. */
void runtime_init(TalaRuntime *r, unsigned num, unsigned den, uint32_t frame, uint32_t us);
void runtime_panic_stopped(TalaRuntime *r);

/* Sole foreground: submit ingress_control/key/midi to &r->input. */
void runtime_panic(TalaRuntime *r); /* asynchronous emergency */
/* Always returns a complete view, valid until the next read or stopped operation. */
const TalaSnapshot *runtime_read(TalaRuntime *r);

/* Sole audio owner, same buffer and timing contract as ingress_render. */
bool runtime_render(TalaRuntime *r, int32_t *lr, unsigned frames,
                    unsigned master_q12, uint32_t poll_us);
#endif
