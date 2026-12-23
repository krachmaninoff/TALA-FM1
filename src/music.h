/* TĀLA musical grid. */
#ifndef TALA_MUSIC_H
#define TALA_MUSIC_H

#include <stdbool.h>
#include <stdint.h>

enum {
    MUSIC_MAX_COUNTS = 32, MUSIC_MAX_GROUPS = 16, MUSIC_MAX_DIVISIONS = 16,
    MUSIC_MAX_SLOTS = MUSIC_MAX_COUNTS * MUSIC_MAX_DIVISIONS
};

enum music_gesture {
    MUSIC_NONE, MUSIC_CLAP, MUSIC_WAVE, MUSIC_PALM, MUSIC_FINGER, MUSIC_TURN
};

typedef struct {
    uint8_t counts, divisions, groups;
    uint8_t lengths[MUSIC_MAX_GROUPS];
    uint8_t gestures[MUSIC_MAX_COUNTS];
} MusicCycle;

typedef struct {
    uint16_t strokes; /* Application-defined bit mask; zero is a rest. */
    uint8_t velocity;
} MusicHit;

typedef struct {
    MusicCycle cycle;
    MusicHit hits[MUSIC_MAX_SLOTS];
} MusicPattern;

typedef struct {
    int64_t cycle;
    uint16_t slot;
} MusicPosition;

typedef struct {
    MusicPosition position;
    MusicHit hit;
    uint8_t count, division, group, gesture, divisions;
    bool group_start, cycle_start, changed;
} MusicEvent;

/* Single owner only. Zero-initialize player and patterns or call music_start
   successfully before accessing the player. Never queue across an ISR. */
typedef struct {
    MusicPattern bank[2];
    MusicPosition next;
    unsigned active;
    bool pending;
} MusicPlayer;

/* Zero indicates invalid structure. All indices are zero-based. */
unsigned music_slots(const MusicCycle *cycle);
/* Exact rational count offset from cycle zero, on a repeating grid. */
bool music_offset(const MusicCycle *cycle, int32_t numerator, int32_t denominator,
                  MusicPosition *out);
/* Start resets transport. Queue snapshots the latest valid replacement for
   cycle index +1 (before first playback, cycle zero still plays in full). */
bool music_start(MusicPlayer *player, const MusicPattern *pattern);
bool music_queue(MusicPlayer *player, const MusicPattern *pattern);
/* After successful start, emit one slot including rests. */
bool music_next(MusicPlayer *player, MusicEvent *event);
/* ±12000 cents. Returns zero for invalid input or an unrepresentable target. */
double music_hz(double sa_hz, double cents);

#endif
