#ifndef TALA_ENSEMBLE_H
#define TALA_ENSEMBLE_H
#include "tala.h"
/* Mono-compatible stereo floating point, summing headroom included. */
void ens_init(float rate);
void ens_silence(void);
/* Frequencies in settings, note and join are nominal. Apply after init/reset
   and on edits. Reference -100..100 cents. Rows (0..100 unless noted):
   string/reed levels & pans; pluck % (50..200), jawari, decay, humanize;
   bellows speed/depth, beating, brightness. Defaults 100 100 50 50 /
   100 50 50 50 / 50 50 50 50 at zero cents. */
void ens_drone(uint8_t controls[3][4],int cents);
void ens_settings(float sa_hz, int drones, int drum_mix_percent, int experimental);
void ens_click(int accent); /* dry count-in, independent of drum mix */
void ens_hit(int bol, float strength);
void ens_pad(int bol, float strength);
void ens_backing(int latch_level,int bed_level,int speed,int interval); /* latch speed; Pa/Ma/Ni/Sa */
void ens_damp_drums(void);
void ens_latch(int id);
void ens_note(int id, int voice, float hz, float velocity);
void ens_release(int id);
/* Live keys only. 0 none, 1 andolan, 2 gamak, 3 vibrato. Controls 0..100.
   Glide is sampled at join: 0 immediate, otherwise 10 ms per unit. */
void ens_expression(int ornament,int depth,int rate,int glide);
/* Transfer a held, unlatched key of the same patch. On failure (0) the
   caller may attack normally. On success (1) release only new_id. */
int ens_join(int old_id,int new_id,int voice,float hz,float velocity);
void ens_midi_expression(float bend_semitones, float pressure);
void ens_meend(float semitones); /* 0..7, independent of MIDI; zero releases */
void ens_phrase_bend(int cents); /* -200..900 over live pitch, IDs 4224..4226 only */
void ens_take_bend(int id,int cents); /* -200..900 instead of live pitch, IDs 4227..4231 */
/* Effects controls, all 0..100. Default 22,40,65,0. */
void ens_fx(int reverb,int decay,int tone,int echo);
/* p is the full TalaView.param, bypass is one bit per page. */
void ens_rack(int p[FX_PAGES][4],unsigned bypass);
void ens_tick(float *left, float *right);
void ens_visual(TalaView *view);
#endif
