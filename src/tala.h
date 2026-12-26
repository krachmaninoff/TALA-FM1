#ifndef TALA_H
#define TALA_H
#include <stdint.h>
/* Host instrument ABI, single owner, one instance. All timestamps in us. */
enum { T_PLAY, T_HOME, T_PANIC, T_ACK, T_FX, T_SOURCE, T_DRONE,
       T_K1, T_K2, T_K3, T_K4, T_VOICE, T_MODE, T_MOTION, T_FILL,
       T_OCTAVE, T_SCALE, T_SCALE_BANK, T_DISMISS, T_BEND, T_UNDO,
       T_ARTICULATION, T_ORNAMENT, T_DEPTH, T_RATE, T_GLIDE, T_VELOCITY,
       T_PIN, T_RECALL, T_AUDITION };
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
} TalaView;
typedef struct {
    int page,slot,pos,confirm,message;
    char name[T_NAME_LEN+1], saved[3][T_NAME_LEN+1];
} TalaMenu;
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
