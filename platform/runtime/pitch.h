#ifndef TALA_RUNTIME_PITCH_H
#define TALA_RUNTIME_PITCH_H
static inline float tala_midi_hz(int key)
{
    static const float hz[128]={
#include "midi_hz.inc"
    };
    return (unsigned)key<128 ? hz[key] : 0;
}
#endif
