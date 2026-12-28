/* Host integration: real plan/phrase mailboxes, render clock and ensemble. */
#include <assert.h>
#include <stdio.h>
#include "../src/tala.c"
double music_hz(double base,double cents) { return base*exp2(cents/1200.0); }

static const uint8_t sections[4]={BAND_NONE,9,0,BAND_NONE};
static BandPlan plan(void)
{
    return (BandPlan){.role=BAND_HOST,.run=17,.cycle=1,.players=3,
        .score={.bpm=210,.pattern=0,.sa=51,.scale=2,.tuning=-12,
                .lock_scale=1,.style=BAND_TRADE,.span=1}};
}

static void render(unsigned frames)
{
    int32_t audio[2*701];
    while (frames) {
        unsigned n=frames>701 ? 701:frames;
        tala_render(audio,n,4096);
        frames-=n;
    }
}

static void submit(const BandPlan *p)
{
    assert(tala_band_submit(p,sections,0,1));
    assert(!tala_band_submit(p,sections,0,1));
}

static void delayed(void)
{
    const unsigned delays[]={1,255,256,257,699,1024};
    for (unsigned i=0;i<sizeof delays/sizeof *delays;i++) {
        tala_init(44100,1);
        BandPlan p=plan();
        s.frames=UINT32_MAX-127u; /* localized frame stamps wrap */
        p.start=(uint32_t)s.frames+delays[i];
        submit(&p);
        render(delays[i]);
        assert(!s.v.running && !s.v.band.run && !s.struck && !tala_can_save());
        render(1);
        assert(s.v.running && s.v.band.run==p.run && s.v.band.sam==p.start);
        assert(s.struck && s.last_hit==s.frames-1 && s.v.beat==1 && !band.position);
    }
}

/* Absolute 24 PPQN phase at the last rendered sample, independent of
   master_block. The tempo cue sample itself advances at the old rate. */
static void phase(unsigned num,unsigned den,unsigned block)
{
    tala_init(num,den);
    BandPlan p=plan();
    p.start=317;p.cycle=5;p.at=6;p.cue=CUE_SET;p.next_players=p.players;
    p.next=p.score;p.next.pattern=3;p.next.bpm=293;
    submit(&p);
    const uint64_t unit=60ull*num,old=24ull*den*p.score.bpm,new_rate=24ull*den*p.next.bpm;
    const unsigned change=(unsigned)((168*unit+old-1)/old);
    for (unsigned end=block;;end+=block) {
        render(block);
        if (end<=p.start) {assert(!s.v.running);continue;}
        unsigned f=end-1-p.start;
        uint64_t elapsed=f<=change ? old*f : old*(change+1)+new_rate*(f-change-1);
        unsigned pulse=(unsigned)(elapsed/unit);
        unsigned changed=pulse>=168,lap=changed ? (pulse-168)/144:0;
        int tick=changed ? (pulse-168)%144:pulse;
        assert(s.master.next==pulse+1 && band.position==tick && s.v.beat==1+tick/24);
        assert(s.master.phase==1000*(elapsed%unit+(f<=change ? old:new_rate)));
        assert(s.v.band.cycle==5+changed+lap && s.v.cycle==(int)s.v.band.cycle);
        assert(s.v.count==(changed ? 6:7) && s.v.bpm==(changed ? 293:210));
        assert(s.v.band.cue==(changed && !lap ? CUE_SET:CUE_NONE));
        if (!changed) assert(s.v.band.sam==p.start);
        else if (!lap) assert(s.v.band.sam==p.start+change);
        if (lap==2) break;
    }
}

/* At 44100/210 the pulse interval is exactly 525 frames. */
enum { PULSE=525, CYCLE=168*PULSE };

static double peak(const int32_t *audio,unsigned frames)
{
    double level=0;
    for (unsigned i=0;i<2*frames;i++) level=fmax(level,fabs(audio[i]/8388608.));
    return level;
}

static void same_audio(const int32_t *actual,const int32_t *expected,unsigned frames)
{
    for (unsigned i=0;i<2*frames;i++) if (actual[i]!=expected[i]) {
        fprintf(stderr,"cycle %u, frame %u (pulse %u), channel %u: %d != %d\n",
                s.v.band.cycle,i/2,i/2/PULSE,i%2,actual[i],expected[i]);
        assert(actual[i]==expected[i]);
    }
}

/* Ordinary PLAY is the reference, independent of all ensemble styles. */
static void straight(BandScore score)
{
    tala_init(44100,1);
    tala_control(T_K3,score.bpm-s.v.bpm);tala_control(T_K1,score.sa-s.v.sa);
    tala_control(T_TUNE,score.tuning);tala_control(T_SCALE,score.scale);
    assert(s.v.pattern==score.pattern && s.v.tuning==score.tuning);
    tala_control(T_PLAY,1);
}

static void tabla(void)
{
    enum { LAST=24*PULSE, SLOT=6*PULSE };
    static int32_t plain[4*CYCLE],local[2*CYCLE];
    BandPlan p=plan();
    straight(p.score);
    tala_render(plain,2*CYCLE,4096);
    assert(s.last_hit==CYCLE+156*PULSE && !s.v.fill);

    /* Compare continuous stereo PCM, tails included, through A -> B -> A.
       Also check a two-cycle span with just one change at the end. */
    for (int span=1;span<=2;span++) {
        tala_init(44100,1);p.score.span=span;submit(&p);
        for (int lap=0;lap<2;lap++) {
            tala_render(local,CYCLE,4096);
            same_audio(local,plain+2*lap*CYCLE,CYCLE);
            assert(s.v.band.leader==lap/span && s.v.band.next==((lap+1)/span)%2);
            assert(s.last_hit==lap*CYCLE+156*PULSE && s.v.bol==T_KE && !s.v.fill);
            double level=peak(local+2*(CYCLE-LAST),LAST);
            assert(level>.01 && level<.5 && !s.v.clips);
        }
        render(1);
        assert(s.v.band.leader==(span==2) && s.v.band.recording==(span==1) && !s.v.band.notes);
        assert(s.last_hit==2*CYCLE && s.v.bol==T_TIN);
    }

    /* A guest hears the identical part only by delegation or explicit guide. */
    p=plan();p.role=BAND_GUEST;p.seat=1;
    for (int i=0;i<3;i++) {
        tala_init(44100,1);
        p.score.tabla=i==2;
        assert(tala_band_submit(&p,sections,i==1,1));
        tala_render(local,CYCLE,4096);
        assert(s.v.band.tabla==p.score.tabla);
        if (i) assert(!memcmp(plain,local,sizeof local));
        else assert(!peak(local,CYCLE));
    }
    /* Lease expires six pulses before sam. No scheduled tail escapes. */
    tala_init(44100,1);p.leased=1;p.lease=162*PULSE;
    submit(&p);render(p.lease);assert(s.last_hit==156*PULSE);
    tala_render(local,SLOT,4096);
    assert(tala_band_cancelled() && !s.v.band.run && !s.v.band.recording && !s.v.band.bed_on);
    for (int j=0;j<2*SLOT;j++) assert(!local[j]);

    /* Only a cued fill plays all eight slots. Check exact attacks and
       compare with ordinary FILL to catch doubled hits with identical IDs. */
    const int bols[]={T_DHIN,T_NA,T_KE,T_TA,T_NA,T_TA,T_KE,T_NA};
    straight(p.score);tala_control(T_FILL,1);tala_render(plain,2*CYCLE,4096);
    p=plan();p.cue=CUE_FILL;p.at=1;p.next_players=p.players;
    for (int i=0;i<2;i++) {
        tala_init(44100,1);
        p.score.style=i ? BAND_TRADE:BAND_FREE;p.next=p.score;
        submit(&p);tala_render(local,120*PULSE,4096);assert(s.v.fill);
        for (int j=0;j<8;j++) {
            unsigned edge=(120+6*j)*PULSE;
            assert(s.frames==edge && s.last_hit<edge);
            tala_render(local+2*edge,1,4096);
            assert(s.last_hit==edge && s.v.bol==bols[j]);
            tala_render(local+2*edge+2,SLOT-1,4096);assert(s.last_hit==edge);
        }
        same_audio(local,plain,CYCLE);
        tala_render(local,1,4096);assert(!s.v.fill && s.last_hit==CYCLE && s.v.bol==T_TIN);
        tala_render(local+2,CYCLE-1,4096);
        same_audio(local,plain+2*CYCLE,CYCLE);
    }

    /* Even the sam-only exercise must respect the local drum fader. */
    tala_init(44100,1);tala_control(T_K4,-100);
    p=plan();p.score.style=BAND_SAM;
    submit(&p);tala_render(local,LAST,4096);
    for (int j=0;j<2*LAST;j++) assert(!local[j]);
}

static void tabla_gates(void)
{
    const int conflict[]={CUE_FILL,CUE_BREAK,CUE_SOLO,CUE_END,CUE_SECTION,CUE_SET,CUE_JOIN};
    for (unsigned i=0;i<sizeof conflict/sizeof *conflict;i++) {
        tala_init(44100,1);
        BandPlan p=plan();p.at=2;p.cue=conflict[i];p.target=1;
        p.next=p.score;p.next_players=p.players;
        submit(&p);render(156*PULSE);assert(s.last_hit==144*PULSE);
        render(12*PULSE);assert(s.last_hit==156*PULSE);
    }
    for (int i=0;i<4;i++) {
        tala_init(44100,1);
        BandPlan p=plan();
        if (!i) p.score.style=BAND_REPEAT;
        if (i==1) p.players=1;
        if (i==2) s.v.muted=1<<6;
        submit(&p);render(144*PULSE);
        if (i==3) {p.players=1;submit(&p);} /* removed after sam */
        render(12*PULSE);assert(s.last_hit<=144*PULSE);
        render(12*PULSE);assert(s.last_hit==(i==2 ? 120:156)*PULSE);
    }
}

static void correction(int trim)
{
    tala_init(44100,1);
    BandPlan p=plan();p.role=BAND_GUEST;p.seat=1;
    submit(&p);render(1);
    p.correction=1;p.trim=trim;
    submit(&p);render(4096);
    submit(&p);render(CYCLE-trim-4097); /* duplicate measurement */
    assert(s.v.band.cycle==1 && band.position==167);
    render(1);
    assert(s.v.band.cycle==2 && s.v.band.sam==(unsigned)(CYCLE-trim));
}

static void cue(BandPlan *p,int action)
{
    p->at=s.v.band.cycle+1;p->cue=action;p->next_players=p->players;
    submit(p);
    render(CYCLE-(unsigned)(s.frames-s.v.band.sam));
    assert(s.v.band.cycle==p->at-1 && band.position==167);
    render(1);
    if (action!=CUE_END) {
        assert(s.v.band.cycle==p->at && s.v.band.cue==action && !band.position);
        assert(s.v.band.sam==s.frames-1);
    }
}

static void cues(void)
{
    tala_init(44100,1);
    tala_control(T_K2,2);tala_control(T_TUNE,17);tala_control(T_SOURCE,1);
    BandPlan p=plan();p.next=p.score;p.target=1;
    submit(&p);render(1);
    tala_control(T_PLAY,1);tala_control(T_K2,1);tala_control(T_SCALE,1);
    tala_midi(0,0xfc,0,0,0);
    assert(s.v.running && !s.v.pending && s.v.scale==2 && !s.v.external);
    cue(&p,CUE_FILL);assert(s.v.fill);
    render(126*PULSE);assert(s.v.bol==T_NA && s.last_hit==s.frames-1);
    render(41*PULSE);
    uint64_t hit=s.last_hit;
    cue(&p,CUE_BREAK);assert(!s.v.fill && s.v.bol==T_REST && !s.v.band.recording);
    render(CYCLE-1);assert(s.last_hit==hit);
    cue(&p,CUE_SOLO);assert(s.v.band.leader==1 && s.v.bol!=T_REST);
    render(24*PULSE);assert(s.v.bol==T_REST);
    cue(&p,CUE_RETURN);assert(!s.v.band.leader);
    render(24*PULSE);assert(s.v.bol!=T_REST);
    p.target=0;cue(&p,CUE_SWAP);assert(!s.v.band.leader);
    p.section=2;p.next.pattern=10;cue(&p,CUE_SECTION);
    assert(s.v.pattern==0 && s.v.band.section==2 && !s.v.band.warning);
    p.section=1;cue(&p,CUE_SECTION);
    assert(s.v.pattern==10 && s.v.band.warning);
    cue(&p,CUE_END);render(701);
    assert(!s.v.band.run && !s.v.running && s.v.external==1 && !tala_can_save());
    assert(s.v.band.tabla==BAND_NONE && s.v.band.drone==BAND_NONE && !s.v.band.recording);
    assert(s.v.pattern==2 && s.v.count==10 && s.v.bpm==120);
    assert(s.v.sa==48 && s.v.tuning==17 && !s.v.scale);
    submit(&(BandPlan){0});render(1);assert(tala_can_save());
}

static void swaps(void)
{
    for (int complete=0;complete<=1;complete++) {
        tala_init(44100,1);
        BandPlan p=plan();p.players=7;p.role=BAND_GUEST;p.seat=2;
        if (complete) p.score.style=BAND_COMPLETE;
        p.score.span=4;p.score.tabla=2;p.next=p.score;
        submit(&p);render(CYCLE/2+1);
        assert(!s.v.band.next && !s.v.band.recording);
        p.at=2;p.cue=CUE_SWAP;p.target=2;p.next_players=p.players;
        submit(&p);render(78*PULSE);
        assert(s.v.band.next==2 && s.last_hit==156*PULSE && !s.v.fill);
        render(6*PULSE);
        assert(s.v.band.leader==2 && s.v.band.recording && !s.v.band.next);
        render(CYCLE/2);
        assert(s.v.band.leader==2 && s.v.band.recording);
        render(CYCLE/2);
        assert(!s.v.band.leader && !s.v.band.recording);
        if (complete) assert(s.v.band.next==1);
    }
    /* A swap back to the current seat cancels the normal change. */
    tala_init(44100,1);
    BandPlan p=plan();p.at=2;p.cue=CUE_SWAP;p.target=0;p.next_players=p.players;
    p.next=p.score;submit(&p);render(CYCLE);
    assert(!s.v.band.next && s.last_hit==156*PULSE);
    render(1);assert(!s.v.band.leader && s.v.band.recording);
}

static void owners(void)
{
    for (int mask=0;mask<5;mask++) {
        tala_init(44100,1);tala_control(T_DRONE,3);
        BandPlan p=plan();
        p.score.tabla=!(mask&1);p.score.drone=!(mask&2);
        assert(tala_band_submit(&p,sections,mask==4,0));
        render(1024);
        TalaView v;tala_view(&v);
        assert(v.band.tabla==p.score.tabla && v.band.drone==p.score.drone);
        assert(v.band.bed_on==!!v.audible_bed && !v.band.recording);
        assert(v.drone==3 && v.audible_bed==((mask&2 || mask==4) ? 3:0));
        assert(v.audible_drums==!!(mask&1 || mask==4));
        assert((v.bol!=T_REST)==v.audible_drums);
    }
}

/* A departing guest relinquishes both parts without a future cue. The
   host should have both back by the next beat, not wait a full cycle. */
static void handoff(void)
{
    tala_init(44100,1);tala_control(T_DRONE,3);
    BandPlan p=plan();p.score.tabla=p.score.drone=1;
    submit(&p);render(1024);
    TalaView v;tala_view(&v);
    assert(!v.audible_bed && !v.audible_drums);
    p.players=1;p.score.tabla=p.score.drone=0;
    submit(&p);render(24*PULSE);tala_view(&v);
    assert(v.band.players==1 && v.beat==2 && v.audible_drums);
    assert(!v.band.tabla && !v.band.drone && v.band.bed_on && v.audible_bed==3);
    tala_control(T_DRONE,1);render(44100);tala_view(&v);
    assert(!v.band.bed_on && !v.audible_bed);

    /* Scheduled changes take effect on sam and survive an old snapshot. */
    tala_control(T_DRONE,3);
    p.players=p.next_players=3;p.next=p.score;
    p.next.tabla=p.next.drone=1;p.at=2;p.cue=CUE_SET;
    submit(&p);render(CYCLE-(unsigned)s.frames);
    assert(!s.v.band.tabla && !s.v.band.drone && s.v.band.bed_on);
    render(1);
    assert(s.v.band.tabla==1 && s.v.band.drone==1 && !s.v.band.bed_on);
    submit(&p);render(1);
    assert(s.v.band.tabla==1 && s.v.band.drone==1 && !s.v.band.bed_on);
}

static int phrase(int action,const BandPhrase *in,BandPhrase *out)
{
    assert(tala_phrase_request(action,in,0,&s.v));
    assert(!tala_phrase_result(NULL));
    render(1);
    assert(!tala_phrase_request(PH_CLEAR,NULL,0,&s.v));
    int result=tala_phrase_result(out);
    assert(!tala_phrase_result(NULL));
    return result;
}

/* No backing or automatic capture: the only possible sound is the local
   attack. Keep the drum fader up so a split-pad leak is audible too. */
static void live(int seat,int style,int span)
{
    tala_init(44100,1);tala_control(T_MODE,T_LIVE);tala_control(T_ACK,1);
    assert(s.v.split);
    BandPlan p=plan();p.seat=seat;p.role=seat ? BAND_GUEST:BAND_HOST;
    p.score.style=style;p.score.span=span;p.score.tabla=BAND_NONE;
    assert(tala_band_submit(&p,sections,0,0));render(1);
}

static void attacks(void)
{
    const struct { int style,span,offset,leader; } cases[]={
        {BAND_TRADE,1,0,0},{BAND_TRADE,1,CYCLE,1},
        {BAND_TRADE,2,CYCLE,0},{BAND_TRADE,2,2*CYCLE,1},
        {BAND_COMPLETE,1,0,0},{BAND_COMPLETE,1,CYCLE/2,1},
        {BAND_FREE,1,0,BAND_NONE},{BAND_DRONE,1,0,BAND_NONE},
        {BAND_ARRANGE,1,0,BAND_NONE}
    };
    enum { PANEL_KEY, MIDI_KEY, SPLIT_PAD, WINDOW=2048 };
    int32_t audio[2*WINDOW];
    for (unsigned i=0;i<sizeof cases/sizeof *cases;i++)
    for (int seat=0;seat<2;seat++) for (int input=PANEL_KEY;input<=SPLIT_PAD;input++) {
        live(seat,cases[i].style,cases[i].span);render(cases[i].offset);
        assert(s.v.band.leader==cases[i].leader && !s.v.band.recording);
        int allowed=cases[i].leader==BAND_NONE || cases[i].leader==seat;
        int key=input==SPLIT_PAD ? 53:64;
        if (input==MIDI_KEY) tala_midi(1,0x93,key,110,0);
        else tala_key(key,110);
        tala_render(audio,WINDOW,4096);
        double level=peak(audio,WINDOW);
        int ok=allowed ? level>.005 : level==0;
        if (!ok)
            fprintf(stderr,"style %d span %d leader %d seat %d input %d peak %.6f\n",
                    cases[i].style,cases[i].span,cases[i].leader,seat,input,level);
        assert(ok);
        assert(s.held==(unsigned)(allowed && input!=SPLIT_PAD));
        assert(s.v.pad==(allowed && input==SPLIT_PAD ? T_TIN:T_REST));
        if (input==MIDI_KEY) tala_midi(1,0x83,key,0,0);
        else tala_key(key,0);
        assert(!s.held && s.v.note==-1);
    }
}

/* Losing lead must sound exactly like releasing all keys and the pedal
   on the boundary. Natural release tails are not stuck gates. */
static void releases(void)
{
    enum { TAIL=32*PULSE };
    static int32_t manual[2*TAIL],handover[2*TAIL];
    for (int complete=0;complete<=1;complete++) for (int seat=0;seat<2;seat++) {
        for (int automatic=0;automatic<=1;automatic++) {
            int turn=complete ? CYCLE/2:2*CYCLE;
            live(seat,complete ? BAND_COMPLETE:BAND_TRADE,2);render(seat*turn);
            assert(s.v.band.leader==seat);
            tala_key(64,100);tala_midi(0,0x90,60,95,0);
            tala_midi(1,0xb3,64,127,0);tala_midi(1,0x93,67,90,0);
            render(4*PULSE);tala_midi(1,0x83,67,0,0);
            render(turn-4*PULSE-1);
            assert(s.v.band.leader==seat && s.held==3 && s.down[2].sustained);
            if (!automatic) {
                tala_key(64,0);tala_midi(0,0x80,60,0,0);tala_midi(1,0xb3,64,0,0);
            }
            int32_t *audio=automatic ? handover:manual;
            tala_render(audio,1,4096);
            assert(s.v.band.leader==1-seat && !s.held && s.v.note==-1);
            tala_render(audio+2,TAIL-1,4096);
        }
        assert(peak(manual,TAIL)>.005 && !memcmp(manual,handover,sizeof manual));
        /* Physical releases arrive late. The next turn can play and stop. */
        tala_key(64,0);tala_midi(0,0x80,60,0,0);tala_midi(1,0xb3,64,0,0);
        render((complete ? CYCLE/2:2*CYCLE)-TAIL+1);
        assert(s.v.band.leader==seat && !s.held);
        tala_midi(1,0x93,67,90,0);assert(s.held==1);
        tala_midi(1,0x93,67,0,0);assert(!s.held);
    }
}

static void answer(void)
{
    BandPhrase q;
    live(1,BAND_REPEAT,4);
    assert(phrase(PH_ANSWER,NULL,NULL)==9);
    for (int lap=1;lap<=4;lap++) {
        assert(s.v.band.cycle==(unsigned)lap && !s.v.band.leader && !s.v.band.recording);
        tala_midi(0,0x90,60,100,0);tala_midi(0,0x80,60,0,0);
        render(lap==1 ? CYCLE-1:CYCLE);
        assert(!s.v.band.notes);
    }
    assert(s.v.band.leader==1 && s.v.band.recording);
    tala_midi(0,0x90,64,100,0);render(7*PULSE);tala_midi(0,0x80,64,0,0);
    render(CYCLE-7*PULSE);
    assert(s.v.band.leader==1 && !s.v.band.recording && s.v.band.notes==1);
    assert(phrase(PH_SHARE,NULL,&q)==11 && q.take.n==1);
    TalaEvent e=q.take.events[0];
    assert(e.pitch==64 && !e.at && e.len==7);

    /* A guest's next eligible half starts within this very cycle. */
    live(1,BAND_COMPLETE,1);
    assert(phrase(PH_ANSWER,NULL,NULL)==9);
    render(CYCLE/2-2);assert(!s.v.band.recording && !s.v.band.leader);
    render(1);assert(s.v.band.recording && s.v.band.leader==1);
    tala_key(64,100);render(CYCLE/2);
    assert(!s.v.band.recording && !s.v.band.leader && !s.held);
    assert(phrase(PH_SHARE,NULL,&q)==11 && q.take.n==1);
    e=q.take.events[0];assert(e.at==84 && e.len==84);
    render(CYCLE/2-1);assert(s.v.band.leader==1 && !s.v.band.recording);
}

static void turns(void)
{
    tala_init(44100,1);tala_control(T_MODE,T_COMPOSE);
    BandPlan p=plan();submit(&p);render(1);
    BandPhrase first,second;
    assert(!s.v.band.leader && s.v.band.next==1);
    render(5*PULSE);tala_midi(0,0x90,60,87,0);tala_control(T_BEND,1);
    render(7*PULSE);tala_midi(0,0x80,60,0,0);tala_control(T_BEND,-1);
    render(CYCLE-12*PULSE);
    assert(s.v.band.leader==1 && s.v.band.notes==1);
    assert(phrase(PH_SHARE,NULL,&first)==11);
    const TalaEvent *e=first.take.events;
    assert(first.take.n==1 && e->at==5 && e->len==7 && e->vel==87 && e->pitch==60);
    assert(first.take.bends==2 && take_value(&first.take,6)==200 && !take_value(&first.take,13));
    assert(first.sa==51 && first.tuning==-12 && !first.pattern);
    tala_key(60,77);tala_key(60,0); /* off turn: ignored */
    render(CYCLE-1);assert(!s.v.band.leader && s.v.band.cycle==3);
    assert(phrase(PH_SHARE,NULL,&second)==11 && second.take.events[0].vel==87);
    render(165*PULSE-1);tala_midi(0,0x90,60,99,0);
    render(3*PULSE);tala_midi(0,0x80,60,0,0);
    assert(phrase(PH_SHARE,NULL,&second)==11);
    e=second.take.events;
    assert(second.take.n==1 && !second.take.bends && e->at==165 && e->len==3 && e->vel==99);
    assert(phrase(PH_KEEP,&first,NULL)==4 && phrase(PH_LAYER,&second,NULL)==4);
    assert(!takes[0].n && !s.v.undo);
    submit(&(BandPlan){0});render(1);
    assert(tala_can_save());
    tala_control(T_RECORD,1);
    assert(s.v.rec==T_ARM && phrase(PH_KEEP,&first,NULL)==4 && !takes[0].n);
    tala_control(T_RECORD,1);
    assert(phrase(PH_KEEP,&first,NULL)==9);
    assert(takes[0].n==1 && takes[0].events[0].vel==87 && takes[0].bends==2);
    assert(phrase(PH_LAYER,&first,NULL)==6); /* competing bend lanes */
    assert(phrase(PH_LAYER,&second,NULL)==9 && takes[0].n==2 && takes[0].events[1].len==3);
    tala_control(T_UNDO,1);assert(takes[0].n==1 && !s.v.undo);
    second.pattern=1;assert(phrase(PH_KEEP,&second,NULL)==10);
    assert(takes[0].events[0].vel==87 && !s.v.undo);
    second.pattern=0;assert(phrase(PH_KEEP,&second,NULL)==9 && !takes[0].bends);
    tala_control(T_UNDO,1);assert(takes[0].events[0].vel==87 && takes[0].bends==2);
}

static void cancel(int midi,int consumed)
{
    tala_init(44100,1);tala_control(T_SOURCE,1);
    BandPlan p=plan();p.start=513;
    submit(&p);
    if (consumed) {
        render(512);
        tala_midi(0,0xfa,0,0,0);tala_midi(0,0xf8,0,0,1);
        assert(!s.v.running);
    }
    if (midi) tala_midi(0,0xff,0,0,2); else tala_control(T_PANIC,1);
    assert(tala_band_cancelled() && !tala_band_submit(&p,sections,0,1));
    render(1024);
    assert(!s.v.running && !s.v.band.run && !s.struck && s.v.external==1);
    submit(&(BandPlan){0});render(1);assert(!tala_band_cancelled());
    ++p.run;p.start=(uint32_t)s.frames+3;submit(&p);render(4);
    assert(s.v.band.run==p.run && s.v.band.sam==p.start);
}

static void practice(void)
{
    /* Seven counts: handoff on pulse 84, not on a rounded beat. */
    for (int seat=0;seat<3;seat++) {
        tala_init(44100,1);
        BandPlan p=plan();p.seat=seat;p.players=7;
        p.score.style=BAND_COMPLETE;p.score.span=2;
        submit(&p);render(1);
        assert(!s.v.band.leader && s.v.band.next==1);
        assert(s.v.band.recording==(seat==0));
        render(81*PULSE);tala_midi(0,0x90,60,101,0);tala_control(T_BEND,1);
        render(3*PULSE);assert(s.v.band.leader==1 && !s.v.band.next);
        assert(s.v.band.recording==(seat==1));
        tala_midi(0,0x80,60,0,0);tala_midi(0,0x90,62,87,0);
        render(7*PULSE);tala_midi(0,0x80,62,0,0);tala_control(T_BEND,-1);
        render(77*PULSE);
        BandPhrase q;
        if (seat==2) assert(phrase(PH_SHARE,NULL,&q)==5);
        else {
            assert(phrase(PH_SHARE,NULL,&q)==11 && q.take.n==1);
            TalaEvent e=q.take.events[0];
            assert(e.pitch==(seat?62:60) && e.at==(seat?84:81) && e.len==(seat?7:3));
            assert(q.take.bends && q.take.curve[0].at==(seat?84:82));
        }
        assert(s.v.band.next==1);
        render(CYCLE-1);assert(s.v.band.next==2);
        render(CYCLE/2);assert(s.v.band.leader==2);
    }
}

static void protects_edits(void)
{
    tala_init(44100,1);tala_control(T_MODE,T_COMPOSE);
    BandPhrase q={.take={.n=1,.events={{4,5,60,80,0}}}};
    assert(tala_phrase_request(PH_KEEP,&q,0,&s.v));
    tala_control(T_LOOPVOICE,1);render(1);
    assert(tala_phrase_result(NULL)==4 && !takes[0].n && !s.v.undo);
    assert(tala_phrase_request(PH_LAYER,&q,0,&s.v));
    choose(10);render(1);
    assert(tala_phrase_result(NULL)==4 && !takes[10].n && !s.v.undo);
    choose(0);BandPlan p=plan();p.start=500;
    submit(&p);assert(phrase(PH_KEEP,&q,NULL)==4 && !takes[0].n);
}

static void watchdog(void)
{
    tala_init(44100,1);
    BandPlan p=plan();p.role=BAND_GUEST;p.seat=1;p.leased=1;
    s.frames=UINT32_MAX-900;p.start=(uint32_t)s.frames+100;p.lease=p.start+1451;
    submit(&p);render(1551);assert(s.v.running);
    render(1);assert(!s.v.running && !s.v.band.run && tala_band_cancelled());
    assert(!tala_band_submit(&p,sections,0,1));
    submit(&(BandPlan){0});render(1);assert(!tala_band_cancelled());
    tala_control(T_DRONE,3);p.start=(uint32_t)s.frames+2000;p.lease=p.start-500;
    submit(&p);render(2500);
    assert(!s.v.drone && !s.v.running && tala_band_cancelled());
    int32_t samples[512];tala_render(samples,256,4096);
    for (int i=0;i<512;i++) assert(!samples[i]);
}

int main(void)
{
    attacks();releases();answer();
    tabla();tabla_gates();swaps();
    watchdog();practice();protects_edits();
    delayed();
    const unsigned blocks[]={1,37,128,255,256,701};
    for (unsigned i=0;i<sizeof blocks/sizeof *blocks;i++) {
        phase(44100,1,blocks[i]);phase(24000000,544,blocks[i]);
    }
    correction(-5);correction(5);
    cues();owners();turns();
    for (int i=0;i<4;i++) cancel(i&1,i>>1);
    handoff();
    puts("group: starts, phase, cues, owners, turns, import, restore and cancellation OK");
}
