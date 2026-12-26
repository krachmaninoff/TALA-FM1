/* Standalone host test: observe actual oscillator increments, including the
   settled jawari fast path, without adding probes to the public API. */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include "../src/ensemble.c"

static float tick(void)
{
    uint32_t p=b.key[0].phase;
    float l,r;
    ens_tick(&l,&r);
    assert(fabsf(l)<1 && fabsf(r)<1);
    return (b.key[0].phase-p)/scale;
}

static void transfer(int voice,int sr,int duration)
{
    ens_init(sr);
    ens_note(60,voice,160,.8f);
    for (int i=0;i<sr/4;i++) tick();
    Key *k=b.key, before=*k;
    ens_expression(0,0,0,duration);
    assert(ens_join(60,64,voice,640,.4f));
    ens_release(60);
    assert(k->held && k->phase==before.phase && k->age==before.age);
    assert(k->env==before.env && k->body==before.body && k->flash==before.flash);
    int n=sr*duration/100;
    for (int i=1;i<=n;i++) {
        float prev=k->hz, f=tick();
        assert(k->hz>=prev && k->hz<=640 && fabsf(f-k->hz)<.006f*k->hz);
        if (i==n/2 && voice==T_SARANGI) assert(fabsf(k->hz-320)<1);
        if (i==n/2 && voice==T_SITAR) assert(f<290);
        if (i==n/2 && voice==T_BANSURI) assert(f>350);
        if (i==n-1) assert(k->hz<640);
    }
    assert(k->hz==640 && fabsf(tick()-640)<4);
    assert(ens_join(64,60,voice,80,.7f));
    for (int i=0;i<n/2;i++) tick();
    float mid=k->hz;
    assert(ens_join(60,61,voice,700,.9f));
    if (n) assert(mid>80 && mid<640 && k->hz==mid);
    ens_release(61);
    assert(!k->held && !ens_join(61,62,voice,300,1));
}

static float excursion(int mode,int depth,int speed,int cycles)
{
    ens_init(32000);
    ens_note(1,T_SITAR,200,1);
    for (int i=0;i<8000;i++) tick();
    ens_expression(mode,depth,speed,0);
    float lo=0,hi=0,last=0;
    int peaks=0;
    for (int i=0;i<32000;i++) {
        float x=tick()-200;
        if (x>0 && last<=0) ++peaks;
        last=x;
        if (x<lo) lo=x;
        if (x>hi) hi=x;
    }
    assert(peaks==cycles);
    if (mode==1) assert(-lo>2*hi);
    ens_expression(0,0,0,0);
    for (int i=0;i<65;i++) tick();
    assert(fabsf(tick()-200)<.001f);
    return hi-lo;
}

static void isolation(void)
{
    static float ref[8192][2];
    for (int pass=0;pass<2;pass++) {
        ens_init(44100);
        ens_settings(144,3,80,0);
        ens_hit(T_DHA,1); ens_pad(T_GE,1);
        ens_note(1,T_PAD,170,1); ens_latch(1);
        ens_note(4224,T_SITAR,250,1); ens_phrase_bend(300);
        if (pass) {
            ens_expression(2,100,100,100);
            assert(!ens_join(1,2,T_PAD,200,1));
            assert(!ens_join(4224,3,T_SITAR,300,1));
        }
        for (int i=0;i<8192;i++) {
            float out[2];
            ens_tick(out,out+1);
            if (pass) assert(!memcmp(ref[i],out,sizeof out));
            else memcpy(ref[i],out,sizeof out);
        }
    }
    ens_init(32000);
    ens_note(1,T_PAD,100,1); ens_note(2,T_PAD,130,1);
    assert(!ens_join(1,2,T_PAD,200,1) && !ens_join(1,3,T_SITAR,200,1));
    assert(!ens_join(1,4224,T_PAD,200,1));
    ens_midi_expression(12.f,.5f); ens_meend(7);
    ens_expression(0,0,0,1);
    assert(ens_join(1,3,T_PAD,200,1));
    for (int i=0;i<20000;i++) tick();
    assert(fabsf(tick()-599.32f)<.1f && b.pressure>.49f);
}

int main(void)
{
    for (int v=0;v<T_VOICES;v++) transfer(v,44100,1);
    transfer(T_SITAR,96000,100);
    transfer(T_PAD,32000,0);
    float vibrato=excursion(3,100,0,2);
    assert(vibrato>10 && vibrato<12);
    assert(excursion(3,50,100,9)<.51f*vibrato);
    assert(excursion(1,100,100,3)>vibrato);
    assert(excursion(2,100,100,9)>3*vibrato);
    isolation();
    puts("expression OK");
}
