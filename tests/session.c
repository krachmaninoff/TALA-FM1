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

static void check_defaults(void)
{
    static const uint8_t defaults[][4]={{100,100,50,50},{100,50,50,50},{50,50,50,50}};
    assert(!memcmp(s.v.backing,defaults,sizeof defaults));
    assert(!s.v.tuning && s.v.grid==3 && s.v.leadin==2);
}

static void fill_take(int n,int events,int bends_count)
{
    int period=24*tala_scores[n].grid.counts;
    TalaTake *t=&takes[n];
    t->n=events; t->bends=bends_count; t->voice=n%14;
    for (int i=0;i<events;i++)
        t->events[i]=(TalaEvent){period-1-i, i ? i : period, i ? i : 127,
                                 i ? 1 : 127, i ? i%13 : 12};
    for (int i=0;i<bends_count;i++)
        t->curve[i]=(TalaBend){i==bends_count-1 ? period-1 : i,i ? 900 : -200};
}

static void check_music(void)
{
    assert(!memcmp(lines,s.lines,sizeof lines));
    assert(!memcmp(bends,curves,sizeof bends));
    assert(!memcmp(masks,s.masks,sizeof masks));
    assert(!memcmp(saved.fav_scale,s.v.fav_scale,4));
    assert(!memcmp(saved.fav_pattern,s.v.fav_pattern,4));
    assert(s.v.muted==masks[s.v.pattern]);
    assert(s.v.cursor==lines[s.v.pattern].cursor+1);
    assert(s.v.loop_voice==takes[s.v.pattern].voice);
    for (int n=0;n<T_PATTERNS;n++) {
        assert(takes[n].voice==n%14 && takes[n].n==96-n && takes[n].bends==96);
        assert(takes[n].events[0].len==24*tala_scores[n].grid.counts);
        assert(takes[n].events[95-n].pitch==95-n && takes[n].curve[95].cents==900);
    }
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

static void legacy(void)
{
    /* Frozen V1 bytes with independent CRC. Rupak chord tied across sam,
       both bend extrema, plus a stale sample in the last unused cell. */
    static const uint8_t v1[18432]={
        'T','A','L','A',1,0,0,72,'O','L','D',' ','S','O','N','G',' ',' ',' ',' ',
        132,0,48,76,19,1,3,3,2,0,3,1,2,0,0,100,100,100,0,0,
        [128]=6,64,0,64,0,1,0,64,0,65,0, [145]=56,255,
        [463]=48,85,55,99,0,0,132,3, [128+19*875+11+15*54+52]=1,
        [18428]=0xbd,0xe4,0x3f,0x34
    };
    char name[13];
    assert(tala_check(v1,name) && !strcmp(name,"OLD SONG"));
    memcpy(record,v1,sizeof v1);
    reject(79,1,1); reject(128+11+6*54,128,1); reject(128+11+6*54+1,0,1);
    reject(128+19*875+11+7,127,1); reject(18427,1,1);
    fill_take(19,5,7);
    s.v.tuning=80; s.v.grid=0; s.v.leadin=1; s.v.backing[1][0]=200;
    assert(tala_unpack(record) && !memcmp(record,v1,sizeof v1));
    check_defaults();
    for (int i=0;i<=T_PATTERNS;i++) assert(!takes[i].n && !takes[i].bends && !takes[i].voice);
    assert(!s.v.loop_voice && s.v.pattern==19 && s.v.bpm==132);
    assert(s.lines[0].ties==1 && s.lines[0].bent==65 && s.lines[0].chords==64);
    assert(s.masks[0]==64 && s.lines[0].notes[6].velocity[1]==99);
    assert(curves[0].cents[0][0]==-200 && curves[0].cents[6][0]==900);
    tala_pack(copy,name);
    assert(copy[4]==2 && tala_unpack(copy));
    assert(curves[19].cents[15][23]==1 && s.lines[0].notes[6].pitch[1]==55);
}

static void pack_refused(void)
{
    memcpy(copy,record,sizeof copy);
    tala_pack(copy,"REFUSE");
    assert(!memcmp(record,copy,sizeof copy));
}

static void malformed_take(void)
{
    tala_init(48000,1);
    fill_take(0,1,2);
    takes[0].events[0].pitch=0;
    takes[0].events[0].len=1;
    s.v.tuning=100; s.v.grid=0; s.v.leadin=1; s.v.backing[1][0]=50;
    tala_pack(record,"BOUNDS");
    assert(tala_check(record,NULL));
    tala_init(48000,1);
    tala_control(T_MODE,T_COMPOSE);
    tala_key(60,80);
    int take=128+20*13, event=take+3;
    reject(take,97,1); reject(take+1,97,1); reject(take+2,14,1);
    reject(event,168,1); /* Rupak tick beyond end */
    reject(event+1,0,1); reject(event+2,3,1); /* zero and overlong gates */
    reject(event+3,0,1); reject(event+4,13,1); /* velocity and voice */
    reject(event+7,0,1); reject(event+7,168,1); /* duplicate and late point */
    reject(event+9,15,1); /* cents above 900 */
    reject(take+3+10+19*3,16,1); /* high padding nibble */
    assert(tala_unpack(record) && s.v.tuning==100 && !s.v.grid && s.v.leadin==1);
    assert(s.v.backing[1][0]==50 && !takes[0].events[0].pitch);
}

static void capacity(void)
{
    tala_init(44100,1);
    for (int n=0;n<T_PATTERNS;n++) {
        int count=tala_scores[n].grid.counts;
        Line *l=&s.lines[n];
        l->occupied=l->bent=l->chords=(1<<count)-1;
        for (int i=0;i<count;i++) l->notes[i]=(Step){{0,64,127},{1,90,127}};
        for (int i=0;i<16;i++) for (int j=0;j<24;j++)
            curves[n].cents[i][j]=(i+j+n)%2 ? -200 : 900;
        fill_take(n,44,44);
    }
    /* 448 headers + 189 triples + 320 curves + 898 event/point pairs. */
    fill_take(19,62,62);
    tala_pack(record,"EXACT");
    assert(record[18427] && tala_check(record,NULL));
    fill_take(19,62,63); pack_refused();
    fill_take(19,63,62); pack_refused();
    assert(tala_unpack(record) && takes[19].n==62 && takes[19].bends==62);
    tala_pack(copy,"EXACT");
    assert(!memcmp(record,copy,sizeof copy));
    copy[18428-62*7-2]++; /* final take claims another point beyond CRC */
    uint32_t crc=session_crc(copy);
    for (int i=0;i<4;i++) copy[18428+i]=(uint8_t)(crc>>(8*i));
    assert(!tala_unpack(copy) && takes[19].bends==62);
    takes[0].events[0].pitch=128; pack_refused();
    takes[0].events[0].pitch=0; takes[0].curve[1].at=0; pack_refused();
    takes[0].curve[1].at=1; takes[0].curve[1].cents=-201; pack_refused();
}

int main(void)
{
    tala_init(44100,1);
    check_defaults();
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
        fill_take(n,96-n,96);
    }
    TalaView *v=&s.v;
    v->bpm=300; v->drone=3; v->sa=59; v->mix=31; v->voice=T_VOICES-1;
    v->scale=96; v->octave=-3; v->external=2; v->motion=0; v->bend_range=7;
    v->latch_level=17; v->bed_level=42; v->interval=3; v->loop_speed=200;
    v->articulation=2; v->ornament=3; v->depth=100; v->rate=53;
    v->glide=71; v->velocity=3; v->fx_page=5; v->bypass=43;
    v->grid=4; v->leadin=0; v->tuning=-100;
    for (int i=0;i<3;i++) for (int j=0;j<4;j++) v->backing[i][j]=10*i+j;
    v->backing[1][0]=200;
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
    assert(record[4]==2 && record[20]==44 && record[21]==1);

    tala_init(48000,1);
    tala_control(T_MODE,T_COMPOSE);
    tala_key(60,80);
    reject(8,'Z',0); /* legal character; CRC alone catches this */
    reject(T_SESSION_SIZE-1,record[T_SESSION_SIZE-1]^1,0);
    reject(0,0,1); reject(4,3,1); reject(8,'a',1);
    reject(24,20,1); reject(39,3,1); reject(45,97,1); reject(58,3,1);
    reject(79,101,1); reject(83,49,1); reject(83,201,1);
    reject(91,201,1); reject(92,5,1); reject(93,3,1);
    reject(128,16,1); reject(130,128,1); reject(133,2,1);
    reject(135,0,1); reject(137,0,1);
    int first=128+13+(record[139]&1 ? 33 : 0);
    reject(first,128,1); reject(first+1,0,1);
    reject(first+7,255,1); /* bad packed cents */
    reject(T_SESSION_SIZE-5,1,1);
    assert(tala_unpack(record));
    assert(!s.held && !v->undo && !v->running && !v->writing && v->note==-1);
    assert(s.num==48000 && v->drone==3 && v->pattern==19 && v->bpm==300);
    assert(v->articulation==2 && v->ornament==3 && v->depth==100 && v->rate==53);
    assert(v->velocity==3 && v->glide==71 && v->scale==96 && v->octave==-3);
    assert(!memcmp(v->param,saved.param,sizeof saved.param) && v->bypass==43);
    assert(!memcmp(v->backing,saved.backing,sizeof saved.backing));
    assert(v->grid==4 && !v->leadin && v->tuning==-100);
    check_music();
    tala_pack(copy,name);
    assert(!memcmp(record,copy,sizeof copy));
    int voices=0;
    for (int i=0;i<4;i++) {
        tala_factory(i);
        check_defaults();
        check_music();
        assert(!(voices&(1<<v->voice)) && !v->running);
        voices|=1<<v->voice;
        tala_pack(copy,"PATCH");
        assert(tala_check(copy,NULL));
    }
    tala_factory(-1); tala_factory(4);
    tala_pack(record,"PATCH");
    assert(!memcmp(record,copy,sizeof copy));
    tala_init(48000,1);
    tala_control(T_MODE,T_COMPOSE);
    tala_key(60,80);
    legacy();
    malformed_take();
    capacity();
    puts("session: OK");
    return 0;
}
