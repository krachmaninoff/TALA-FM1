#ifndef TALA_H
#define TALA_H
#include <stdint.h>
#ifndef TALA_VERSION
#define TALA_VERSION "v1.3"
#endif
/* Host instrument ABI, single owner, one instance. All timestamps in us. */
enum { T_PLAY, T_HOME, T_PANIC, T_ACK, T_FX, T_SOURCE, T_DRONE,
       T_K1, T_K2, T_K3, T_K4, T_VOICE, T_MODE, T_MOTION, T_FILL,
       T_OCTAVE, T_SCALE, T_SCALE_BANK, T_DISMISS, T_BEND, T_UNDO,
       T_ARTICULATION, T_ORNAMENT, T_DEPTH, T_RATE, T_GLIDE, T_VELOCITY,
       T_PIN, T_RECALL, T_AUDITION, T_RECORD, T_GRID, T_LEADIN, T_LOOPVOICE,
       T_ERASE, T_TUNE, T_MIX1, T_MIX2, T_MIX3, T_MIX4, T_TAN1, T_TAN2,
       T_TAN3, T_TAN4, T_REED1, T_REED2, T_REED3, T_REED4, T_INTERVAL,
       T_GROUP, T_COPY, T_COACH, T_MONITOR };
enum { T_STEP, T_LISTEN, T_ARM, T_REC, T_DUB };
#define T_LIVE_MAX 96
#define T_CURVE_MAX 96
typedef struct { uint16_t at,len; uint8_t pitch,vel,voice; } TalaEvent;
typedef struct { uint16_t at; int16_t cents; } TalaBend;
typedef struct {
    uint8_t n,bends,voice; /* voice: 0 follows PRESET; 1..13 override for playback */
    TalaEvent events[T_LIVE_MAX];
    TalaBend curve[T_CURVE_MAX];
} TalaTake;
typedef struct { TalaTake take; uint8_t pattern,sa,voice; int8_t tuning; } BandPhrase;
#include "ensemble_link.h"
#define T_SESSION_SIZE 18432
#define T_NAME_LEN 12
enum { T_TITLE_MS=4600 };
enum { FX_REVERB, FX_DELAY, FX_EQ, FX_CHORUS, FX_PHASER, FX_TREMOLO, FX_PAGES };
enum { T_RIYAZ, T_DRONE_MODE, T_LIVE, T_COMPOSE, T_EXPLORE };
enum { T_HARMONIUM, T_BANSURI, T_SITAR, T_VOWEL, T_PAD,
       T_SAROD, T_SANTOOR, T_VEENA, T_SARANGI, T_SHEHNAI,
       T_RAVANHATTA, T_DOTARA, T_JALTARANG, T_VOICES };
enum { T_REST, T_TIN, T_NA, T_DHIN, T_DHA, T_GE, T_KE, T_TA };
typedef struct {
    int running, beat, count, group, cycle, bol, bpm, sa, mix, pattern;
    int fx, motion, voice, mode, drone, note, external, lock, lost, uncertain;
    int strike_ms, peak, clips, fill;
    int time_ms, note_ms, pluck_ms, pluck_string, bellows, pending, muted;
    int octave, scale, title, focus, focus_ms;
    int bend, bend_range, latch_count, latch_mask, lane, cursor, melody, seq_note, pad, arp_count, undo;
    int fx_page, bypass, param[FX_PAGES][4];
    /* loop_speed and gains are percent. audible_voice = -1 when no lead. */
    int split, latch_level, bed_level, loop_speed, interval;
    int audible_voice, audible_drums, audible_bed, pulse_ms;
    /* Compose: ties extend previous attacks. Chords share their gate. */
    int ties, chords, writing, length, voices, fx_active;
    int pitches[16]; /* top MIDI note or -1 on rests and ties */
    int bent, loop_bend; /* recorded bend cell mask and playback cents */
    uint8_t articulation,ornament,depth,rate,glide,velocity;
    uint8_t fav_scale[4],fav_pattern[4];
    uint8_t backing[3][4]; /* mix levels/pans, tanpura, reed; percent, except tanpura speed 50..200 */
    int tuning,sa_mhz; /* cents, actual Sa in millihertz */
    int rec,grid,leadin,remaining,tick,loop_voice,full;
    uint8_t live_count;
    TalaEvent live[T_LIVE_MAX];
    uint8_t ribbon[96]; /* shared bend trace, neutral=0, otherwise 1..100 */
    BandPlaying band;
    uint32_t phrase_revision; /* volatile turn and Compose edit generation */
} TalaView;
typedef struct {
    int page,slot,pos,confirm,message;
    char name[T_NAME_LEN+1], saved[3][T_NAME_LEN+1];
    BandPanel band;
} TalaMenu;
int tala_band_submit(const BandPlan *plan,const uint8_t sections[4],int guide,int capture);
int tala_band_cancelled(void);
int tala_phrase_request(int action,const BandPhrase *phrase,int delta,const TalaView *expected);
int tala_phrase_result(BandPhrase *out);
void tala_menu_draw(uint16_t *pixels,const TalaView *v,const TalaMenu *m);
void tala_resume_silent(void);
int tala_can_save(void);
/* Exclusive access only. Record buffer: T_SESSION_SIZE. Name: T_NAME_LEN+1. */
void tala_pack(uint8_t *dst,const char *name);
int tala_check(const uint8_t *src,char *name);
int tala_unpack(const uint8_t *src);
void tala_factory(int index);
/* beat/group/cycle are one-based (0 before start); sa and note are MIDI
   numbers (note=-1 when idle); mix and peak 0..100. lock 1 if locked.
   pattern 0 Rupak, 1 Tintal, 2 Jhaptal, 3 Dadra. drone bit0 reed bit1 tanpura. */
void tala_init(unsigned rate_num, unsigned rate_den);
void tala_panic(void);
void tala_control(int control, int delta);
void tala_key(int midi_note, int velocity);
void tala_midi(int port, int status, int a, int b, uint32_t us);
void tala_poll(uint32_t us);
void tala_render(int32_t *lr, unsigned frames, unsigned master_q12);
void tala_view(TalaView *v);
/* Native RGB565 row-major; no byte swap. */
void tala_draw(uint16_t *pixels, const TalaView *v);
const char *tala_voice_name(int index);
#endif
