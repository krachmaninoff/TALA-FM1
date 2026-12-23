#ifndef TALA_DISPLAY_H
#define TALA_DISPLAY_H
#include <stdint.h>

/* Build all translation units with the same tile size. */
#ifndef TALA_TILE
#define TALA_TILE 12
#endif
#if TALA_TILE < 8 || TALA_TILE > 24 || 240 % TALA_TILE
#error TALA_TILE must divide 240 and be in [8,24]
#endif
enum { TALA_GRID = 240 / TALA_TILE, TALA_REFRESH = 120 };

/* Zero initialize, one owner per panel. Treat contents as private. */
typedef struct {
    uint64_t hash[TALA_GRID * TALA_GRID];
    uint16_t wire[4 * TALA_TILE * TALA_TILE];
    unsigned phase;
} TalaDisplay;

/* Packed row-major, high byte first in memory. Consume before returning;
   nonzero = complete, zero = failure. Do not reenter or modify the frame. */
typedef int (*TalaBlit)(void *ctx, unsigned x, unsigned y, unsigned w,
                        unsigned h, const uint16_t *wire);

/* Native 240x240 RGB565. Returns 1 on success (including no work), 0 on
   error. Failure or invalidation forces the next call to repaint everything. */
int tala_display_present(TalaDisplay *d, const uint16_t *frame,
                         TalaBlit blit, void *ctx);
void tala_display_invalidate(TalaDisplay *d);
#endif
