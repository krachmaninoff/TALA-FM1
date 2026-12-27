/* Standalone host test, like expression.c: measure phase as well as output. */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "../src/ensemble.c"

static float peak;
static void frame(float lr[2])
{
    ens_tick(lr,lr+1);
    for (int i=0;i<2;i++) {
        assert(fabsf(lr[i])<=.88f);
        if (fabsf(lr[i])>peak) peak=fabsf(lr[i]);
    }
}

static uint8_t defaults[3][4]={{100,100,50,50},{100,50,50,50},{50,50,50,50}};

static void run(int n)
{
    float lr[2];
    while (n-->0) frame(lr);
}

/* Zig 0.14.1 Windows x64 -O2 -ffp-contract=off, v1.1: c1d1cb3f.
   Compare locally as sinf and floating-point contraction vary by host. */
static uint32_t reference(int explicit_controls)
{
    ens_init(44100);
    if (explicit_controls) ens_drone(defaults,0);
    ens_settings(144,3,80,0);
    ens_note(60,T_HARMONIUM,240,.7f);
    ens_note(4224,T_SITAR,216,.9f);
    ens_hit(T_DHA,1);
    uint32_t hash=2166136261u;
    for (int i=0;i<44100*5;i++) {
        if (explicit_controls && !(i%1000)) {
            ens_drone(defaults,0);
            ens_backing(100,100,(i/1000)%2 ? 200 : 50,0);
        }
        if (i==44100) ens_midi_expression(2,0);
        if (i==88200) ens_midi_expression(0,0);
        if (i==132300) ens_release(60);
        float lr[2];
        frame(lr);
        uint32_t bits[2];
        memcpy(bits,lr,sizeof bits);
        for (int j=0;j<2;j++) hash=(hash^bits[j])*16777619u;
    }
    return hash;
}

static double worst;
static void check_pitch(double hz,double expected)
{
    double cents=fabs(1200*log2(hz/expected));
    if (cents>worst) worst=cents;
    assert(cents<.01);
}

static float frequency(int i)
{
    uint32_t phase=b.key[i].phase;
    run(1);
    return (b.key[i].phase-phase)/scale;
}

static void tuning(int sr)
{
    ens_init(sr);
    ens_settings(160,3,100,0);
    ens_note(60,T_SITAR,160,1);
    ens_note(4097,T_PAD,220,1);
    ens_latch(4097);
    ens_note(4226,T_PAD,240,1);
    ens_note(4227,T_PAD,320,1);
    ens_note(4231,T_PAD,440,1);
    run(sr/4);
    check_pitch(frequency(0),160);
    ens_drone(defaults,120);
    float first=frequency(0);
    assert(first>160 && first<161);
    run(sr/10);
    double up=exp2(1./12);
    check_pitch(frequency(0),160*up); /* settled low-band sitar */
    check_pitch(frequency(1),220*up);
    check_pitch(frequency(2),240*up);
    check_pitch(frequency(3),320*up);
    ens_midi_expression(2,0);
    ens_meend(3);
    ens_phrase_bend(400);
    ens_take_bend(4227,-300);
    ens_take_bend(4231,1200);
    ens_take_bend(4226,-200);
    ens_take_bend(4232,-200);
    ens_drone(defaults,-100);
    ens_settings(180,3,100,0);
    ens_drone(defaults,-100);
    run(sr/2);
    check_pitch(frequency(0),160*exp2(4./12));
    check_pitch(frequency(1),220*exp2(4./12));
    check_pitch(frequency(2),240*exp2(8./12));
    check_pitch(frequency(3),320*exp2(-3./12));
    check_pitch(frequency(4),440*exp2(8./12));
    check_pitch(fabs(atan2(b.sympathetic[0].s,b.sympathetic[0].c))*sr/6.283185307,180/up);
    assert(ens_join(60,61,T_SITAR,200,1));
    check_pitch(frequency(0),200*exp2(4./12));
    const double ratios[]={.75,2./3,15./16,.5};
    for (int i=0;i<4;i++) {
        ens_backing(100,100,100,i);
        run(sr/10);
        const double r[]={1,ratios[i]*2.0012,1.999,ratios[i],1,1.0014,.5};
        for (int j=0;j<7;j++) check_pitch(b.course[j].step/(2*scale),180*r[j]/up);
    }
    ens_hit(T_DHIN,1);
    run(2);
    for (int i=0;i<2;i++) {
        Head *h=&b.head[i][0];
        check_pitch(h->phase[3]/(2*scale),h->step[3]/(2*scale*up));
    }
}

static void takes(void)
{
    /* Reverse IDs relative to physical allocation. Sweep every live bend
       while comparing actual playback output, including the release. */
    static float ref[16000][2];
    const int bend[]={-200,0,37,600,900};
    for (int pass=0;pass<2;pass++) {
        ens_init(32000);
        for (int i=0;i<5;i++) {
            ens_note(4231-i,T_HARMONIUM,200,1);
            ens_take_bend(4231-i,bend[i]);
        }
        if (pass) {
            ens_midi_expression(-12,0);
            ens_meend(7);
            ens_phrase_bend(900);
            ens_expression(2,100,100,0);
        }
        for (int i=0;i<16000;i++) {
            if (i==4000) for (int j=0;j<5;j++) check_pitch(frequency(j),200*exp2(bend[j]/1200.));
            if (i==5000) {
                ens_take_bend(4231,900);
                float f=frequency(0);
                assert(f>200*exp2(-2./12) && f<180);
            }
            if (i==8000) {
                check_pitch(frequency(0),200*exp2(9./12));
                ens_release(4231);
                ens_take_bend(4231,-200);
            }
            if (i==9000) check_pitch(frequency(0),200*exp2(9./12));
            float lr[2];
            frame(lr);
            if (pass) assert(!memcmp(ref[i],lr,sizeof lr));
            else memcpy(ref[i],lr,sizeof lr);
        }
    }
}

static void controls(void)
{
    uint8_t p[3][4];
    memcpy(p,defaults,sizeof p);
    p[1][3]=0;
    for (int speed=50;speed<=200;speed*=2) {
        ens_init(32000);
        p[1][0]=speed;
        ens_drone(p,0);
        ens_settings(160,2,0,0);
        int frames=32000*81/speed;
        run(frames);
        assert(plucked==0);
        run(1);
        assert(plucked==1 && pluck_age==0);
    }
    ens_note(1,T_SITAR,180,1); ens_latch(1);
    int wait=b.wait, repeat=b.key[0].repeat;
    p[1][0]=100;
    ens_drone(p,0);
    assert(b.wait==2*wait && b.key[0].repeat==repeat);
    ens_backing(100,100,200,0);
    assert(b.wait==2*wait && abs(2*b.key[0].repeat-repeat)<=1);

    for (int side=0;side<2;side++) {
        ens_init(32000);
        ens_fx(0,40,65,0);
        ens_settings(160,3,0,0);
        p[0][0]=side ? 0 : 100;
        p[0][1]=100-p[0][0];
        p[0][2]=0; p[0][3]=100;
        ens_drone(p,0);
        run(8000);
        TalaView v={0};
        ens_visual(&v);
        assert(v.audible_bed==(side ? 1 : 2));
        float energy=0;
        for (int i=0;i<32000;i++) {
            float lr[2]; frame(lr);
            assert(!lr[!side]);
            energy+=lr[side]*lr[side];
        }
        assert(energy>1);
        p[0][side]=0;
        ens_drone(p,0);
        run(100);
        ens_visual(&v); assert(v.audible_bed);
        run(8000);
        ens_visual(&v); assert(!v.audible_bed);
    }
}

static void colour(void)
{
    /* Each timbre control must change its own source, never the other. */
    static float ref[32000][2];
    for (int source=1;source<=2;source++) for (int k=-1;k<8;k++) {
        uint8_t p[3][4];
        memcpy(p,defaults,sizeof p);
        if (k>=0) p[1+k/4][k%4]=k==0 ? 200 : 0;
        ens_init(32000);
        ens_settings(160,source,0,0);
        ens_drone(p,0);
        double diff=0;
        for (int i=0;i<32000;i++) {
            float lr[2]; frame(lr);
            if (k<0) memcpy(ref[i],lr,sizeof lr);
            for (int j=0;j<2;j++) diff+=fabs(lr[j]-ref[i][j]);
        }
        if (k>=0 && source==2-k/4) assert(diff>1);
        else assert(diff==0);
    }
}

static void count_in(void)
{
    float volume[2]={0};
    for (int a=0;a<2;a++) {
        ens_init(44100);
        ens_settings(160,0,0,0);
        ens_click(a);
        for (int i=0;i<4410;i++) {
            float lr[2]; frame(lr);
            assert(lr[0]==lr[1]);
            if (i>=2205) assert(lr[0]==0);
            if (fabsf(lr[0])>volume[a]) volume[a]=fabsf(lr[0]);
        }
    }
    assert(volume[0]>.1f && volume[1]>volume[0]*1.3f);
    printf("click %.4f accent %.4f\n",volume[0],volume[1]);
}

static void stress(void)
{
    ens_init(32000);
    ens_settings(280,3,100,1);
    ens_fx(100,100,100,100);
    ens_midi_expression(24,1);
    for (int i=0;i<5;i++) ens_note(4227+i,T_HARMONIUM,280,1);
    for (int i=0;i<128;i++) {
        uint8_t p[3][4]; memset(p,255,sizeof p);
        p[0][2]=p[0][3]=(i&1) ? 0 : 100;
        ens_drone(p,(i&2) ? -100 : 100);
        ens_backing(100,100,100,i%4);
        ens_take_bend(4227+i%5,(i&1) ? -200 : 900);
        ens_pad(T_DHA,1); ens_hit(T_DHIN,1); ens_click(1);
        run(1051);
    }
    ens_click(1); ens_silence();
    float lr[2]; frame(lr); assert(!lr[0] && !lr[1]);
}

int main(void)
{
    uint32_t hash=reference(0);
    assert(hash==reference(1));
    printf("reference %08x\n",(unsigned)hash);
    tuning(32000); tuning(44100); tuning(96000);
    takes(); controls(); colour(); count_in(); stress();
    printf("drone OK: peak %.6f worst pitch error %.6f cents\n",peak,worst);
}
