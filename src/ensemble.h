#ifndef TALA_ENSEMBLE_H
#define TALA_ENSEMBLE_H
#include "tala.h"
/* Mono-compatible stereo floating point, summing headroom included. */
void ens_init(float rate);
void ens_silence(void);
void ens_settings(float sa_hz, int drones, int drum_mix_percent, int experimental);
void ens_hit(int bol, float strength);
void ens_pad(int bol, float strength);
void ens_backing(int latch_level,int bed_level,int speed,int interval);
void ens_damp_drums(void);
void ens_latch(int id);
void ens_note(int id, int voice, float hz, float velocity);
void ens_release(int id);
void ens_expression(float bend_semitones, float pressure);
void ens_meend(float semitones); /* 0..7, independent of MIDI; zero releases */
void ens_phrase_bend(int cents); /* -200..900 over live pitch, IDs 4224..4226 only */
/* Effects controls, all 0..100. Default 22,40,65,0. */
void ens_fx(int reverb,int decay,int tone,int echo);
/* p is the full TalaView.param, bypass is one bit per page. */
void ens_rack(int p[FX_PAGES][4],unsigned bypass);
void ens_tick(float *left, float *right);
void ens_visual(TalaView *view);
#endif
