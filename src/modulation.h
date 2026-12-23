/* Private to ensemble.c. One audio owner, no allocation or block dependency. */
#ifndef TALA_MODULATION_H
#define TALA_MODULATION_H

enum { M_BLOCK=64, M_SLOT=M_BLOCK/4, M_RING=1504, M_EQ=1, M_CH=2, M_PH=4, M_TR=8 };
enum { M_LOW, M_MID, M_HIGH, M_FREQ, M_CHMIX, M_CHRATE, M_CHDEPTH, M_CHWIDTH,
       M_PHMIX, M_PHRATE, M_PHDEPTH, M_FB, M_DEPTH, M_RATE, M_SHAPE, M_WIDTH, M_COUNT };
typedef struct { float lo, hi, bp, lp, ap[5]; } ModChannel;
typedef struct { float value, step; } ModRamp;
static struct {
    unsigned active, wanted, moving, left, write, slot, ramp;
    float low, high;
    ModRamp eq[8], chorus, delay[2], pole, phase, feedback, gain[2];
    ModChannel channel[2];
    uint32_t c, p, t, dc, dp, dt, cw, tw;
    unsigned warm, code[4];
    float fs, turn, slew, warm_step, rad, now[M_COUNT], goal[M_COUNT];
    float ring[M_RING+1];
} mod_state;
typedef char ModBudget[sizeof mod_state <= 6800 ? 1 : -1];

static void mod_reset(float rate)
{
    memset(&mod_state,0,sizeof mod_state);
    mod_state.fs=limit(rate,32000,96000);
    mod_state.turn=(4294967296.f*M_BLOCK)/mod_state.fs;
    /* Two legacy 32-frame smoothing updates folded into one. */
    float step=(.5f*M_BLOCK/0.009f)/mod_state.fs;
    mod_state.slew=step*(2-step);
    mod_state.warm_step=125.f/mod_state.fs;
    float a=3.14159265f/mod_state.fs, x=4000*a;
    mod_state.rad=1000*a;
    mod_state.low=(400*a)/(1+200*a);
    x*=1+x*x*(1.f/3+x*x*.14f);
    mod_state.high=2*x/(1+x);
    mod_state.eq[0].value=mod_state.eq[6].value=1;
    mod_state.gain[0].value=mod_state.gain[1].value=1;
}

static void mod_config(int p[FX_PAGES][4],unsigned bypass)
{
    for (unsigned j=0;j<4;j++) {
        int *v=p[FX_EQ+j];
        unsigned bit=1u<<j, code=0;
        if (!(bypass & (1u<<(FX_EQ+j))) && (j ? v[0] : v[0]!=50 || v[1]!=50 || v[2]!=50))
            code=1u+(unsigned)v[0]+((unsigned)v[1]<<7)+((unsigned)v[2]<<14)+((unsigned)v[3]<<21);
        if (code==mod_state.code[j]) continue;
        mod_state.code[j]=code;
        mod_state.wanted=(mod_state.wanted&~bit)|(code ? bit : 0);
        mod_state.moving|=bit;
        for (unsigned k=0;k<4;k++) {
            unsigned i=4*j+k;
            /* Fade only the levels on bypass; don't sweep parked taps. */
            int level=j ? !k : k<3;
            float x=limit((float)v[k],0,100)*.01f;
            if (!code) x=level ? 0 : mod_state.goal[i];
            else if (i<3) x=exp2f((x-.5f)*3.9863137f)-1;
            if (!(mod_state.active&bit)) mod_state.now[i]=level ? 0 : x;
            mod_state.goal[i]=x;
        }
    }
}

static void mod_ramp(ModRamp *r,float to)
{
    r->step=(to-r->value)*(1.f/M_BLOCK);
}

static float mod_next(ModRamp *r)
{
    return r->value+=r->step;
}

static uint32_t mod_advance(float base,float span,float x)
{
    return (uint32_t)limit(mod_state.turn*(base+span*x*x),0,100000000.f);
}

static float mod_trem(float depth,float shape,uint32_t angle)
{
    float x=sine(angle);
    return 1-.5f*depth*(1+x+shape*(limit(5*x,-1,1)-x));
}

/* Separate the four control jobs so their worst cases don't coincide. */
static void mod_control(unsigned slot)
{
    unsigned bit=1u<<slot, i=4*slot;
    mod_state.active|=mod_state.wanted&bit;
    if (!(mod_state.active&bit)) return;
    float *v=mod_state.now;
    unsigned changed=mod_state.moving&bit;
    if (changed) {
        unsigned rest=0;
        for (unsigned j=i;j<i+4;j++) {
            float d=mod_state.goal[j]-v[j];
            if (fabsf(d)<.0001f) v[j]=mod_state.goal[j];
            else { v[j]+=d*mod_state.slew; rest=1; }
        }
        if (!rest) {
            mod_state.moving&=~bit;
            if (!(mod_state.wanted&bit)) {
                mod_state.active&=~bit;
                if (bit==M_CH) {
                    mod_state.warm=0;
                    mod_state.chorus.value=0;
                }
                if (bit==M_PH) mod_state.phase.value=0;
                if (bit==M_TR) mod_state.gain[0].value=mod_state.gain[1].value=1;
                for (int j=0;j<2;j++) {
                    ModChannel *s=&mod_state.channel[j];
                    if (bit==M_EQ) s->lo=s->hi=s->lp=s->bp=0;
                    if (bit==M_PH) memset(s->ap,0,sizeof s->ap);
                }
                if (bit!=M_EQ) return;
            }
        }
    }
    if (bit==M_EQ) {
        for (int j=0;j<2;j++) {
            ModChannel *s=&mod_state.channel[j];
            s->lo=clean(s->lo); s->hi=clean(s->hi);
            s->lp=clean(s->lp); s->bp=clean(s->bp);
        }
        if (!changed) return;
        /* Same bilinear filters, expressed as direct + state terms. */
        float x=mod_state.rad*exp2f(4*v[M_FREQ]-2);
        float g=x*(1+x*x*(1.f/3+x*x*.14f));
        float norm=1/(1+g*(g+1)), l=.5f*mod_state.low, h=1-.5f*mod_state.high;
        float target[8]={1+l*v[M_LOW],(1-l)*v[M_LOW],v[M_MID],g*norm,
                         2*(1-g*g)*norm,(g-1-g*g)*norm,1+h*v[M_HIGH],-h*v[M_HIGH]};
        int cold=!mod_state.eq[3].value;
        mod_state.ramp=(mod_state.ramp&~bit)|(mod_state.moving&bit);
        for (int j=0;j<8;j++) {
            ModRamp *r=&mod_state.eq[j];
            if (!(mod_state.moving&M_EQ) || (cold && j>=3 && j<=5)) r->value=target[j];
            mod_ramp(r,target[j]);
        }
    }
    if (bit==M_CH) {
        if (changed) {
            mod_state.cw=(uint32_t)limit(2147483648.f*v[M_CHWIDTH],0,2147483648.f);
            mod_state.dc=mod_advance(.12f,2.4f,v[M_CHRATE]);
        }
        mod_state.c+=mod_state.dc;
        for (int j=0;j<2;j++) {
            float d=mod_state.fs*(.011f+.004f*v[M_CHDEPTH]*sine(mod_state.c+(j?mod_state.cw:0)));
            d=limit(d,4,M_RING-4);
            if (!mod_state.warm) mod_state.delay[j].value=d;
            mod_ramp(&mod_state.delay[j],d);
        }
        /* Refill before unmuting. No ring clear in the ISR. */
        if (changed || (mod_state.ramp&M_CH) || mod_state.warm<.024f*mod_state.fs) {
            float fade=limit(mod_state.warm*mod_state.warm_step-2,0,1);
            if (fade<1) mod_state.warm+=M_BLOCK;
            mod_state.ramp|=M_CH;
            if (fade==1 && !(mod_state.moving&M_CH)) {
                mod_state.chorus.value=.5f*v[M_CHMIX];
                mod_state.ramp&=~M_CH;
            } else mod_ramp(&mod_state.chorus,.5f*v[M_CHMIX]*fade);
        }
    }
    if (bit==M_PH) {
        for (int j=0;j<2;j++) for (int k=0;k<5;k++)
            mod_state.channel[j].ap[k]=clean(mod_state.channel[j].ap[k]);
        if (changed) mod_state.dp=mod_advance(.06f,2.94f,v[M_PHRATE]);
        mod_state.p+=mod_state.dp;
        float x=1+.8f*v[M_PHDEPTH]*sine(mod_state.p);
        float g=mod_state.rad*x*x;
        mod_ramp(&mod_state.pole,(1-g)/(1+g));
        if (changed) {
            mod_state.ramp=(mod_state.ramp&~bit)|(mod_state.moving&bit);
            if (mod_state.ramp&bit) {
                mod_ramp(&mod_state.phase,.5f*v[M_PHMIX]);
                mod_ramp(&mod_state.feedback,.72f*v[M_FB]);
            } else {
                mod_state.phase.value=.5f*v[M_PHMIX];
                mod_state.feedback.value=.72f*v[M_FB];
            }
        }
    }
    if (bit==M_TR) {
        if (changed) {
            mod_state.tw=(uint32_t)limit(2147483648.f*v[M_WIDTH],0,2147483648.f);
            mod_state.dt=mod_advance(.5f,14.f,v[M_RATE]);
        }
        mod_state.t+=mod_state.dt;
        for (int j=0;j<2;j++)
            mod_ramp(&mod_state.gain[j],mod_trem(v[M_DEPTH],v[M_SHAPE],mod_state.t+(j?mod_state.tw:0)));
    }
}

static float mod_equalize(ModChannel *s,float x)
{
    const ModRamp *e=mod_state.eq;
    float lo=s->lo, hi=s->hi;
    s->lo=lo+mod_state.low*(x-lo);
    x=e[0].value*x+e[1].value*lo;
    float u=e[3].value*x, bp=u+s->bp;
    s->bp=e[4].value*bp+s->lp;
    s->lp=e[5].value*bp-u;
    x+=e[2].value*bp;
    s->hi=hi+mod_state.high*(x-hi);
    return e[6].value*x+e[7].value*hi;
}

static float mod_tap(ModRamp *r)
{
    /* Bounded endpoints, 64 linear steps (<0.01 sample roundoff),
       four samples of guard at either end. Ring[0] mirrors the last slot. */
    float d=mod_next(r);
    unsigned n=(unsigned)d;
    int i=(int)mod_state.write-(int)n;
    if (i<=0) i+=M_RING;
    float x=mod_state.ring[i];
    return x+(d-n)*(mod_state.ring[i-1]-x);
}

static float mod_allpass(float *z,float x,float pole,float fb,float mix)
{
    float y=x+fb*(z[4]-x);
    for (int j=0;j<4;j++) {
        /* y[n] = x[n-1] + pole*(y[n-1]-x[n]) */
        float t=z[j]+pole*(z[j+1]-y);
        z[j]=y;
        y=t;
    }
    z[4]=y;
    return x+mix*(y-x);
}

static void mod_tick(float *lr)
{
    if (!(mod_state.active|mod_state.wanted)) return;
    if (!mod_state.left) {
        mod_control(mod_state.slot);
        mod_state.slot=(mod_state.slot+1)&3;
        mod_state.left=M_SLOT;
    }
    mod_state.left--;
    unsigned mask=mod_state.active, ramp=mod_state.ramp;
    float l=lr[0], r=lr[1];
    if (mask&M_EQ) {
        if (ramp&M_EQ)
            for (int j=0;j<8;j++) mod_next(&mod_state.eq[j]);
        l=mod_equalize(&mod_state.channel[0],l);
        r=mod_equalize(&mod_state.channel[1],r);
    }
    float dry_l=l, dry_r=r;
    if (mask&M_CH) {
        float mix=(ramp&M_CH) ? mod_next(&mod_state.chorus) : mod_state.chorus.value;
        float mono=.5f*(l+r);
        mod_state.ring[mod_state.write]=mono;
        if (!mod_state.write) mod_state.ring[M_RING]=mono;
        l+=mix*(mod_tap(&mod_state.delay[0])-l);
        r+=mix*(mod_tap(&mod_state.delay[1])-r);
        if (++mod_state.write==M_RING) mod_state.write=0;
    }
    if (mask&M_PH) {
        float mix=mod_state.phase.value, fb=mod_state.feedback.value;
        if (ramp&M_PH) {
            mix=mod_next(&mod_state.phase);
            fb=mod_next(&mod_state.feedback);
        }
        float pole=mod_next(&mod_state.pole);
        l=mod_allpass(mod_state.channel[0].ap,l,pole,fb,mix);
        r=mod_allpass(mod_state.channel[1].ap,r,pole,fb,mix);
        /* Two series moving notches can erase a held fundamental on one
           speaker. Keep a phase-coherent post-EQ path as their depth grows.
           Both weights are ramped 0..0.5; no change for a single effect. */
        if (mask&M_CH) {
            float keep=2.f*mix*mod_state.chorus.value;
            l+=keep*(dry_l-l);
            r+=keep*(dry_r-r);
        }
    }
    if (mask&M_TR) {
        l*=mod_next(&mod_state.gain[0]);
        r*=mod_next(&mod_state.gain[1]);
    }
    lr[0]=l; lr[1]=r;
}
#endif
