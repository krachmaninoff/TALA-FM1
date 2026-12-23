#include "display.h"

/* No product beside the halfword loads (AC79). Each lane injects the
   pixel differently, then permutes all 32 bits. A differing pixel cannot
   be erased by an identical suffix: every step for a fixed pixel is bijective. */
static uint64_t fingerprint(const uint16_t *p)
{
    uint32_t a = UINT32_C(0x243f6a88), b = UINT32_C(0x85a308d3);
    for (unsigned y = 0; y < TALA_TILE; ++y) {
        for (unsigned x = 0; x < TALA_TILE; ++x) {
            uint32_t pixel = p[y * 240 + x];
            a = (a ^ pixel) + UINT32_C(0x9e3779b9);
            a = (a << 13) | (a >> 19);
            a ^= a >> 11;
            b += pixel;
            b = ((b >> 7) | (b << 25)) ^ UINT32_C(0xb7e15163);
            b ^= b << 9;
        }
    }
    return ((uint64_t)a << 32) | b;
}

static void pack(uint16_t *wire, const uint16_t *p, unsigned width)
{
    unsigned char *out = (unsigned char *)wire;
    for (unsigned y = 0; y < TALA_TILE; ++y) {
        for (unsigned x = 0; x < width; ++x) {
            uint16_t c = p[y * 240 + x];
            *out++ = (unsigned char)(c >> 8);
            *out++ = (unsigned char)c;
        }
    }
}

void tala_display_invalidate(TalaDisplay *d)
{
    if (d) d->phase = 0;
}

int tala_display_present(TalaDisplay *d, const uint16_t *frame,
                         TalaBlit blit, void *ctx)
{
    if (!d || !frame || !blit) {
        tala_display_invalidate(d);
        return 0;
    }
    unsigned phase = d->phase;
    /* A partial update makes ALL cached fingerprints suspect until success. */
    d->phase = 0;
    for (unsigned row = 0; row < TALA_GRID; ++row) {
        unsigned y = row * TALA_TILE, run = 0;
        int force = !phase || phase == (row + 1) * TALA_REFRESH / TALA_GRID;
        for (unsigned col = 0; col <= TALA_GRID; ++col) {
            unsigned x = col * TALA_TILE;
            int dirty = 0;
            if (col < TALA_GRID) {
                unsigned i = row * TALA_GRID + col;
                uint64_t h = fingerprint(frame + y * 240 + x);
                dirty = force || d->hash[i] != h;
                d->hash[i] = h;
            }
            /* Sentinel column drains the last run, including the bottom right. */
            if (run && (!dirty || run == 4)) {
                unsigned width = run * TALA_TILE, left = x - width;
                pack(d->wire, frame + y * 240 + left, width);
                if (!blit(ctx, left, y, width, TALA_TILE, d->wire)) return 0;
                run = 0;
            }
            run += dirty;
        }
    }
    d->phase = phase == TALA_REFRESH ? 1 : phase + 1;
    return 1;
}
