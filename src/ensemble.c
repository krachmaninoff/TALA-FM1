/* Single audio owner. Frequency increments are turns/sample scaled by 2^32. */
#include "ensemble.h"
#include "partials.h"
#include "jawari.h"
#include <math.h>
#include <string.h>

/* Keep the sample-rate returns out of contention with the wavetable reads
   in flash. fm1-base verifies the complete RAM call graph at link time. */
#ifdef TALA_PI32_SINGLE_CORE
#include "plat.h"
#define FX_RAM PLAT_RAM_CODE
#define FX_CALL(fn) PLAT_FAR(fn)
#else
#define FX_RAM
#define FX_CALL(fn) fn
#endif

enum { KEYS = 5, MODES = 6, LINES = 4, SPACE = 2400, TABLE = 1024 };
typedef const int16_t *const *Bank;
typedef struct {
    float attack, release, decay, brightness, scoop, vibrato, speed, detune;
    Bank core, edge;
} Patch;
/* Seconds (e-fold), fractional pitch, Hz, frequency ratio. */
static const Patch design[T_VOICES] = {
    [T_HARMONIUM]={.017f,.053f,0,0,0,0,5,1.0033f,0,0},
    [T_BANSURI]={.012f,.036f,0,0,-.018f,.0036f,5.17f,0,0,0},
    [T_SITAR]={.00048f,.108f,1.08f,0,.019f,0,4.6f,0,0,0},
    [T_VOWEL]={.038f,.11f,0,0,0,.0036f,5.17f,0,0,0},
    [T_PAD]={.16f,.32f,0,0,0,0,.31f,1.0033f,0,0},
    [T_SAROD]={.001f,.088f,.81f,.14f,.011f,0,4,0,wt_hide,wt_nail},
    [T_SANTOOR]={.0006f,.24f,1.1f,.19f,.003f,0,5,1.004f,wt_wire,wt_hammer},
    [T_VEENA]={.002f,.13f,1.13f,.46f,.016f,0,5,0,wt_wood,wt_fret},
    [T_SARANGI]={.045f,.084f,0,0,-.027f,.005f,5.6f,0,wt_gut,wt_rasp},
    [T_SHEHNAI]={.021f,.043f,0,0,-.044f,.004f,6.1f,0,wt_bell,wt_rasp},
    [T_RAVANHATTA]={.027f,.068f,0,0,-.012f,.003f,4.7f,0,wt_horse,wt_rasp},
    [T_DOTARA]={.0009f,.055f,.73f,.074f,.031f,0,5,0,wt_skin,wt_snap},
    [T_JALTARANG]={.00045f,.29f,1.32f,.31f,-.004f,0,5,2.716f,0,0}
};
static Patch patches[T_VOICES];
typedef struct {
    int active, held, id, type, priority, latched;
    uint32_t phase, second, lfo, age;
    float hz, velocity, env, attack, release, flash, body, air, wind, pan, last;
    float edge, chirp;
    uint32_t speed;
    Bank core, bright;
    float frame, stride;
    const int16_t (*wire)[6][257];
    float color, wire_gain, sine_gain;
    int step, repeat;
} Key;
typedef struct {
    uint32_t phase[MODES];
    float step[MODES], amp[MODES], loss[MODES];
    float skin, slap, glide, last;
    int damp, active; /* 1: pending, 2: rendered */
} Head;
typedef struct {
    Head pad[2][2];
    uint32_t seed;
    int pads, period, ramp;
    float speed, latch, bed, interval, target_latch, target_bed, target_interval;
} Loop;
typedef char loop_budget[sizeof(Loop)+KEYS*8<1200 ? 1 : -1];
typedef struct { float x,y,c,s; } Ring;
typedef struct { int step; unsigned row; float fade; } Course;
typedef struct {
    float data[SPACE], low;
    int pos, len;
} Line;
typedef struct {
    Key key[KEYS];
    Head head[2][2];
    Ring sympathetic[5];
    Line room[LINES];
    uint32_t seed, ringing, breath, reed[3], string[4];
    int configured, drones, next, wait;
    float sa, tuning, mix, drum, pressure, force, ratio, bend, morph, explore;
    float pull, target, pitch;
    float phrase, phrase_target;
    float stops, strings, level[4], edge[4], pick[4], residue[2], dc[2];
    float accompaniment[2][8];
    unsigned subphase;
    float course_sa;
    Course course[7];
    unsigned tick;
    int smoothing;
    Loop loop;
} Band;
static Band b;
typedef struct {
    int total, left, segment;
    float start, end, octaves, delta, next, velocity;
} Slide;
static struct {
    Slide slide[KEYS];
    float take[KEYS], target[2*KEYS]; /* shared physical voices, separate loop and audition IDs */
    int mode, duration, remaining;
    uint32_t phase, speed;
    float depth, offset, delta, next;
} expression
#ifdef TALA_PI32_SINGLE_CORE
    __attribute__((section(".pool")))
#endif
;
static float drum_loss[5][MODES];
static float wave[TABLE+1], rate, inverse, scale, slow, fast, choke, flash, body, air, wall, click;

static float limit(float x, float lo, float hi)
{
    return x >= lo ? (x > hi ? hi : x) : lo;
}

static float sine(uint32_t p)
{
    unsigned i = p >> 22;
    float t = (int)(p & 4194303u) * (1.f/4194304.f);
    return wave[i] + t*(wave[i+1]-wave[i]);
}

static float random_sample(uint32_t *seed)
{
    uint32_t x = *seed;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *seed = x;
    return (int)(x >> 8)*(1.f/8388608.f)-1.f;
}

static float noise(void) { return random_sample(&b.seed); }

static float decay(float seconds)
{
    /* A one-ulp coefficient mismatch accumulates over thousands of samples.
       Shortest time is 0.45 ms at >=32 kHz: |x| <= 0.070. Use the same
       degree-five Taylor evaluation at setup on both builds (error before
       rounding < 1.7e-10). */
    float x=-1.f/(seconds*rate);
    return 1+x*(1+x*(.5f+x*(1.f/6+x*(1.f/24+x/120.f))));
}

static float clean(float x)
{
    return fabsf(x) < 1.e-15f ? 0.f : x;
}

#include "modulation.h"

enum { TAPE=7800, DIV_MAX=6, HALF=5*DIV_MAX, FIR=2*HALF+1 };
typedef struct { float level, loop, pole, send, regen; } Controls;
typedef struct { int type,left,right; } Heads;
typedef struct {
    float input[2*FIR], taps[2][4], feedback;
    int head, valid, phase, write;
} Echo;
typedef struct {
    Controls now, goal, step;
    int level_ramp, send_ramp, ramp, cold, div, space, requested, diffuser[LINES];
    int changing;
    float target_level, blend, increment;
    Heads current,next,wanted;
    float fir[HALF+1], spline[DIV_MAX][4];
    Echo echo;
    int16_t tape[TAPE];
} Effects;
static Effects fx;
typedef char effects_budget[sizeof(Effects)<=16428+1024 ? 1 : -1];

/* Variable integral rate reduction. Design one symmetric
   Blackman-windowed sinc at setup, keeping sinf inside one turn. */
static void echo_setup(void)
{
    const float pi=3.14159265f;
    int d=2;
    while (rate>18750*d) ++d;
    fx.div=d;
    fx.increment=d/(.012f*rate);
    float sum=1;
    fx.fir[0]=1;
    for (int i=1;i<=5*d;i++) {
        float x=.68f*pi*i/d, w=sinf(.5f*pi+pi*i/(5*d));
        fx.fir[i]=sinf(x>2*pi ? x-2*pi : x)/x*(.34f+.5f*w+.16f*w*w);
        sum+=2*fx.fir[i];
    }
    for (int i=0;i<=5*d;i++) fx.fir[i]*=8192.f/sum;
    for (int i=0;i<d;i++) {
        float t=(float)i/d, u=1-t, *s=fx.spline[i];
        s[0]=t*t*t/6;
        s[1]=(4-6*u*u+3*u*u*u)/6;
        s[2]=(4-6*t*t+3*t*t*t)/6;
        s[3]=u*u*u/6;
    }
}

static void space_setup(int type)
{
    static const float times[][LINES]={
        {.0117f,.0151f,.0199f,.0247f},
        {.0187f,.0211f,.0229f,.0249f},
        {.0053f,.0077f,.0101f,.0139f}
    };
    fx.space=type;
    for (int i=0;i<LINES;i++) {
        Line *d=b.room+i;
        d->len=(int)(rate*times[type][i])|1;
        d->pos=fx.diffuser[i]=0;
        d->low=0;
    }
    fx.cold=b.room[LINES-1].len;
}

static void slew(Controls g)
{
    if (g.level==fx.goal.level && g.loop==fx.goal.loop &&
        g.pole==fx.goal.pole && g.send==fx.goal.send && g.regen==fx.goal.regen) return;
    int n=(int)(rate*.012f);
    float k=1.f/n;
    /* A continuous knob sweep must not postpone a bypass or space swap. */
    if (g.level!=fx.goal.level) {
        fx.level_ramp=n;
        fx.step.level=(g.level-fx.now.level)*k;
    }
    if (g.send!=fx.goal.send) {
        fx.send_ramp=n;
        fx.step.send=(g.send-fx.now.send)*k;
    }
    if (g.loop!=fx.goal.loop || g.pole!=fx.goal.pole || g.regen!=fx.goal.regen) {
        fx.ramp=n;
        fx.step.loop=(g.loop-fx.now.loop)*k;
        fx.step.pole=(g.pole-fx.now.pole)*k;
        fx.step.regen=(g.regen-fx.now.regen)*k;
    }
    fx.goal=g;
}

static int moving_heads(void)
{
    return fx.blend || fx.current.left!=fx.wanted.left || fx.current.right!=fx.wanted.right ||
           fx.current.type!=fx.wanted.type;
}

static void configure(int reverb,int decay,int tone,int space,
                      int echo,int time,int feedback,int type)
{
    float r=limit(reverb,0,100), d=limit(decay,0,100), t=limit(tone,0,100);
    fx.requested=(unsigned)space<3 ? space : 0;
    if (!fx.now.level && fx.space!=fx.requested) space_setup(fx.requested);
    fx.target_level=r<=22 ? r/22 : 1+(r-22)*.025f;
    float u=limit(time,0,100)-50, hz=rate/fx.div;
    float left=.300f+u*(u<0 ? .0044f : .0018f);
    float right=.415f+u*(u<0 ? .0061f : .00002f);
    if (type==1) left=right=.240f+u*.0034f;
    if (type==2) { left=.130f+u*.0015f; right=2*left; }
    fx.wanted=(Heads){(unsigned)type<3 ? type : 0,(int)(left*hz+.5f),(int)(right*hz+.5f)};
    if (type==2) fx.wanted.right=2*fx.wanted.left;
    if (!fx.now.send) { fx.current=fx.wanted; fx.blend=0; }
    fx.changing=moving_heads();
    float f=limit(feedback,0,100);
    slew((Controls){fx.space==fx.requested ? fx.target_level : 0,
                    .31f+(d-40)*(d<40 ? .005f : .0025f),
                    wall*(1+(t-65)*(t<65 ? .012f : .029f)),
                    limit(echo,0,100)*(.0048f/16384),
                    f<=46 ? f*.01f : .46f+(f-46)*.008f});
}

void ens_fx(int reverb,int decay,int tone,int echo)
{
    configure(reverb,decay,tone,0,echo,50,46,0);
}

void ens_rack(int p[FX_PAGES][4],unsigned bypass)
{
    const int *r=p[FX_REVERB], *d=p[FX_DELAY];
    configure(bypass&(1u<<FX_REVERB) ? 0 : r[0],r[1],r[2],r[3],
              bypass&(1u<<FX_DELAY) ? 0 : d[0],d[1],d[2],d[3]);
    mod_config(p,bypass);
}

/* Ratio offset retains precision near rest. Same expm1 on both builds,
   |x| <= .520 for the full recorded range. */
static float pitch_offset(float x)
{
    return x*(1+x*(.5f+x*(1.f/6+x*(1.f/24+x*(1.f/120+x*(1.f/720+x/5040))))));
}

static void tune(float sa,float reference)
{
    static const float ratios[] = {1,1.5f,2,3,4};
    b.tuning = sa;
    sa*=reference;
    for (int i=0;i<5;i++) {
        float w = 6.28318531f*sa*ratios[i]/rate;
        float radius = decay(.38f);
        b.sympathetic[i].c = radius*cosf(w);
        b.sympathetic[i].s = radius*sinf(w);
    }
}

#include "drone.h"

static int plucked, pluck_age=-1;
static float bellows;

void ens_visual(TalaView *v)
{
    v->pluck_string = plucked;
    v->pluck_ms = pluck_age < 0 ? -1 : (int)(1000.f * pluck_age / rate);
    v->bellows = (int)limit(100.f * bellows * b.loop.bed,0,100);
    v->audible_bed=(b.stops*b.loop.bed*dr.now[REEDS]>.001f) |
                   ((b.strings*b.loop.bed*dr.now[STRINGS]>.001f)<<1);
    if (!(v->audible_bed&2)) v->pluck_ms=-1;
    v->audible_drums=0;
    if (b.drum) for (int i=0;i<2;i++) for (int j=0;j<2;j++) for (int p=0;p<2;p++) {
        const Head *h=p ? &b.loop.pad[i][j] : &b.head[i][j];
        if (h->active==2 && (h->amp[0]+h->amp[1]+h->slap)*b.mix>.0001f)
            v->audible_drums=1;
    }
    v->audible_voice=v->pulse_ms=-1;
    int best=4*KEYS;
    for (int i=0;i<KEYS;i++) {
        const Key *k=b.key+i;
        if (!k->active || !k->age) continue;
        float gain=k->env*k->velocity*k->body*(k->latched ? b.loop.latch : 1);
        if (gain<.001f) continue;
        int rank=k->priority+KEYS*(2*!k->held+k->latched);
        if (rank<best) { best=rank; v->audible_voice=k->type; }
        if (k->repeat) {
            int ms=(int)(1000.f*k->age/rate);
            if (v->pulse_ms<0 || ms<v->pulse_ms) v->pulse_ms=ms;
        }
    }
}

void ens_silence(void)
{
    pluck_age = -1;
    plucked = 0;
    bellows = 0;
    memset(&b,0,sizeof b);
    memset(&expression,0,sizeof expression);
    mod_reset(rate);
    memset(&fx.echo,0,sizeof fx.echo);
    fx.now=(Controls){0};
    space_setup(0);
    fx.cold=0;
    ens_fx(22,40,65,0);
    fx.now=fx.goal;
    fx.ramp=fx.level_ramp=fx.send_ramp=0;
    b.seed = 71391;
    b.loop.seed=31793;
    b.loop.speed=b.loop.latch=b.loop.bed=b.loop.target_latch=b.loop.target_bed=1;
    b.loop.period=(int)(1.2f*rate);
    b.loop.interval=b.loop.target_interval=.75f;
    for (int i=0;i<KEYS;i++) b.key[i].priority=i;
    b.bend = b.ratio = 1;
    b.pitch=1;
    b.sa = 144;
    drone_reset();
}

void ens_init(float hz)
{
    static const float sustain[] = {.25f,.17f,.024f,.30f,.032f};
    static const float loss[] = {1,.84f,.47f,.33f,.21f,.095f};
    rate = limit(hz,32000,96000);
    inverse = 1/rate;
    scale = 4294967296.f/rate;
    for (int i=0;i<TABLE;i++) wave[i] = sinf(6.28318531f*i/TABLE);
    slow = 1-decay(.04f);
    fast = 1-decay(.004f);
    choke = decay(.002f);
    flash = decay(.023f);
    body = decay(.83f);
    air = 1-expf(-29000/rate);
    wall = 1-expf(-19000/rate);
    echo_setup();
    click = decay(.0042f);
    for (int i=0;i<5;i++) for (int j=0;j<MODES;j++)
        drum_loss[i][j]=decay(sustain[i]*loss[j]);
    for (int i=0;i<T_VOICES;i++) {
        Patch *p=patches+i;
        *p=design[i];
        p->attack=1-decay(p->attack);
        p->release=decay(p->release);
        p->decay=p->decay ? decay(p->decay) : 1;
        p->brightness=p->brightness ? decay(p->brightness) : 1;
    }
    ens_silence();
}

void ens_settings(float sa, int drones, int percent, int experimental)
{
    sa = limit(sa,60,280);
    float drum=limit(percent,0,100)*.01f;
    if (b.tuning!=sa || b.drum!=drum || b.explore!=(experimental!=0)) b.smoothing=1;
    if (sa != b.tuning) tune(sa,dr.goal);
    if (!b.stops && !b.strings) b.sa = sa;
    if (!(b.drones & 2) && (drones & 2)) b.wait = 0;
    b.drones = drones & 3;
    b.drum = drum;
    if (!b.configured) b.mix = b.drum;
    b.configured = 1;
    b.explore = experimental != 0;
}

void ens_backing(int latch_level,int bed_level,int speed,int interval)
{
    static const float ratios[]={.75f,2.f/3,15.f/16,.5f};
    Loop *l=&b.loop;
    float s=limit(speed,50,200)*.01f;
    if (s!=l->speed) {
        float factor=l->speed/s;
        l->speed=s;
        l->period=(int)(1.2f*rate/s);
        for (int i=0;i<KEYS;i++) if (b.key[i].repeat)
            b.key[i].repeat=(int)limit(b.key[i].repeat*factor+.5f,1,l->period);
    }
    float a=limit(latch_level,0,100)*.01f, d=limit(bed_level,0,100)*.01f;
    float r=ratios[(unsigned)interval<4 ? interval : 0];
    if (a==l->target_latch && d==l->target_bed && r==l->target_interval) return;
    l->target_latch=a; l->target_bed=d; l->target_interval=r;
    if (!b.tick) {
        l->latch=a; l->bed=d; l->interval=r;
    } else l->ramp=1;
}

void ens_midi_expression(float bend, float pressure)
{
    b.smoothing=1;
    b.ratio = exp2f(limit(bend,-24,24)/12.f);
    b.force = limit(pressure,0,1);
}

void ens_meend(float semitones)
{
    b.smoothing=1;
    b.target=pitch_offset(limit(semitones,0,7)*(.69314718056f/12));
}

void ens_phrase_bend(int cents)
{
    b.phrase_target=cents ? pitch_offset(limit(cents,-200,900)*(.69314718056f/1200)) : 0;
}

enum { TAKE_ID=33*128+3 };

void ens_take_bend(int id,int cents)
{
    unsigned slot=(unsigned)id-TAKE_ID;
    if (slot<2*KEYS) expression.target[slot]=pitch_offset(limit(cents,-200,900)*(.69314718056f/1200));
}

#include "expression.h"

/* Continue the displaced sample briefly rather than jumping to zero on theft. */
static void mix(float *lr, float x, float pan)
{
    lr[0] += x*(1-pan);
    lr[1] += x*(1+pan);
}

void ens_release(int id)
{
    for (int i=0;i<KEYS;i++) if (b.key[i].id==id) {
        Key *k=b.key+i;
        if (k->held && (unsigned)id-TAKE_ID<2*KEYS) expression.target[id-TAKE_ID]=0;
        if (k->latched) k->env*=b.loop.latch;
        k->held=k->latched=k->repeat=0;
    }
}

void ens_latch(int id)
{
    int count=0;
    Key *k=0;
    for (int i=0;i<KEYS;i++) {
        Key *v=b.key+i;
        count+=v->latched;
        if (v->id==id && v->active && v->held) k=v;
    }
    if (!k || k->latched || count>=4) return;
    Slide *s=expression.slide+(k-b.key);
    if (s->left) k->hz=s->end;
    if (s->velocity) k->velocity=s->velocity;
    *s=(Slide){0};
    k->latched=1;
    if (design[k->type].decay)
        k->repeat=k->age<(unsigned)b.loop.period ? b.loop.period-(int)k->age : 1;
}

void ens_note(int id, int voice, float hz, float velocity)
{
    if ((unsigned)id>=34*128 || (unsigned)voice>=T_VOICES) return;
    /* A preset change replaces this latch in its own slot. Leaving an
       unlatched release in another slot would bypass the KEYS gain. */
    Key *root=0, *k=0;
    for (int i=0;i<KEYS;i++) if (b.key[i].latched && b.key[i].id==id) k=b.key+i;
    ens_release(id);
    if (!(velocity>0 && hz>0)) return;
    /* Skip the first still sounding held key even on a same-sample chord.
       Quietest actual release first; then oldest non-anchor. */
    float quiet=2;
    if (!k) for (int i=0;i<KEYS;i++) {
        Key *v = b.key+i;
        if (!v->active) { k=v; break; }
        if (!v->held) {
            float gain=v->velocity*v->env*v->body;
            if (gain<quiet) { k=v; quiet=gain; }
        } else if (!root || v->priority>root->priority) root=v;
    }
    if (!k) for (int i=0;i<KEYS;i++) {
        Key *v=b.key+i;
        /* Reserve held sequence notes through their ties. FX previews may
           steal one another, but must never mute a recorded chord. */
        if (!v->latched && v->id<33*128 && (!k || k==root || (v!=root && v->priority>k->priority))) k=v;
    }
    /* A finger takes priority over a full backing take. Keep tied step
       chords and latched notes protected. */
    if (!k && id<33*128) for (int i=0;i<KEYS;i++) {
        Key *v=b.key+i;
        if (v->id>=TAKE_ID && !v->latched && (!k || v->priority>k->priority)) k=v;
    }
    if (!k) return;
    /* Move chosen slot to rank zero, preserving a bounded total order. */
    for (int i=0;i<KEYS;i++) if (b.key[i].priority<k->priority) b.key[i].priority++;
    const Patch *p=patches+voice;
    if (k->active) mix(b.residue,k->last,k->pan);
    expression.slide[k-b.key]=(Slide){0};
    expression.take[k-b.key]=0;
    *k = (Key){.active=1,.held=1,.id=id,.type=voice,.hz=limit(hz,8,13000),
        .velocity=limit(velocity,0,1),.attack=p->attack,.release=p->release,
        .flash=1,.body=1,.chirp=1,.edge=1,.pan=.14f*noise(),.core=p->core,.bright=p->edge};
    k->lfo = b.seed;
    k->speed=(uint32_t)(scale*(p->speed+k->pan));
    if (voice==T_SITAR) {
        /* Successive intervals grow by 22%; soft picks close sooner. */
        k->stride=250*inverse*(1.55f-.55f*k->velocity+k->pan);
        k->wire=jawari[k->pan<0];
        k->color=.55f+.45f*k->velocity;
        k->wire_gain=k->color*(1.f/4096);
        k->sine_gain=1-k->color;
        /* Zero selects the general path for notes near a band crossover. */
        if (k->hz*(32*inverse)<=.36f) k->step=(int)(scale*k->hz);
    }
}

/* Inharmonic skin and rim above a more nearly harmonic pitched core. */
static void strike(Head *h,uint32_t *seed,int bass, int kind, float strength)
{
    static const float modes[2][MODES] = {
        {1,2.008f,2.991f,4.035f,5.43f,8.73f}, {1,1.89f,2.76f,3.98f,6.51f,11.3f}
    };
    static const float gain[][MODES] = {
        {.88f,.41f,.26f,.13f,.08f,.05f}, /* tin */
        {.21f,.85f,.36f,.25f,.19f,.12f}, /* na */
        {.16f,.31f,.35f,.31f,.29f,.22f}, /* ta */
        {1,.34f,.18f,.09f,.07f,.04f},    /* ge */
        {.37f,.29f,.31f,.21f,.15f,.12f}  /* ke */
    };
    if (h[1].active) mix(b.residue,h[1].last,bass?-.12f:.12f);
    h[1]=h[0];
    h[1].damp=1;
    int muted = kind==2 || kind==4;
    float f = bass ? 43+.23f*b.tuning : b.tuning*(b.tuning<112 ? 2:1);
    float level = strength*(bass?.177f:.142f)*(1+.036f*random_sample(seed));
    *h = (Head){.active=1,.slap=level*(muted?.86f:.37f),.glide=strength};
    for (int j=0;j<MODES;j++) {
        h->step[j]=2*scale*f*modes[bass][j]*(1+.002f*random_sample(seed));
        h->amp[j]=level*gain[kind][j]*(j<2?1:.45f+.55f*strength);
        h->loss[j]=drum_loss[kind][j]*drum_loss[kind][j];
    }
}

void ens_damp_drums(void)
{
    for (int i=0;i<2;i++) for (int j=0;j<2;j++) b.head[i][j].damp=1;
}

static void hit(Head heads[2][2],uint32_t *seed,int bol, float strength)
{
    float v=limit(strength,0,1);
    if (!v || !b.drum) return;
    if (bol==T_TIN || bol==T_DHIN) strike(heads[0],seed,0,0,v);
    if (bol==T_NA || bol==T_DHA) strike(heads[0],seed,0,1,v);
    if (bol==T_TA) strike(heads[0],seed,0,2,v);
    if (bol==T_GE || bol==T_DHIN || bol==T_DHA) strike(heads[1],seed,1,3,v);
    if (bol==T_KE) strike(heads[1],seed,1,4,v);
}

void ens_hit(int bol,float strength) { hit(b.head,&b.seed,bol,strength); }

void ens_pad(int bol,float strength)
{
    hit(b.loop.pad,&b.loop.seed,bol,strength);
    b.loop.pads=1;
}

static float drum(Head *h, int bass,uint32_t *seed)
{
    float bend = bass ? 1+.47f*h->glide+.24f*b.pressure : 1+.024f*h->glide;
    h->glide=clean(h->glide*(flash*flash));
    float x=0;
    float damp=choke*choke;
    for (int j=0;j<MODES;j++) {
        h->phase[j]+=(int)(h->step[j]*(j<3?bend:1)*dr.reference);
        x+=h->amp[j]*sine(h->phase[j]);
        h->amp[j]*=h->damp?damp:h->loss[j];
        if (h->amp[j]<1.e-15f) h->amp[j]=0;
    }
    h->skin+=air*(random_sample(seed)-h->skin);
    x+=h->skin*h->slap;
    h->slap=clean(h->slap*((1-fast)*(1-fast)));
    h->active=h->amp[0]+h->amp[1]<1.e-6f && h->slap<1.e-6f ? 0 : 2;
    return h->last=x*b.mix;
}

/* Fade the last band before Nyquist, including during continuous bends. */
static float band(float f)
{
    return limit((.48f*rate-f)*(10.f*inverse),0,1);
}

/* Linear phase interpolation and continuous octave transitions. Even the
   highest partial of the departing bank is gone at 0.46 cycles/sample. */
typedef struct { unsigned row, i; float t, fade; } Read;

static Read locate(uint32_t p, float f)
{
    float u=f*(32*inverse);
    unsigned row=0;
    while (u>=.46f && row<5) { u*=.5f; row++; }
    return (Read){row,p>>23,(int)(p&8388607u)*(1.f/8388608.f),limit((u-.36f)*10,0,1)};
}

static float lookup(Bank bank, Read r)
{
    const int16_t *a=bank[r.row]+r.i;
    float x=a[0]+r.t*(a[1]-a[0]);
    if (r.fade>0) {
        float y=0;
        if (r.row<5) {
            const int16_t *d=bank[r.row+1]+r.i;
            y=d[0]+r.t*(d[1]-d[0]);
        }
        x+=r.fade*(y-x);
    }
    return x*(1.f/4096);
}

static float reeds(uint32_t p, float f, float tilt)
{
    return sine(p)*band(f)+tilt*lookup(wt_reed,locate(p,f));
}

/* Delayed upper-band bloom and slow beating against the lower courses. */
static Read course_read(uint32_t p, const Course *c)
{
    return (Read){c->row,p>>23,(int)(p&8388607u)*(1.f/8388608.f),c->fade};
}

static float bridge(uint32_t p, const Course *c, float edge, float pick, float color)
{
    Read r=course_read(p,c);
    return lookup(wt_course,r)+(.22f+edge*(1.35f-pick))*(1+.45f*color)*dr.buzz*lookup(wt_thread,r);
}

static void drones(float *lr, float breath)
{
    if (pluck_age >= 0 && pluck_age < 192000) pluck_age+=2;
    bellows = 0;
    static const float ratios[]={1,1.5f,2,.75f,1,1.0014f,.5f};
    static const float gaps[]={.81f,.66f,.73f,1.04f};
    if (dr.moving && !(b.tick&15)) drone_slew();
    b.stops+=slow*(2-slow)*((b.drones&1)-b.stops);
    b.strings+=slow*(2-slow)*(((b.drones>>1)&1)-b.strings);
    if (b.stops<1.e-6f) b.stops=0;
    if (b.strings<1.e-6f) b.strings=0;
    if (!b.stops && !b.strings) return;
    /* Refresh bands and increments together at control rate, keeping phase. */
    float sa=b.sa*dr.reference;
    if (!b.course_sa || (!(b.tick&15) && b.course_sa!=sa)) {
        b.course_sa=sa;
        for (int i=0;i<7;i++) {
            float ratio=i==3 ? b.loop.interval : ratios[i];
            if (i==1) ratio=b.loop.interval*(2+.0024f*dr.detune);
            if (i==2) ratio=2-.002f*dr.detune;
            float f=sa*ratio;
            Read r=locate(0,2*f);
            b.course[i]=(Course){(int)(2*scale*f),r.row,r.fade};
        }
    }
    if (b.stops) {
        if (dr.breath_offset) breath=sine(b.breath+dr.breath_offset);
        dr.breath_offset+=dr.breath_delta;
        float pressure=.76f+dr.depth*breath+.13f*b.pressure;
        float stops=b.stops*dr.now[REEDS];
        bellows = pressure*stops;
        float tilt=(.2f+.8f*pressure)*dr.bright;
        for (int i=0;i<3;i++) {
            const Course *c=b.course+i;
            b.reed[i]+=c->step;
            float x=sine(b.reed[i])+tilt*lookup(wt_reed,course_read(b.reed[i],c));
            mix(lr,x*pressure*stops*(i?.030f:.052f),dr.pan[i]);
        }
    }
    if (!b.strings) return;
    float strings=.047f*b.strings*dr.now[STRINGS];
    if ((b.drones&2) && --b.wait<=0) {
        int i=b.next;
        plucked=i;
        pluck_age=0;
        b.next=(i+1)%4;
        float human=dr.now[HUMAN];
        b.wait=(int)(.5f*rate*(gaps[i]+.048f*human*noise())/dr.now[PLUCK]);
        float tail=bridge(b.string[i],b.course+3+i,b.edge[i],b.pick[i],b.morph);
        mix(b.residue,strings*b.level[i]*(1-b.pick[i])*tail*b.loop.bed,dr.pan[i+3]);
        b.pick[i]=1;
        b.level[i]=.94f+.12f*human*noise();
        b.edge[i]=1;
    }
    for (int i=0;i<4;i++) {
        const Course *c=b.course+3+i;
        b.string[i]+=c->step;
        if (!b.level[i]) continue;
        b.level[i]*=dr.loss;
        b.edge[i]*=body*body;
        b.pick[i]*=flash*flash;
        if (!(b.tick&63)) {
            b.level[i]=clean(b.level[i]);
            b.edge[i]=clean(b.edge[i]);
            b.pick[i]=clean(b.pick[i]);
        }
        float x=bridge(b.string[i],c,b.edge[i],b.pick[i],b.morph);
        mix(lr,strings*b.level[i]*(1-b.pick[i])*x,dr.pan[i+3]);
    }
}

static float vowel(Key *k, float f)
{
    static Bank const banks[][2]={{wt_low_a,wt_low_e},{wt_mid_a,wt_mid_e},
        {wt_high_a,wt_high_e},{wt_top_a,wt_top_e}};
    Read r=locate(k->phase,f);
    int i=f<220 ? 0 : f<440 ? 1 : 2;
    float t=limit(f*(1.f/110)*(i==0?1:i==1?.5f:.25f)-1,0,1);
    float color=.45f*b.pressure+.55f*b.morph;
    float a=lookup(banks[i][0],r), e=lookup(banks[i][1],r);
    a+=t*(lookup(banks[i+1][0],r)-a);
    e+=t*(lookup(banks[i+1][1],r)-e);
    return a+color*(e-a);
}

static float scan(const int16_t table[6][257], Read r)
{
    const int16_t *d=table[r.row]+r.i;
    float x=d[0]+r.t*(d[1]-d[0]);
    if (r.fade>0) {
        float y=0;
        if (r.row<5) {
            d=table[r.row+1]+r.i;
            y=d[0]+r.t*(d[1]-d[0]);
        }
        x+=r.fade*(y-x);
    }
    return x;
}

/* No secondary oscillator or intrinsic vibrato on the jawari patch. Most
   notes use only the first band. Still check actual bent pitch every sample. */
static inline float contact(Key *k, uint32_t q, int i)
{
    int j=q>>24;
    float t=(int)(q&16777215u)*(1.f/16777216);
    const int16_t *d=k->wire[i][0]+j;
    float wire=d[0]+t*(d[1]-d[0]);
    if (i<23) {
        d=k->wire[i+1][0]+j;
        wire+=(k->frame-i)*(d[0]+t*(d[1]-d[0])-wire);
    }
    return wire;
}

static inline void advance_contact(Key *k, int i)
{
    if (i<23) {
        k->frame+=k->stride;
        if (k->frame>=i+1) k->stride*=1.f/1.22f;
    }
}

static float sitar(Key *k, float a, float pitch, float *send)
{
    int i=(int)k->frame;
    float attack=.019f*k->flash*(k->velocity*k->flash);
    float vibrato=b.morph ? sine(k->lfo)*(1-k->flash)*(.006f*b.morph) : 0;
    float f=k->hz*pitch*(1+vibrato+attack);
    uint32_t q=k->phase+=(int)(scale*limit(f,1,.49f*rate));
    float wire, fundamental=sine(q+0x40000000u);
    if (f*(32*inverse)<=.36f) wire=contact(k,q,i);
    else {
        Read r=locate(q,f);
        r.i=q>>24;
        r.t=(int)(q&16777215u)*(1.f/16777216);
        wire=scan(k->wire[i],r);
        if (i<23) wire+=(k->frame-i)*(scan(k->wire[i+1],r)-wire);
        fundamental*=band(f);
    }
    k->lfo+=k->speed;
    advance_contact(k,i);
    float transient=0;
    if (k->chirp) {
        float pick=noise();
        k->air+=air*(pick-k->air);
        transient=k->chirp*(.83f*pick-.62f*k->air);
    }
    float color=k->color+.14f*b.pressure+.18f*b.morph;
    float x=.084f*(color*(wire*(1.f/4096))+(1-color)*fundamental+transient);
    *send+=1.45f*a*x;
    return x;
}

static float melody(Key *k, float a, float breath, float pitch, float *send)
{
    float v=k->velocity, p=b.pressure;
    const Patch *patch=patches+k->type;
    float x;
    float lfo=sine(k->lfo);
    k->lfo+=k->speed;
    float f=k->hz*pitch*(1+lfo*(1-k->flash)*(patch->vibrato+.006f*b.morph)
        +patch->scoop*k->flash*(patch->decay<1 ? v*k->flash : 1));
    k->phase+=(int)(scale*limit(f,1,.49f*rate));
    float second=f*patch->detune;
    if (second) k->second+=(int)(scale*limit(second,1,.49f*rate));
    uint32_t q=k->phase;
    switch (k->type) {
    case T_HARMONIUM:
        x=.106f*(reeds(q,f,(.66f+.48f*v+.4f*p)*(1-.66f*k->flash))
            +.24f*reeds(k->second*2,f*2.0066f,.7f))*(1+.035f*breath);
        break;
    case T_BANSURI:
        k->air+=air*(noise()-k->air);
        k->wind+=.24f*air*(k->air-k->wind);
        x=.146f*(sine(q)*band(f)+(.07f+.21f*p+.09f*v)*sine(q*2)*band(f*2)
            +(.13f-.08f*v)*sine(q*3)*band(f*3)
            +(.072f+.31f*k->flash)*(k->air-k->wind))*(1+.024f*lfo);
        break;
    case T_SAROD: case T_SANTOOR: case T_VEENA: case T_DOTARA: {
        Read r=locate(q,f);
        float edge=k->edge*(.45f+.55f*v+.2f*p);
        if (k->type==T_VEENA) edge*=1-.82f*k->flash;
        x=lookup(k->core,r)+edge*lookup(k->bright,r)+.31f*k->chirp*noise();
        if (k->type==T_SANTOOR) x=.8f*x+.36f*sine(k->second)*band(second);
        x*=.116f;
        if (k->type==T_SAROD) *send+=.68f*a*x;
        break;
    }
    case T_JALTARANG:
        x=.142f*(sine(q)*band(f)+k->edge*(.49f*sine(k->second)*band(second)
            +.26f*k->flash*sine(k->second*2)*band(2*second))+.19f*k->chirp*noise());
        break;
    case T_SARANGI: case T_SHEHNAI: case T_RAVANHATTA: {
        Read r=locate(q,f);
        int reed=k->type==T_SHEHNAI;
        float rasp=reed ? .26f+.6f*p : k->type==T_SARANGI ? .11f+.24f*p : .54f+.31f*v;
        k->wind+=air*(noise()-k->wind);
        x=(reed?.083f:.103f)*(lookup(k->core,r)+rasp*(lookup(k->bright,r)
            +(.13f+.58f*k->flash)*k->wind))*(1+.055f*lfo+(reed?.07f*breath:0));
        if (k->type==T_SARANGI) *send+=.55f*a*x;
        break;
    }
    case T_VOWEL:
        x=.135f*vowel(k,f);
        break;
    default:
        x=.085f*(sine(q)*band(f)+.78f*sine(k->second)*band(f*1.0033f)
            +(.33f+.19f*lfo)*sine(q*2)*band(f*2)
            +(.21f+.17f*breath)*sine(k->second*3)*band(f*3.01f)
            +(.11f+.24f*b.morph)*sine(q*5)*band(f*5));
    }
    k->edge=clean(k->edge*patch->brightness);
    return x;
}

static float play(Key *k, float breath, float pitch, float *send)
{
    if (k->held) k->env+=k->attack*(1-k->env);
    else k->env*=k->release;
    float a=k->env*k->velocity*k->body*(.9f+.25f*b.pressure);
    if (k->latched) a*=b.loop.latch;
    float x=k->type==T_SITAR ? sitar(k,a,pitch,send) : melody(k,a,breath,pitch,send);
    k->age++;
    k->flash*=flash;
    k->chirp*=click;
    if (!(k->age&63)) {
        /* For sitar, .019*flash^2 below half a float ulp cannot alter
           1+attack. Keep flash live during Explore's vibrato fade-in. */
        if (k->type==T_SITAR && !b.morph && k->flash<.0017f) k->flash=0;
        else k->flash=clean(k->flash);
        if (k->chirp<1.e-8f) k->chirp=0;
    }
    k->body*=patches[k->type].decay;
    if (k->body*k->env<.0002f && (!k->held || k->age>128)) k->active=0;
    return k->last=x*a;
}

static inline float reflection(Line *d, float pole)
{
    return d->low=clean(d->low+pole*(d->data[d->pos]-d->low));
}

/* A settled pick is at least 146 ms old (>300 envelope time constants).
   Only the body and release still move. Keep the LFO phase running for
   instant re-entry to Explore, and both jawari dimensions at DAC rate. */
static inline float sustain(Key *k, int step, float *send)
{
    uint32_t q=k->phase+=step;
    int i=(int)k->frame;
    float wire=contact(k,q,i);
    advance_contact(k,i);
    k->lfo+=k->speed;
    if (!k->held) k->env*=k->release;
    float a=k->env*k->velocity*k->body*.9f;
    if (k->latched) a*=b.loop.latch;
    k->age++;
    float x=.084f*(k->wire_gain*wire+k->sine_gain*sine(q+0x40000000u));
    *send+=1.45f*a*x;
    k->body*=patches[T_SITAR].decay;
    if (k->body*k->env<.0002f) k->active=0;
    return k->last=x*a;
}

static inline void reflect(Line *d, float x)
{
    d->data[d->pos]=x;
    if (++d->pos==d->len) d->pos=0;
}

static FX_RAM void room(float *lr)
{
    Line *lines=b.room;
    float pole=fx.now.pole, loop=fx.now.loop;
    float y[]={reflection(lines,pole),reflection(lines+1,pole),
               reflection(lines+2,pole),reflection(lines+3,pole)};
    if (fx.space==2) {
        for (int i=0;i<LINES;i++) {
            Line *d=lines+i;
            /* Plate: short Schroeder allpasses in unused line tails. */
            static const int lengths[]={43,71,107,149};
            int j=fx.diffuser[i];
            float *slot=d->data+SPACE-lengths[i]+j;
            float delayed=fx.cold && b.room[3].len-fx.cold<=lengths[i] ? 0 : *slot;
            y[i]=clean(delayed-.61f*d->low);
            *slot=clean(d->low+.61f*y[i]);
            fx.diffuser[i]=j+1==lengths[i] ? 0 : j+1;
        }
    }
    /* Orthogonal Hadamard mixing, loop gain 0.22..0.92. */
    float a=y[0]+y[1], e=y[2]+y[3], returns[4];
    if (fx.space==1) {
        /* Cyclic permutation of a Householder reflection. */
        float s=a+e;
        returns[0]=2*y[1]-s;
        returns[1]=2*y[2]-s;
        returns[2]=2*y[3]-s;
        returns[3]=2*y[0]-s;
    } else {
        float c=y[0]-y[1], g=y[2]-y[3];
        returns[0]=a+e;
        returns[1]=c+g;
        returns[2]=a-e;
        returns[3]=c-g;
    }
    reflect(lines,lr[0]+loop*returns[0]);
    reflect(lines+1,lr[1]+loop*returns[1]);
    reflect(lines+2,lr[0]+loop*returns[2]);
    reflect(lines+3,lr[1]+loop*returns[3]);
    float wet=(.065f+.077f*b.morph)*fx.now.level;
    lr[0]+=wet*(y[0]+y[3]);
    lr[1]+=wet*(y[1]+y[2]);
}

static FX_RAM float tap(int lag)
{
    int p=fx.echo.write-lag;
    return fx.echo.valid<lag ? 0 : fx.tape[p<0 ? p+TAPE : p];
}

typedef struct { float left,right,feedback; } Return;

static FX_RAM Return read_heads(Heads h)
{
    float l=tap(h.left), f=fx.now.regen;
    float old=fx.echo.feedback;
    if (h.type==1) {
        /* Single tape head: lossy, soft-kneed recirculation. */
        float send=f*l/(1+fabsf(l)*(1.f/32768));
        return (Return){l,l,old+.26f*(send-old)};
    }
    float r=tap(h.right);
    if (h.type==2) {
        /* One complete round trip is two bounces. */
        return (Return){l,f*r,f*f*r};
    }
    float send=(.18f*l+.28f*r)*(f*(1.f/.46f));
    return (Return){l,r,old+.63f*(send-old)};
}

static FX_RAM void echo_tick(float *lr, float mono)
{
    Echo *e=&fx.echo;
    int half=5*fx.div, len=2*half+1;
    e->input[e->head]=e->input[e->head+len]=mono;
    if (++e->head==len) e->head=0;
    if (!e->phase) {
        const float *mid=e->input+e->head+half;
        float x=mid[0]*fx.fir[0];
        for (int i=1;i<=half;i++) x+=(mid[-i]+mid[i])*fx.fir[i];
        Return out=read_heads(fx.current);
        if (fx.changing) {
            /* Finish this pair before accepting another encoder position. */
            if (!fx.blend) fx.next=fx.wanted;
            Return next=read_heads(fx.next);
            fx.blend+=fx.increment;
            if (fx.blend>=1) {
                fx.current=fx.next;
                fx.blend=0;
                fx.changing=moving_heads();
                out=next;
            } else {
                out.left+=fx.blend*(next.left-out.left);
                out.right+=fx.blend*(next.right-out.right);
                out.feedback+=fx.blend*(next.feedback-out.feedback);
            }
        }
        for (int i=0;i<2;i++) {
            float *h=e->taps[i];
            h[3]=h[2]; h[2]=h[1]; h[1]=h[0];
            h[0]=i ? out.right : out.left;
        }
        /* Darken each generation. Truncate toward zero so even one-count
           repeats die; no quantizer limit cycle. */
        e->feedback=clean(out.feedback);
        fx.tape[e->write]=(int16_t)limit(x+e->feedback,-32767,32767);
        if (++e->write==TAPE) e->write=0;
        if (e->valid<TAPE) e->valid++;
    }
    const float *s=fx.spline[e->phase];
    for (int i=0;i<2;i++) {
        const float *h=e->taps[i];
        lr[i]+=fx.now.send*(s[0]*h[0]+s[1]*h[1]+s[2]*h[2]+s[3]*h[3]);
    }
    if (++e->phase==fx.div) e->phase=0;
}

static void advance_ramps(void)
{
    if (fx.ramp) {
        if (--fx.ramp) {
            fx.now.loop+=fx.step.loop;
            fx.now.pole+=fx.step.pole;
            fx.now.regen+=fx.step.regen;
        } else {
            fx.now.loop=fx.goal.loop;
            fx.now.pole=fx.goal.pole;
            fx.now.regen=fx.goal.regen;
        }
    }
    if (fx.send_ramp) {
        if (--fx.send_ramp) fx.now.send+=fx.step.send;
        else {
            fx.now.send=fx.goal.send;
            if (!fx.now.send) memset(&fx.echo,0,sizeof fx.echo);
        }
    }
    if (fx.level_ramp) {
        if (--fx.level_ramp) fx.now.level+=fx.step.level;
        else {
            fx.now.level=fx.goal.level;
            if (!fx.now.level) space_setup(fx.requested);
            if (fx.goal.level!=fx.target_level) {
                Controls g=fx.goal;
                g.level=fx.target_level;
                slew(g);
            }
        }
    }
}

static FX_RAM void effects(float *lr)
{
    float mono=lr[0]+lr[1];
    if (fx.now.level) {
        /* Invalidate old returns on re-entry without clearing 38 KB at once. */
        if (fx.cold) {
            int age=b.room[LINES-1].len-fx.cold--;
            for (int i=0;i<LINES;i++) {
                Line *d=b.room+i;
                if (age<d->len) d->data[d->pos]=0;
            }
        }
        room(lr);
    }
    if (fx.now.send) echo_tick(lr,mono);
}

/* Low-register backing runs at half rate. An eight-point half-sample
   interpolator preserves DC and delays both channels by eight DAC frames.
   Lead excitation and pitch bends stay at full rate. */
static void backing(float *lr, float breath)
{
    if (b.subphase) {
        b.subphase=0;
        for (int i=0;i<2;i++) {
            const float *h=b.accompaniment[i];
            lr[i]+=(-5*(h[0]+h[7])+49*(h[1]+h[6])-245*(h[2]+h[5])+1225*(h[3]+h[4]))/2048.f;
        }
        return;
    }
    b.subphase=1;
    float pair[2]={0,0};
    drones(pair,breath);
    if (b.loop.bed!=1) { pair[0]*=b.loop.bed; pair[1]*=b.loop.bed; }
    for (int i=0;i<2;i++) for (int j=0;j<2;j++) {
        Head *h=&b.head[i][j];
        if (h->active) mix(pair,drum(h,i,&b.seed),i?-.12f:.12f);
    }
    if (b.loop.pads) {
        b.loop.pads=0;
        for (int i=0;i<2;i++) for (int j=0;j<2;j++) {
            Head *h=&b.loop.pad[i][j];
            if (!h->active) continue;
            mix(pair,drum(h,i,&b.loop.seed),i?-.12f:.12f);
            b.loop.pads|=h->active;
        }
    }
    for (int i=0;i<2;i++) {
        float *h=b.accompaniment[i];
        for (int j=7;j;j--) h[j]=h[j-1];
        h[0]=pair[i];
        lr[i]+=h[4];
    }
}

static inline void resonate(Ring *r,float excitation,float *lr,float pan)
{
    float x=r->c*r->x-r->s*r->y+excitation;
    r->y=r->s*r->x+r->c*r->y;
    r->x=x;
    mix(lr,.26f*x,pan);
}

static float glide_pitch(float x, float target)
{
    x+=slow*(target-x);
    return fabsf(target-x)<.00012f ? target : x;
}

static void smooth_controls(void)
{
    float pressure=b.pressure, mix_level=b.mix, morph=b.morph;
    b.pressure=clean(b.pressure+fast*(b.force-b.pressure));
    b.mix=clean(b.mix+fast*(b.drum-b.mix));
    b.bend+=fast*(b.ratio-b.bend);
    b.sa+=fast*(b.tuning-b.sa);
    dr.reference+=fast*(dr.goal-dr.reference);
    if (fabsf(dr.goal-dr.reference)<.00003f) dr.reference=dr.goal;
    if (fabsf(b.bend-b.ratio)<.00003f*b.ratio) b.bend=b.ratio;
    b.pull=glide_pitch(b.pull,b.target);
    b.pitch=b.bend*(1+b.pull);
    if (fabsf(b.sa-b.tuning)<.00003f*b.tuning) b.sa=b.tuning;
    b.morph=clean(b.morph+slow*(b.explore-b.morph));
    /* Stop only at the actual floating-point fixed point, never truncate a
       bend, an expression fade or a retune to meet the timing budget. */
    if (!(b.tick&31) && b.bend==b.ratio && b.pull==b.target && b.sa==b.tuning && dr.reference==dr.goal &&
        b.pressure==pressure && b.mix==mix_level && b.morph==morph) b.smoothing=0;
}

static float approach(float x,float target)
{
    return fabsf(x-target)<.00005f ? target : x+fast*(target-x);
}

static void glide_loop(void)
{
    Loop *l=&b.loop;
    l->latch=approach(l->latch,l->target_latch);
    l->bed=approach(l->bed,l->target_bed);
    if (l->interval!=l->target_interval) {
        l->interval=approach(l->interval,l->target_interval);
        if (!(b.tick&15) || l->interval==l->target_interval) b.course_sa=0;
    }
    l->ramp=l->bed!=l->target_bed || l->latch!=l->target_latch || l->interval!=l->target_interval;
}

/* Carry the displaced tail through the same short fade as voice theft.
   Keep both oscillator phases, pan, pitch controls and the original patch. */
static void repick(Key *k,float *lr)
{
    mix(lr,k->last,k->pan);
    mix(b.residue,k->last,k->pan);
    k->age=0;
    k->env=k->frame=0;
    k->body=.78f;
    k->edge=k->flash=.85f;
    k->chirp=.45f;
    k->stride=250*inverse*(1.55f-.55f*k->velocity+k->pan);
    k->repeat=b.loop.period;
}

void ens_tick(float *left, float *right)
{
    if (b.smoothing) smooth_controls();
    if (b.phrase!=b.phrase_target) b.phrase=glide_pitch(b.phrase,b.phrase_target);
    if (b.loop.ramp) glide_loop();
    b.breath+=(uint32_t)(.217f*scale);
    float breath=sine(b.breath), send=0;
    float lr[]={b.residue[0],b.residue[1]};
    backing(lr,breath);
    if (expression.depth || expression.remaining || expression.offset) ornament_tick();
    float live=b.pitch*dr.reference;
    int plain=!b.morph && !b.pressure;
    for (int i=0;i<KEYS;i++) {
        Key *k=b.key+i;
        if (!k->active) continue;
        if (k->repeat && !--k->repeat) repick(k,lr);
        Slide *s=expression.slide+i;
        if (s->left || s->velocity) slide_tick(k,s);
        float pitch=live;
        unsigned slot=(unsigned)k->id-TAKE_ID;
        if (slot<2*KEYS) {
            /* On release keep this note's pitch even if its ID is reused. */
            float *x=expression.take+i;
            if (k->held && *x!=expression.target[slot]) *x=approach(*x,expression.target[slot]);
            pitch=dr.reference*(1+*x);
        } else if (b.phrase && (unsigned)(k->id-33*128)<3) pitch*=1+b.phrase;
        else if (expression.offset && !k->latched && k->id<33*128)
            pitch*=1+expression.offset*touch[k->type].range;
        /* Retain the settled sitar shortcut under tuning and bends, but
           never read the lowest bank beyond its anti-aliasing threshold. */
        int step=plain && !k->flash ? k->step : 0;
        if (step && pitch!=1) {
            float f=k->hz*pitch;
            step=f*(32*inverse)<=.36f ? (int)(scale*f) : 0;
        }
        float sample=step ? sustain(k,step,&send) : play(k,breath,pitch,&send);
        mix(lr,sample,k->pan);
    }
    if (send) b.ringing=(uint32_t)(rate*5);
    float excitation=send*(4*inverse);
    if (b.ringing) {
        resonate(b.sympathetic,excitation,lr,-.2f);
        resonate(b.sympathetic+1,excitation,lr,-.1f);
        resonate(b.sympathetic+2,excitation,lr,0);
        resonate(b.sympathetic+3,excitation,lr,.1f);
        resonate(b.sympathetic+4,excitation,lr,.2f);
    }
    if (b.ringing && !--b.ringing) for (int i=0;i<5;i++)
        b.sympathetic[i].x=b.sympathetic[i].y=0;
    if (!(++b.tick&63) && b.ringing) for (int i=0;i<5;i++) {
        Ring *r=b.sympathetic+i;
        r->x=clean(r->x);
        r->y=clean(r->y);
    }
    for (int i=0;i<2;i++) b.residue[i]=clean(b.residue[i]*choke);
    mod_tick(lr);
    if (fx.ramp|fx.send_ramp|fx.level_ramp) advance_ramps();
    FX_CALL(effects)(lr);
    for (int i=0;i<2;i++) {
        b.dc[i]=clean(b.dc[i]+(49*inverse)*(lr[i]-b.dc[i]));
        lr[i]-=b.dc[i];
    }
    if (dr.tick) {
        float x=dr.tick*sine(dr.phase+=dr.step);
        lr[0]+=x; lr[1]+=x;
        dr.tick*=click;
        if (dr.tick<.00001f) dr.tick=0;
    }
    float over=fmaxf(fabsf(lr[0]),fabsf(lr[1]))-.64f;
    float gain=over>0 ? (.64f+.24f*over/(.24f+over))/(.64f+over) : 1;
    *left=lr[0]*gain;
    *right=lr[1]*gain;
}
