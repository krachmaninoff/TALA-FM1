/* Local performance layer. Only the audio owner mutates the clock and
   musical state. No IP, radio, file or UI operations below this boundary. */
typedef struct {
    BandPlan plan;
    uint8_t section[4],guide,capture;
} GroupUpdate;
typedef struct {
    GroupUpdate update;
    unsigned pending,request,reply,cancel;
    BandPhrase data;
    int from_inbox,delta,pattern;
    uint32_t revision;
} GroupMail;
static struct {
    GroupMail mail;
    GroupUpdate current;
    BandScore original,score;
    BandPhrase turn,working,preview;
    int external,solo,rest,recording,answer,repeat,previewing,preview_next;
    int trim,credit,held,position,last_bend,split_turn;
    uint32_t finished;
    int key[HELD],index[HELD];
    uint16_t left[5];
} band
#ifdef TALA_PI32_SINGLE_CORE
    __attribute__((section(".pool")))
#endif
    ;

/* Single producer/single consumer. The foreground retries a busy plan on
   the next frame. A phrase is never read until its owner hands it over. */
int tala_band_submit(const BandPlan *p,const uint8_t sections[4],int guide,int capture)
{
    if (tala_acquire(&band.mail.pending) || (p->role && tala_acquire(&band.mail.cancel))) return 0;
    GroupUpdate *u=&band.mail.update;
    u->plan=*p;
    memcpy(u->section,sections,4);
    u->guide=!!guide;u->capture=!!capture;
    tala_publish(&band.mail.pending,1);
    return 1;
}

int tala_band_cancelled(void) {return tala_acquire(&band.mail.cancel)!=0;}

int tala_phrase_request(int action,const BandPhrase *phrase,int delta,const TalaView *expected)
{
    if (!expected || action<1 || action>PH_CLEAR || tala_acquire(&band.mail.request) ||
        tala_acquire(&band.mail.reply)) return 0;
    band.mail.pattern=expected->pattern;
    band.mail.revision=expected->phrase_revision;
    band.mail.from_inbox=phrase!=0;
    if (phrase) band.mail.data=*phrase;
    band.mail.delta=step(0,delta,-24,24);
    tala_publish(&band.mail.request,action);
    return 1;
}

int tala_phrase_result(BandPhrase *out)
{
    int result=tala_acquire(&band.mail.reply);
    if (result) {
        if (out && result==11) *out=band.mail.data;
        tala_publish(&band.mail.reply,0);
    }
    return result;
}

static int group_linked(void) { return band.current.plan.role!=BAND_OFF; }
static int group_playing(void) { return s.v.band.run && s.v.running; }
static int group_drone(void)
{
    if (!group_playing()) return s.v.drone;
    int bed=band.current.guide || s.v.band.drone==s.v.band.seat ? s.v.drone : 0;
    s.v.band.bed_on=bed && s.v.bed_level;
    return bed;
}
static int group_drum(int beat,int sub)
{
    if (band.rest || band.score.style==BAND_DRONE) return 0;
    if (!band.current.guide && s.v.band.tabla!=s.v.band.seat) return 0;
    if (band.score.style==BAND_SAM || band.solo>=0) return !beat && !sub;
    if (band.score.style==BAND_RHYTHM && s.v.band.leader) return 0;
    return 1;
}
static int group_block(int a)
{
    if (!group_linked()) return 0;
    if (a==T_SOURCE || a==T_PLAY || a==T_RECALL || a==T_FILL) return 1;
    if (!group_playing()) return 0;
    if (a==T_TUNE) return 1;
    if (s.v.fx && a>=T_K1 && a<=T_K4) return 0;
    if (a==T_K1 && !s.v.bend) return 1;
    if ((a==T_K2 || a==T_K3) && s.v.mode!=T_DRONE_MODE) return 1;
    return band.score.lock_scale && (a==T_SCALE || (a==T_SCALE_BANK &&
        s.v.mode!=T_DRONE_MODE && s.v.mode!=T_COMPOSE));
}
static void group_reset(void)
{
    memset(&band,0,sizeof band);
    band.solo=-1;
}
static void group_quiet(void)
{
    for (int i=0;i<5;i++) if (band.left[i]) {
        ens_release(TAKE_ID+5+i);band.left[i]=0;
    }
    band.previewing=0;
}
static void group_restore(void)
{
    TalaView *v=&s.v;
    group_quiet();
    band.preview_next=band.repeat=band.recording=band.answer=band.held=0;
    band.solo=-1;
    band.trim=band.credit=0;
    if (v->band.run) {
        band.finished=v->band.run;
        stop();
        v->bpm=band.original.bpm;v->sa=band.original.sa;v->scale=band.original.scale;
        v->tuning=band.original.tuning;v->external=band.external;
        if (v->pattern!=band.original.pattern) choose(band.original.pattern);
    }
    v->band=(BandPlaying){.leader=BAND_NONE,.next=BAND_NONE,.notes=band.turn.take.n,
                          .tabla=BAND_NONE,.drone=BAND_NONE};
    config();
}
static void group_cancel(void)
{
    if (band.current.plan.role==BAND_GUEST) s.v.drone=0;
    if (group_linked() || tala_acquire(&band.mail.pending)) {
        tala_publish(&band.mail.cancel,1);
        group_restore();
    }
    band.current.plan.role=BAND_OFF;
    band.current.plan.run=0;
    band.turn.take.n=s.v.band.notes=0;
    ++s.v.phrase_revision;
    tala_publish(&band.mail.pending,0);
    tala_publish(&band.mail.request,0);
    tala_publish(&band.mail.reply,0);
}

/* Capture a full local cycle in volatile memory. No edit to the stored
   line, its undo or other members' music is implicit in a turn. */
static void group_input(int ch,int key,int pitch,int vel)
{
    if (vel) ++s.v.band.hits;
    if (!band.recording) return;
    TalaTake *t=&band.working.take;
    int id=128*ch+key;
    for (int i=0;i<band.held;i++) if (band.key[i]==id) {
        TalaEvent *e=&t->events[band.index[i]];
        e->len=step(0,band.position-e->at,1,take_period());
        band.key[i]=band.key[--band.held];band.index[i]=band.index[band.held];break;
    }
    if (!vel) return;
    if (t->n>=T_LIVE_MAX || band.held>=HELD) {s.v.full=1;return;}
    band.key[band.held]=id;band.index[band.held++]=t->n;
    t->events[t->n++]=(TalaEvent){band.position,1,pitch,vel,s.v.voice};
}

static void group_begin_turn(void)
{
    s.v.band.recording=band.recording=1;band.last_bend=0;
    band.working.take.n=band.working.take.bends=band.working.take.voice=0;
    band.working.pattern=s.v.pattern;band.working.sa=s.v.sa;
    band.working.tuning=s.v.tuning;band.working.voice=s.v.voice;
}

static void group_finish_turn(int end)
{
    TalaTake *t=&band.working.take;
    if (band.recording && t->n) {
        for (int i=0;i<band.held;i++) {
            TalaEvent *e=&t->events[band.index[i]];
            e->len=end-e->at;
        }
        band.turn=band.working;
        ++s.v.phrase_revision;
        s.v.band.notes=t->n;
    }
    band.held=band.recording=s.v.band.recording=0;
}

static int group_phrase(int action)
{
    BandPhrase *p=band.mail.from_inbox ? &band.mail.data:&band.turn;
    if ((action==PH_KEEP || action==PH_LAYER) &&
        (s.v.pattern!=band.mail.pattern || s.v.phrase_revision!=band.mail.revision ||
         band.current.plan.run || s.v.rec>=T_ARM || s.v.writing || s.v.running || s.v.mode!=T_COMPOSE)) return 4;
    if (action==PH_CLEAR) {
        group_quiet();band.repeat=band.answer=band.preview_next=0;
        if (!band.mail.from_inbox) {band.turn.take.n=s.v.band.notes=0;++s.v.phrase_revision;}
        return 9;
    }
    if (action==PH_ANSWER) {band.answer=1;return 9;}
    if (!p->take.n && !band.mail.from_inbox && takes[s.v.pattern].n) {
        p->take=takes[s.v.pattern];p->pattern=s.v.pattern;p->sa=s.v.sa;
        p->tuning=s.v.tuning;p->voice=s.v.voice;
        s.v.band.notes=p->take.n;++s.v.phrase_revision;
    }
    if (!p->take.n) return 5;
    if (action==PH_SHARE) {
        if (!band.mail.from_inbox) memcpy(&band.mail.data,&band.turn,sizeof band.turn);
        return 11;
    }
    if (p->pattern>=T_PATTERNS || tala_scores[p->pattern].grid.counts!=s.v.count) return 10;
    if (action==PH_KEEP || action==PH_LAYER) {
        TalaTake *t=&takes[s.v.pattern];
        if (action==PH_LAYER && (t->n+p->take.n>T_LIVE_MAX || (t->bends && p->take.bends))) return 6;
        remember();take_release();take_reset();
        if (action==PH_KEEP) *t=p->take;
        else {
            memcpy(t->events+t->n,p->take.events,sizeof(TalaEvent)*p->take.n);
            t->n+=p->take.n;
            if (p->take.bends) {
                t->bends=p->take.bends;memcpy(t->curve,p->take.curve,sizeof t->curve);
            }
        }
        s.v.loop_voice=t->voice;
        return 9;
    }
    if (!group_playing()) return 4;
    if (action==PH_REPEAT && band.repeat) {
        band.repeat=band.preview_next=0;group_quiet();return 9;
    }
    group_quiet();band.preview=*p;
    if (action==PH_REVOICE) band.preview.take.voice=s.v.voice+1;
    if (action==PH_TRANSPOSE) for (int i=0;i<p->take.n;i++) {
        TalaEvent *e=&band.preview.take.events[i];
        e->pitch=step(e->pitch,s.v.sa-p->sa+band.mail.delta,0,127);
    }
    if (action==PH_REVOICE || action==PH_TRANSPOSE) {
        band.turn=band.preview;s.v.band.notes=band.turn.take.n;
        ++s.v.phrase_revision;
        if (action==PH_TRANSPOSE) band.turn.sa=s.v.sa;
    }
    band.preview_next=1;band.repeat=action==PH_REPEAT;
    return 9;
}

static unsigned group_leader(unsigned turn)
{
    unsigned mask=s.v.band.players,style=band.score.style;
    if (band.solo>=0) return (unsigned)band.solo;
    if (style==BAND_FREE || style==BAND_DRONE || style==BAND_ARRANGE) return BAND_NONE;
    int n=0;
    for (int i=0;i<5;i++) if (mask&(1u<<i)) ++n;
    if (n<2) return 0;
    unsigned ordinal=style==BAND_TRADE ? turn%n : (turn&1u ? 1+(turn/2)%(n-1):0);
    for (int i=0;i<5;i++) if ((mask&(1u<<i)) && !ordinal--) return i;
    return 0;
}

/* A swap lasts one whole cycle, including both halves of Complete. A
   removed seat must not take the lead, even on a late plan update. */
static int group_target(const BandPlan *p)
{
    return p->target<BAND_SEATS && (p->next_players&(1u<<p->target));
}

static unsigned group_next(void)
{
    const BandPlaying *a=&s.v.band;
    const BandPlan *p=&band.current.plan;
    if (band.split_turn && band.position<take_period()/2)
        return group_leader(1+2*((a->cycle-1)/band.score.span));
    if (p->at==a->cycle+1) {
        if (p->cue==CUE_END) return BAND_NONE;
        if ((p->cue==CUE_SWAP || p->cue==CUE_SOLO) && group_target(p)) return p->target;
    }
    if (a->style==BAND_COMPLETE && band.solo<0) return 0;
    return group_leader(a->cycle/band.score.span);
}

static void group_settings(BandScore score,int pattern)
{
    TalaView *v=&s.v;
    band.score=score;
    v->band.tabla=score.tabla;v->band.drone=score.drone;
    v->sa=score.sa;v->tuning=score.tuning;v->bpm=score.bpm;
    if (score.lock_scale) v->scale=score.scale;
    if (pattern!=v->pattern) {release_sequence();choose(pattern);}
    v->external=0;
    v->pending=0;
}

static int group_sam(uint32_t cycle,uint64_t pulse)
{
    BandPlaying *a=&s.v.band;
    BandPlan *p=&band.current.plan;
    group_finish_turn(take_period());group_quiet();
    a->warning=0;
    a->cycle=cycle;a->sam=(uint32_t)s.frames;
    a->cue=p->at==cycle ? p->cue:0;
    if (a->cue==CUE_END) {group_restore();return 0;}
    if (a->cue) {
        a->players=p->next_players;
        if (a->cue==CUE_SET || a->cue==CUE_SECTION) {
            int pattern=p->next.pattern;
            if (a->cue==CUE_SECTION) {
                a->section=p->section;
                int local=band.current.section[p->section];
                if (local<T_PATTERNS && tala_scores[local].grid.counts==tala_scores[pattern].grid.counts) pattern=local;
                else if (local!=BAND_NONE) a->warning=1;
            }
            group_settings(p->next,pattern);
            s.rounds=cycle-1;s.origin=pulse;
            master_tempo(&s.master,1000u*s.v.bpm);
        }
        if (a->cue==CUE_SOLO) band.solo=p->target;
        if (a->cue==CUE_RETURN || a->cue==CUE_SET) band.solo=-1;
        if (a->cue==CUE_FILL) s.v.fill=1;
    }
    if (band.solo>=0 && !(a->players&(1u<<band.solo))) band.solo=-1;
    band.rest=a->cue==CUE_BREAK;
    a->style=band.score.style;
    unsigned span=band.score.span;
    int swap=a->cue==CUE_SWAP && group_target(p);
    a->leader=swap ? p->target:group_leader((cycle-1)/span);
    band.position=0;
    band.split_turn=a->style==BAND_COMPLETE && band.solo<0 && !swap;
    if (band.split_turn) a->leader=0;
    a->next=group_next();
    if (!band.rest && (band.answer || (band.current.capture && (a->leader==a->seat || a->leader==BAND_NONE)))) {
        group_begin_turn();
        /* Explicit ANSWER records a full cycle, independent of leadership. */
        if (band.answer && band.split_turn) band.split_turn=2;
        band.answer=0;
    }
    if (band.preview_next || band.repeat) {
        if (tala_scores[band.preview.pattern].grid.counts==s.v.count) band.previewing=1;
        else {band.repeat=0;a->warning=1;}
        band.preview_next=0;
    }
    config();return 1;
}

/* Leave the written last count and its half-count response in place.
   A closed Ta then an open Na lead into the new player's unaltered sam.
   These two slots are otherwise empty; the regular fill owns them first. */
static void group_pickup(int tick)
{
    TalaView *v=&s.v;
    const BandPlaying *a=&v->band;
    const BandPlan *p=&band.current.plan;
    int left=take_period()-tick;
    if ((left!=18 && left!=6) || v->fill || !v->mix || a->leader==a->next ||
        a->leader>=BAND_SEATS || !(a->players&(1u<<a->leader))) return;
    if (p->at==a->cycle+1 && p->cue && p->cue!=CUE_SWAP) return;
    int beat=v->count-1;
    if ((v->muted&(1<<beat)) || !group_drum(beat,24-left)) return;
    v->bol=left==18 ? T_TA:T_NA;
    ens_hit(v->bol,tala_scores[v->pattern].velocity[beat]*(left==18 ? .72f:.92f)/127.f);
    s.last_hit=s.frames;s.struck=1;
}

static void group_tick(int tick)
{
    band.position=tick;
    BandPlaying *a=&s.v.band;
    if (band.split_turn && tick==take_period()/2) {
        a->leader=group_leader(1+2*((a->cycle-1)/band.score.span));
        a->next=group_next();
        if (band.split_turn==1 && a->leader) {
            group_finish_turn(tick);
            if (!band.rest && band.current.capture && a->leader==a->seat) group_begin_turn();
        }
    }
    if (a->style==BAND_TRADE) group_pickup(tick);
    if (band.recording) {
        TalaTake *t=&band.working.take;
        int bend=record_bend();
        if (bend!=band.last_bend && t->bends<T_CURVE_MAX) {
            t->curve[t->bends++]=(TalaBend){tick,bend};band.last_bend=bend;
        }
    }
    if (!band.previewing) return;
    TalaTake *t=&band.preview.take;
    int cents=take_value(t,tick);
    for (int i=0;i<5;i++) if (band.left[i]) {
        if (!--band.left[i]) ens_release(TAKE_ID+5+i);
        else ens_take_bend(TAKE_ID+5+i,cents);
    }
    for (int i=0;i<t->n;i++) {
        const TalaEvent *e=t->events+i;
        if (e->at!=tick) continue;
        for (int j=0;j<5;j++) if (!band.left[j]) {
            ens_note(TAKE_ID+5+j,t->voice?t->voice-1:e->voice,hz(e->pitch),e->vel/127.f);
            ens_take_bend(TAKE_ID+5+j,cents);
            band.left[j]=e->len;break;
        }
    }
}

static void group_consume(void)
{
    GroupMail *m=&band.mail;
    BandPlaying *a=&s.v.band;
    if (tala_acquire(&m->pending)) {
        BandPlan *p=&m->update.plan;
        int previous_drone=group_drone();
        uint32_t old=band.current.plan.run;
        if (a->run && a->run!=p->run) group_restore();
        if (old!=p->run) band.finished=0;
        if (p->correction!=band.current.plan.correction) band.trim=p->trim;
        band.current=m->update;
        a->seat=p->seat;a->active=p->active;
        a->guide=band.current.guide;a->capture=band.current.capture;
        memcpy(a->voices,p->voices,sizeof a->voices);
        if (a->run) {
            /* Removals and silent handoffs are immediate even with a future
               cue armed. A stale pre-commit snapshot must not undo the sam. */
            int crossed=p->cue && p->at<=a->cycle;
            const BandScore *score=crossed ? &p->next:&p->score;
            a->players=crossed ? p->next_players:p->players;
            a->tabla=band.score.tabla=score->tabla;a->drone=band.score.drone=score->drone;
            if (band.solo>=0 && !(a->players&(1u<<band.solo))) band.solo=-1;
            a->next=group_next();
        }
        if (!p->role) {
            a->players=0;band.turn.take.n=a->notes=0;
            tala_publish(&m->cancel,0);
        }
        if (group_drone()!=previous_drone) config();
        tala_publish(&m->pending,0);
    }
    unsigned action=tala_acquire(&m->request);
    if (action) {
        int status=group_phrase(action);
        tala_publish(&m->reply,status);
        tala_publish(&m->request,0);
    }
}

static unsigned group_block_length(unsigned n)
{
    BandPlan *p=&band.current.plan;
    if (!p->run || band.finished==p->run) return n;
    if (p->leased) {
        int32_t left=(int32_t)(p->lease-(uint32_t)s.frames);
        if (left<=0) {
            /* A stalled foreground must not leave the guest playing after
               the host reclaims the rhythm. Retire this run even before start. */
            tala_panic();s.v.band.warning=1;
            return n;
        }
        if ((unsigned)left<n) n=(unsigned)left;
    }
    if (s.v.band.run==p->run) return n;
    int32_t delay=(int32_t)(p->start-(uint32_t)s.frames);
    if (delay>0) return (unsigned)delay<n ? (unsigned)delay:n;
    if (delay< -512 || p->seat>=5 || !p->score.span) {band.finished=p->run;s.v.band.warning=1;return n;}
    TalaView *v=&s.v;
    band.original=(BandScore){.pattern=v->pattern,.scale=v->scale,.sa=v->sa,.bpm=v->bpm,.tuning=v->tuning};
    band.external=v->external;
    stop();
    group_settings(p->score,p->score.pattern);
    v->band.run=p->run; v->band.players=p->players; v->title=0;
    v->running=master_init(&s.master,s.num,s.den,1000u*v->bpm);
    s.rounds=p->cycle-1;take_start();
    return n;
}

static void group_slew(unsigned n)
{
    if (!group_playing() || !band.trim) return;
    band.credit+=n;
    if (band.credit<512) return;
    band.credit-=512;
    if (band.trim>0) {s.master.phase+=s.master.increment;--band.trim;}
    else if (s.master.phase>=s.master.increment) {s.master.phase-=s.master.increment;++band.trim;}
}
