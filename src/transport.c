#include "transport.h"
#include <math.h>

bool master_tempo(Master *m, unsigned tempo)
{
    if (!m || !m->rate_den || tempo < 20000 || tempo > 300000) return false;
    m->increment = (uint64_t)tempo * 24 * m->rate_den;
    return true;
}

bool master_init(Master *m, uint32_t num, uint32_t den, unsigned tempo)
{
    /* Minimum pulse spacing at 32 kHz and 300 BPM exceeds 256 frames. */
    if (!m || !den || num < 32000ull * den || num > 192000ull * den) return false;
    Master start = {.threshold = 60000ull * num, .rate_den = den};
    start.phase = start.threshold; /* pulse zero on the very first frame */
    if (!master_tempo(&start, tempo)) return false;
    *m = start;
    return true;
}

int master_block(Master *m, unsigned frames, unsigned *offset)
{
    if (!m || !m->increment || !offset || !frames || frames > 256) return -1;
    uint64_t end = m->phase + frames * m->increment;
    if (end - m->increment < m->threshold) {
        m->phase = end;
        return 0;
    }
    *offset = m->phase >= m->threshold ? 0 :
        (unsigned)((m->threshold - m->phase + m->increment - 1) / m->increment);
    m->phase = end - m->threshold;
    ++m->next;
    return 1;
}

bool follow_poll(Follower *f, uint32_t us)
{
    if (f->state != SYNC_ACQUIRE && f->state != SYNC_LOCKED) return false;
    /* Allow an instantaneous switch to 20 BPM (125 ms + jitter). */
    uint32_t timeout = f->awaiting_first ? 500000u : (uint32_t)ceilf(fmaxf(130000, 4 * f->period_us));
    if (us - f->last_us < timeout) return false;
    f->loss_latched = true;
    if (f->running) f->position_uncertain = true;
    f->state = SYNC_LOST;
    f->period_us = f->correction_us = 0;
    f->stable = 0;
    f->running = false;
    f->awaiting_first = false;
    return true;
}

void follow_ack_loss(Follower *f)
{
    f->loss_latched = false;
}

/* Any contiguous span can borrow at most two timestamp errors. Track
   the worst suffix at each endpoint. follow_poll bounds dt to <500000. */
static bool outside_range(Follower *f, int32_t dt)
{
    f->early_us += 8333 - dt;
    f->late_us += dt - 125000;
    if (f->early_us < 0) f->early_us = 0;
    if (f->late_us < 0) f->late_us = 0;
    if (f->early_us <= 2000 && f->late_us <= 2000) return false;
    f->early_us = f->late_us = 0;
    return true;
}

static bool pulse(Follower *f, uint32_t us)
{
    if (f->awaiting_first || f->state == SYNC_IDLE || f->state == SYNC_LOST) {
        f->awaiting_first = false;
        f->state = SYNC_ACQUIRE;
        f->early_us = f->late_us = 0;
        f->range_seen = false;
    } else {
        uint32_t elapsed = us - f->last_us;
        if (elapsed < 6000) return false; /* outside supported tempo + jitter */
        float delta = (float)elapsed;
        float error = delta - f->correction_us - f->period_us;
        bool outside = outside_range(f, (int32_t)elapsed);

        /* The first interval can bias the PLL by 2 ms. Cross-check a
           suspect residual against n preceding intervals, with 2 ms/n
           mean error and 100 us allowance for gradual period changes. */
        unsigned n = f->stable < 7 ? f->stable+1 : 7;
        uint32_t span = f->last_us - f->arrivals[(f->slot+7-n)%8];
        float mean = f->period_us ? (float)span/n : delta;
        bool jitter = fabsf(delta-mean) <= 2100.f + 2000.f/n;
        bool jump = f->period_us && !jitter && fabsf(error) > .25f * f->period_us;
        if (f->running && (outside || jump)) f->position_uncertain = true;
        /* Correction is the estimated phase minus the last arrival time.
           Only relative times are floats; long sessions keep us resolution. */
        if (!f->period_us || outside || jump) {
            f->period_us = fminf(125000, fmaxf(2500000.f/300, delta));
            f->correction_us = 0;
            f->stable = 0;
            f->range_seen = false;
        } else {
            float period = f->stable < 7 ? (span + delta)/(n+1) : f->period_us + .035f * error;
            f->period_us = fminf(125000, fmaxf(2500000.f/300, period));
            f->correction_us = f->stable < 7 ? 0 : -.7f * error;
            if (!jitter && fabsf(error) > 1800) f->stable = 0;
            else if (f->stable < 8) ++f->stable;
        }
        /* Don't acquire a constant unsupported period inside the budget. */
        if (elapsed >= 8333 && elapsed <= 125000) f->range_seen = true;
        f->state = f->stable == 8 && f->range_seen ? SYNC_LOCKED : SYNC_ACQUIRE;
    }
    f->arrivals[f->slot] = us;
    f->slot = (f->slot + 1) % 8;
    f->last_us = us;
    if (f->running) ++f->next;
    return f->running;
}

bool follow_byte(Follower *f, uint8_t b, uint32_t us)
{
    follow_poll(f, us);
    if (b >= 0xf8) {
        switch (b) {
        case 0xf8: return pulse(f, us);
        case 0xfa:
        case 0xfb:
            f->spp_bytes = 0;
            if (b == 0xfa) {
                f->next = 0;
                f->position_uncertain = false;
            }
            f->running = f->awaiting_first = true;
            f->state = SYNC_ACQUIRE;
            f->period_us = f->correction_us = 0;
            f->stable = 0;
            f->last_us = us;
            break;
        case 0xfc: f->running = false; break;
        case 0xff:
            *f = (Follower){.loss_latched = f->loss_latched,
                            .position_uncertain = f->position_uncertain};
            break;
        }
    } else if (b & 0x80) {
        f->spp_bytes = b == 0xf2 && !f->running ? 2 : 0;
    } else if (f->spp_bytes == 2) {
        f->low = b;
        --f->spp_bytes;
    } else if (f->spp_bytes) {
        f->next = 6u * (f->low + 128u * b);
        f->position_uncertain = false;
        f->spp_bytes = 0;
    }
    return false;
}
