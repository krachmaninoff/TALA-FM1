#ifndef TALA_PRIVATE_MATH_H
#define TALA_PRIVATE_MATH_H
/* Only for ensemble, transport and tala. Not a general libm. */
static inline float rt_abs(float x) { return x < 0 ? -x : x; }
static inline float rt_max(float x,float y) { return x > y || y != y ? x : y; }
static inline float rt_min(float x,float y) { return x < y || y != y ? x : y; }

static inline float rt_timeout(float x)
{
    if (!(x >= 130000 && x <= 500000)) return 130000;
    unsigned n=(unsigned)x;
    return (float)(n+(x>n));
}

/* Taylor through degree 10; cos only sees sympathetic angles < .23 rad. */
static inline float rt_cos(float x)
{
    float z=x*x;
    return 1+z*(-.5f+z*(1.f/24+z*(-1.f/720+z*(1.f/40320-z/3628800))));
}

static inline float rt_sin(float x)
{
    /* One wavetable turn. Split pi to retain precision near the zeros. */
    if (x>4.712389f) x=(x-6.28125f)-.00193530718f;
    else if (x>1.5707963f) x=(3.140625f-x)+.00096765359f;
    float z=x*x;
    return x+x*z*(-1.f/6+z*(1.f/120+z*(-1.f/5040+z*(1.f/362880+
           z*(-1.f/39916800+z/6227020800.f)))));
}

/* exp on [-1,0] for envelopes/filters and [-ln2/2,ln2/2] for bend. */
static inline float rt_exp(float x)
{
    float p=1.f/3628800;
    p=1.f/362880+x*p;
    p=1.f/40320+x*p;
    p=1.f/5040+x*p;
    p=1.f/720+x*p;
    p=1.f/120+x*p;
    return 1+x*(1+x*(.5f+x*(1.f/6+x*(1.f/24+x*p))));
}

static inline float rt_bend(float x)
{
    static const float octave[]={.25f,.5f,1,2,4};
    if (!(x>=-2 && x<=2)) return 1;
    int n=(int)(x+(x<0 ? -.5f : .5f));
    return octave[n+2]*rt_exp((x-n)*.69314718056f);
}

#define fabsf rt_abs
#define fmaxf rt_max
#define fminf rt_min
#define ceilf rt_timeout
#define cosf rt_cos
#define sinf rt_sin
#define expf rt_exp
#define exp2f rt_bend
#endif
