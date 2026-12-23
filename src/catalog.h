#ifndef TALA_CATALOG_H
#define TALA_CATALOG_H
#include "music.h"
#include "tala.h"
enum { T_PATTERNS=20, T_SCALES=97 };
typedef struct {
    MusicCycle grid;
    uint8_t bol[16], offbeat[16], velocity[16];
    const char *name, *short_name, *groups, *marks;
} TalaScore;
extern const TalaScore tala_scores[T_PATTERNS];
const char *tala_pattern_name(int index);
const char *tala_pattern_groups(int index);
const char *tala_scale_name(int index);
int tala_scale_note(int index,int tonic,int key,int octave);
int tala_scale_bank(int index,int delta);
int tala_scale_size(int index);
int tala_scale_pc(int index,int degree);
#endif
