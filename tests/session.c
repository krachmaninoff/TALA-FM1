/* Host white-box test: compile with src/{catalog,ensemble,transport}.c.
   Include tala.c here (not separately) to inspect every stored curve tick. */
#include <assert.h>
#include <stdio.h>
#include "../src/tala.c"

#ifndef TALA_RUNTIME_PITCH
double music_hz(double base,double cents) { return base*exp2(cents/1200.0); }
#endif

static uint8_t record[T_SESSION_SIZE], copy[T_SESSION_SIZE];
static Line lines[T_PATTERNS];
static Curve bends[T_PATTERNS];
static int masks[T_PATTERNS];
static TalaView saved;

static void check_music(void)
{
    assert(!memcmp(lines,s.lines,sizeof lines));
    assert(!memcmp(bends,curves,sizeof bends));
    assert(!memcmp(masks,s.masks,sizeof masks));
    assert(!memcmp(saved.fav_scale,s.v.fav_scale,4));
    assert(!memcmp(saved.fav_pattern,s.v.fav_pattern,4));
    assert(s.v.muted==masks[s.v.pattern]);
    assert(s.v.cursor==lines[s.v.pattern].cursor+1);
}

static void reject(int offset,int value,int reseal)
{
    memcpy(copy,record,sizeof copy);
    assert(copy[offset]!=value);
    copy[offset]=(uint8_t)value;
    if (reseal) {
        uint32_t crc=session_crc(copy);
        for (int i=0;i<4;i++) copy[T_SESSION_SIZE-4+i]=(uint8_t)(crc>>(8*i));
    }
    char name[13]="UNCHANGED";
    assert(!tala_check(copy,name) && !strcmp(name,"UNCHANGED"));
    assert(!tala_unpack(copy));
    assert(s.v.writing && s.v.undo && s.held && s.v.bpm==120);
    assert(!s.lines[19].occupied && !s.masks[19]);
}

int main(void)
{
    tala_init(44100,1);
    tala_pack(record,"demo!1");
    char name[13];
    assert(tala_check(record,name) && !strcmp(name,"DEMO 1"));
    tala_control(T_MODE,T_COMPOSE);
    for (int n=0;n<T_PATTERNS;n++) {
        choose(n);
        int last=s.v.count-1;
        s.lines[n].cursor=last;
        refresh_line();
        tala_control(T_BEND,1);
        for (int j=0;j<3;j++) tala_key(55+j,127-j-n);
        tala_control(T_ACK,1); /* continuation across cycle boundary */
        for (int j=0;j<3;j++) tala_key(55+j,0);
        tala_control(T_BEND,-1);
        for (int j=0;j<24;j++) curves[n].cents[last][j]=(int16_t)(j==23 ? 900 : j*n-200);
        tala_control(T_SCALE_BANK,1);
        tala_key(53+last,100);
        tala_key(53+last,0);
        tala_control(T_SCALE_BANK,1);
        assert(s.lines[n].ties==1 && s.lines[n].chords==(1<<last));
        assert(s.masks[n]==(1<<last));
    }
    TalaView *v=&s.v;
    v->bpm=300; v->drone=3; v->sa=59; v->mix=31; v->voice=T_VOICES-1;
    v->scale=96; v->octave=-3; v->external=2; v->motion=0; v->bend_range=7;
    v->latch_level=17; v->bed_level=42; v->interval=3; v->loop_speed=200;
    v->articulation=2; v->ornament=3; v->depth=100; v->rate=53;
    v->glide=71; v->velocity=3; v->fx_page=5; v->bypass=43;
    for (int i=0;i<4;i++) {
        v->fav_scale[i]=96-i; v->fav_pattern[i]=19-i;
        for (int j=0;j<FX_PAGES;j++) v->param[j][i]=j<2 && i==3 ? 2 : 10*j+i;
    }
    memcpy(lines,s.lines,sizeof lines);
    memcpy(masks,s.masks,sizeof masks);
    memcpy(bends,curves,sizeof bends);
    saved=*v;
    tala_pack(record,"abc-123 defgX");
    assert(tala_check(record,NULL) && tala_check(record,name));
    assert(!strcmp(name,"ABC-123 DEFG"));
    assert(record[20]==44 && record[21]==1);

    tala_init(48000,1);
    tala_control(T_MODE,T_COMPOSE);
    tala_key(60,80);
    reject(8,'Z',0); /* legal character; CRC alone catches this */
    reject(T_SESSION_SIZE-1,record[T_SESSION_SIZE-1]^1,0);
    reject(0,0,1); reject(4,2,1); reject(8,'a',1);
    reject(24,20,1); reject(39,3,1); reject(45,97,1); reject(58,3,1);
    reject(128,16,1); reject(130,128,1); reject(133,2,1);
    reject(135,0,1); reject(137,0,1);
    reject(128+11+6*54,128,1); /* bad MIDI pitch */
    reject(128+11+6*54+1,0,1); /* missing first voice */
    reject(128+19*875+11+7,127,1); /* late failure: invalid cents */
    reject(T_SESSION_SIZE-5,1,1);
    assert(tala_unpack(record));
    assert(!s.held && !v->undo && !v->running && !v->writing && v->note==-1);
    assert(s.num==48000 && v->drone==3 && v->pattern==19 && v->bpm==300);
    assert(v->articulation==2 && v->ornament==3 && v->depth==100 && v->rate==53);
    assert(v->velocity==3 && v->glide==71 && v->scale==96 && v->octave==-3);
    assert(!memcmp(v->param,saved.param,sizeof saved.param) && v->bypass==43);
    check_music();
    tala_pack(copy,name);
    assert(!memcmp(record,copy,sizeof copy));
    int voices=0;
    for (int i=0;i<4;i++) {
        tala_factory(i);
        check_music();
        assert(!(voices&(1<<v->voice)) && !v->running);
        voices|=1<<v->voice;
        tala_pack(copy,"PATCH");
        assert(tala_check(copy,NULL));
    }
    tala_factory(-1); tala_factory(4);
    tala_pack(record,"PATCH");
    assert(!memcmp(record,copy,sizeof copy));
    puts("session: OK");
    return 0;
}
