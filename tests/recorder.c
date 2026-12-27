/* Host clock oracle. Use actual MIDI bytes and rendered frames, not a cursor mock. */
#include <assert.h>
#include <stdio.h>
#include "../src/tala.c"
double music_hz(double base,double cents) { return base*exp2(cents/1200.0); }
static unsigned us;
static void pulses(int n) { while(n-->0) {us+=20833;tala_midi(0,0xf8,0,0,us);} }
static void external(int lead,int grid)
{
    tala_init(44100,1);
    tala_control(T_MODE,T_COMPOSE);tala_control(T_SOURCE,1);
    tala_control(T_GRID,grid-3);tala_control(T_LEADIN,lead-2);
    tala_control(T_RECORD,1);assert(s.v.rec==T_ARM);
    us=10000;tala_midi(0,0xfa,0,0,us);pulses(1);
}
static void render(int frames)
{
    int32_t audio[512];
    while(frames) {int n=frames>256?256:frames;tala_render(audio,n,4096);frames-=n;}
}
static void start_note(int pitch) {tala_key(pitch,86);}
static void release(int pitch) {tala_key(pitch,0);}
static uint8_t saved[T_SESSION_SIZE];
int main(void)
{
    TalaTake *t=takes;
    const int expected[]={71,72,72,72,72};
    for (int i=0;i<5;i++) {
        external(0,i);pulses(71);
        start_note(60);start_note(64);pulses(12);release(60);release(64);
        assert(t->n==2 && t->events[0].at==expected[i] && t->events[1].at==expected[i]);
        assert(t->events[0].vel==86 && !tr.left[0]);
        tala_control(T_RECORD,1);assert(s.v.rec==T_LISTEN);
        start_note(71);release(71);assert(t->n==2 && !s.v.melody);
        pulses(168+expected[i]-83);assert(tr.left[0] && tr.left[1]);
        tala_control(T_VOICE,2);tala_control(T_RECORD,1);assert(s.v.rec==T_DUB);
        start_note(67);pulses(7);release(67);tala_control(T_RECORD,1);
        assert(t->n==3 && t->events[0].voice==0 && t->events[2].voice==2);
        tala_control(T_UNDO,1);assert(t->n==2 && !s.v.undo);
        tala_control(T_PLAY,1);assert(s.v.rec==T_STEP);
    }
    /* Grid-specific midpoint expectations, including a correction on the same cell. */
    int positions[]={14,24,12,12,16};
    for (int i=0;i<5;i++) {
        external(0,i);pulses(14);start_note(60);release(60);tala_key(60,112);release(60);
        assert(t->n==1 && t->events[0].vel==112 && t->events[0].at==positions[i]);
    }
    external(1,3);assert(s.v.remaining==4);pulses(95);start_note(61);
    assert(!t->n);pulses(1);assert(s.v.rec==T_REC && t->n==1 && !t->events[0].at);
    pulses(6);release(61);assert(t->events[0].len==6);
    external(2,0);pulses(167);assert(s.v.remaining==1);pulses(1);
    assert(s.v.rec==T_REC && !s.v.tick);pulses(162);start_note(62);
    tala_control(T_BEND,1);pulses(12);release(62);tala_control(T_BEND,-1);
    assert(t->events[0].at==162 && t->events[0].len==12);
    assert(take_value(t,165)==200 && take_value(t,5)==200 && !take_value(t,7));
    tala_control(T_RECORD,1);pulses(156);assert(tr.left[0]==12);pulses(11);
    assert(tr.left[0]==1);pulses(1);assert(!tr.left[0]);
    external(0,1);pulses(12);start_note(70);pulses(168);
    assert(t->events[0].len==168 && !tr.held);pulses(12);assert(!tr.left[0]);release(70);
    external(0,0);tala_midi(0,0xb0,64,127,us);tala_midi(0,0x90,60,55,us);
    pulses(5);tala_midi(0,0x80,60,0,us);pulses(8);tala_midi(0,0xb0,64,0,us);
    assert(t->events[0].len==13 && !tr.held);
    tala_poll(us+600000);assert(!s.v.running && s.v.rec==T_STEP);
    tala_init(44100,1);tala_control(T_MODE,T_COMPOSE);tala_control(T_PLAY,1);
    render(66150);tala_control(T_RECORD,1);start_note(60);render(11025);release(60);
    assert(t->events[0].at==72 && t->events[0].len==12);
    tala_control(T_PLAY,1);tala_control(T_LOOPVOICE,3);tala_pack(saved,"TIMING");
    assert(tala_check(saved,NULL));tala_control(T_ERASE,1);assert(!t->n);
    tala_control(T_UNDO,1);assert(t->n==1);tala_init(44100,1);
    assert(tala_unpack(saved) && t->n==1 && s.v.loop_voice==3 && !s.v.running);
    start_note(64);release(64);assert(s.v.melody==1);
    tala_control(T_SCALE_BANK,1);start_note(53);release(53);assert(s.v.muted==1);
    tala_control(T_ERASE,2);assert(!s.v.muted && s.v.melody && t->n);
    tala_control(T_UNDO,1);assert(s.v.muted==1);
    tala_control(T_TUNE,100);assert(s.v.sa_mhz>138500 && s.v.sa_mhz<138700);
    puts("recorder: clock positions, punch, pass undo, gates, migration and tuning OK");
}
