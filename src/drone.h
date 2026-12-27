/* Private to ensemble.c. The reference multiplies nominal pitch once, at
   synthesis, so held notes, slides and ringing drum heads track edits too. */
enum { STRINGS, REEDS, STRING_PAN, REED_PAN, PLUCK, BUZZ, DECAY, HUMAN,
       BELLOWS, DEPTH, BEAT, BRIGHT, KNOBS };
static struct {
    float now[KNOBS], target[KNOBS], pan[7];
    float slew, loss, depth, bright, buzz, detune, reference, goal;
    int moving;
    uint32_t breath_offset, breath_delta;
    uint32_t phase, step;
    float tick;
} dr
#ifdef TALA_PI32_SINGLE_CORE
    __attribute__((section(".pool")))
#endif
;

static void drone_controls(void)
{
    const float *x=dr.now;
    /* Preserve the original stereo spread at centre; fold into one
       channel at either end without changing mono level. */
    for (int i=0;i<7;i++) {
        float p=2*x[i<3 ? REED_PAN : STRING_PAN]-1;
        dr.pan[i]=p+(1-fabsf(p))*.12f*(i<3 ? i-1.f : i-4.5f);
    }
    float loss=1-.47f*(1-body)*(1.5f-x[DECAY])*(1.5f-x[DECAY]);
    dr.loss=loss*loss;
    dr.buzz=2*x[BUZZ];
    dr.depth=.21f*x[DEPTH];
    dr.bright=2*x[BRIGHT];
    /* Offset from the live breath oscillator, two DAC frames per tick. */
    dr.breath_delta=(uint32_t)(int)((x[BELLOWS]-.5f)*.65f*scale);
    if (dr.detune!=x[BEAT]) {
        dr.detune=x[BEAT];
        b.course_sa=0;
    }
}

/* Coefficients change at most every 16 DAC frames, only during edits. */
static void drone_slew(void)
{
    dr.moving=0;
    for (int i=0;i<KNOBS;i++) {
        float diff=dr.target[i]-dr.now[i];
        if (fabsf(diff)<.00005f) dr.now[i]=dr.target[i];
        else { dr.now[i]+=dr.slew*diff; dr.moving=1; }
    }
    drone_controls();
}

void ens_drone(uint8_t controls[3][4],int cents)
{
    for (int i=0;i<KNOBS;i++) {
        float x=controls[i/4][i%4];
        x=(i==PLUCK ? limit(x,50,200) : limit(x,0,100))*.01f;
        if (i==PLUCK && dr.now[i]!=x) {
            /* Preserve elapsed fraction, including mid-cycle speed edits. */
            b.wait=(int)(b.wait*dr.now[i]/x+.5f);
            dr.now[i]=x;
        }
        if (x!=dr.target[i]) dr.moving=1;
        dr.target[i]=x;
        if (!b.tick) dr.now[i]=x;
    }
    if (!b.tick) drone_slew();
    float goal=1+pitch_offset(limit(cents,-100,100)*(.69314718056f/1200));
    if (dr.goal!=goal) {
        dr.goal=goal;
        if (!b.tick) dr.reference=goal;
        else b.smoothing=1;
        tune(b.tuning,goal);
    }
}

static void drone_reset(void)
{
    uint8_t defaults[3][4]={{100,100,50,50},{100,50,50,50},{50,50,50,50}};
    memset(&dr,0,sizeof dr);
    dr.slew=1-decay(.012f/16);
    ens_drone(defaults,0);
}

void ens_click(int accent)
{
    dr.phase=0;
    dr.step=(uint32_t)(scale*(accent ? 1760 : 1175));
    dr.tick=accent ? .19f : .13f;
}
