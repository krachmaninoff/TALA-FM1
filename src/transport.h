#ifndef TALA_TRANSPORT_H
#define TALA_TRANSPORT_H
#include <stdbool.h>
#include <stdint.h>

/* One owner. A block spans [first frame, first frame + frames). */
typedef struct {
    uint64_t phase, threshold, increment;
    uint32_t rate_den;
    uint64_t next;
} Master;

bool master_init(Master *m, uint32_t numerator, uint32_t denominator, unsigned milli_bpm);
bool master_tempo(Master *m, unsigned milli_bpm);
/* 1: one F8 at offset, 0: none, -1: invalid block. */
int master_block(Master *m, unsigned frames, unsigned *offset);

typedef enum { SYNC_IDLE, SYNC_ACQUIRE, SYNC_LOCKED, SYNC_LOST } SyncState;
typedef struct {
    uint64_t next;
    uint32_t last_us;
    uint32_t arrivals[8];
    int32_t early_us, late_us;
    float period_us, correction_us;
    SyncState state;
    unsigned stable, slot;
    uint8_t spp_bytes, low;
    bool running, awaiting_first;
    bool loss_latched, position_uncertain;
    bool range_seen;
} Follower;

/* Zero-initialize per selected port. Feed ordered timestamps modulo 2^32.
   True counts a playing pulse (next - 1); check position_uncertain before use. */
bool follow_byte(Follower *f, uint8_t byte, uint32_t us);
/* True only on the timeout transition. Check loss_latched after byte input too. */
bool follow_poll(Follower *f, uint32_t us);
void follow_ack_loss(Follower *f);
#endif
