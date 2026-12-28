/* One audio-thread owner. Time is in 24 PPQN pulses from the same clock
   as the drums. A monitored attack becomes playable only on the next lap. */
enum { TAKE_ID=SEQUENCE_ID+CHORD, TAKE_HEADS=5 };
typedef struct { int source,index,start,raw; uint32_t pulse; } Capture;
static struct {
    int lead,started,pass,held,bend;
    uint32_t pulse;
    Capture capture[HELD];
    uint8_t active[TAKE_HEADS]; /* ticks left are wider than one byte */
    uint16_t left[TAKE_HEADS];
    uint16_t wait[T_LIVE_MAX],monitor[T_LIVE_MAX];
} tr
#ifdef TALA_PI32_SINGLE_CORE
    __attribute__((section(".pool")))
#endif
    ;

static void take_reset(void) { memset(&tr,0,sizeof tr); }
static int take_period(void) { return s.v.count*24; }
static int record_bend(void)
{
    return s.v.bend+(int)(s.bend*100.f+(s.bend<0 ? -.5f:.5f));
}

static int take_snap(int tick)
{
    static const int spacing[]={1,24,12,6,8};
    int n=spacing[s.v.grid];
    return (tick+n/2)/n*n;
}

/* Sample the input phase between pulses as well. Nearest clock tick when
   grid is off; the grid itself is always anchored to the cycle's first beat. */
static int take_now(void)
{
    if (!tr.started) return 0;
    if (s.v.external) return s.v.tick;
    return s.v.tick+(s.master.phase>=s.master.threshold/2);
}

static int take_length(const Capture *c,int rounded)
{
    int elapsed=(int)(tr.pulse-c->pulse)+rounded;
    if (elapsed>=take_period()) return take_period();
    int quantized=take_snap(c->raw+elapsed)-c->start;
    return step(0,quantized>0 ? quantized:elapsed,1,take_period());
}

static void take_point(int tick,int cents);
static void take_input(int ch,int key,int pitch,int vel);

static void take_lift(int i)
{
    Capture *c=&tr.capture[i];
    TalaEvent *e=&takes[s.v.pattern].events[c->index];
    e->len=take_length(c,take_now()-s.v.tick);
    if (tr.held==1 && tr.bend) {
        int end=(e->at+e->len)%take_period();
        if (end!=e->at) take_point(end,0);
        tr.bend=0;
    }
    *c=tr.capture[--tr.held];
}

static void take_finish(void)
{
    while (tr.held) take_lift(tr.held-1);
    tr.pass=tr.lead=s.v.remaining=0;
    s.v.rec=s.v.running && s.v.mode==T_COMPOSE ? T_LISTEN:T_STEP;
}

static void take_release(void)
{
    for (int i=0;i<TAKE_HEADS;i++) if (tr.left[i]) {
        ens_release(TAKE_ID+i);
        tr.left[i]=0;
    }
}

static void take_stop(void)
{
    take_finish();
    take_release();
    take_reset();
    s.v.tick=0;
}

static void take_begin(void)
{
    finish_write();
    s.v.lane=0;
    s.v.remaining=tr.pass=0;
    s.v.rec=(takes[s.v.pattern].n || s.v.melody) ? T_DUB:T_REC;
}

static void take_start(void)
{
    if (s.v.mode!=T_COMPOSE) return;
    finish_write();
    if (s.v.rec!=T_ARM) {s.v.rec=T_LISTEN;return;}
    s.v.remaining=s.v.leadin==2 ? s.v.count : s.v.leadin==1 ? 4:0;
    tr.lead=24*s.v.remaining;
    if (!tr.lead) take_begin();
}

static int take_count_in(uint64_t pulse)
{
    if (s.v.rec!=T_ARM) return 0;
    if (!tr.lead) {
        s.origin=pulse;
        take_begin();
        /* An early downbeat held across the last click starts at zero.
           Its physical voice is already sounding; do not attack twice. */
        for (unsigned i=0;i<s.held;i++) {
            Down k=s.down[i];
            take_input(k.channel,k.key,k.pitch,k.velocity);
        }
        return 0;
    }
    if (!(tr.lead%24)) {
        ens_click(s.v.remaining==tr.lead/24);
        s.v.remaining=tr.lead/24;
    }
    --tr.lead;
    return 1;
}

/* One gesture lane per cycle. Zero points explicitly end a previous pull.
   An unbent overdub doesn't remove an existing wheel performance. */
static int take_value(const TalaTake *t,int tick)
{
    int lo=0,hi=t->bends;
    while (lo<hi) {
        int mid=(lo+hi)/2;
        if (t->curve[mid].at<=tick) lo=mid+1; else hi=mid;
    }
    return lo ? t->curve[lo-1].cents:0;
}

static void take_point(int tick,int cents)
{
    TalaTake *t=&takes[s.v.pattern];
    int i=0;
    while (i<t->bends && t->curve[i].at<tick) ++i;
    if (i<t->bends && t->curve[i].at==tick) { t->curve[i].cents=cents;return; }
    if (t->bends>=T_CURVE_MAX) {
        s.v.full=1;
        if (cents) return;
        /* Even at capacity reserve the end of the last gesture for release. */
        if (i) t->curve[i-1].cents=0;
        return;
    }
    for (int j=t->bends;j>i;--j) t->curve[j]=t->curve[j-1];
    t->curve[i]=(TalaBend){tick,cents};
    ++t->bends;
}

static void take_input(int ch,int key,int pitch,int vel)
{
    TalaView *v=&s.v;
    int id=ch*128+key;
    TalaTake *t=&takes[v->pattern];
    for (int i=0;i<t->n;i++) if (tr.monitor[i]==id+1) tr.monitor[i]=0;
    if (v->rec<T_REC || v->fx || s.audition) return;
    for (int i=0;i<tr.held;i++) if (tr.capture[i].source==id) {take_lift(i);break;}
    if (!vel || (unsigned)pitch>127) return;
    int period=take_period(),raw=tr.started ? v->tick:0,start=take_snap(take_now());
    int pos=start%period,idx=0;
    while (idx<t->n && (t->events[idx].at!=pos || t->events[idx].pitch!=pitch ||
                        t->events[idx].voice!=v->voice)) ++idx;
    if (tr.held>=HELD || idx>=T_LIVE_MAX) {v->full=1;return;}
    if (!tr.pass) { remember(); tr.pass=1; }
    if (idx==t->n) ++t->n;
    else {
        /* Re-strike the same note on a grid cell as a correction. */
        for (int j=tr.held-1;j>=0;--j) if (tr.capture[j].index==idx) take_lift(j);
        for (int j=0;j<TAKE_HEADS;j++) if (tr.left[j] && tr.active[j]==idx) {
            ens_release(TAKE_ID+j);tr.left[j]=0;
        }
    }
    t->events[idx]=(TalaEvent){pos,1,pitch,vel,v->voice};
    tr.capture[tr.held++]=(Capture){id,idx,start,raw,tr.pulse};
    tr.monitor[idx]=id+1;
    tr.wait[idx]=period+start-raw;
    tr.bend=record_bend();
    if (tr.bend) take_point(pos,tr.bend);
}

static void take_clock(int tick)
{
    TalaView *v=&s.v;
    TalaTake *t=&takes[v->pattern];
    int period=take_period();
    if (tr.started) ++tr.pulse;
    v->tick=tick;
    if (tr.held) {
        int cents=record_bend();
        if (tr.bend!=cents || (!tick && cents)) take_point(tick,cents);
        tr.bend=cents;
    }
    for (int i=tr.held-1;i>=0;i--) {
        Capture *c=&tr.capture[i];
        TalaEvent *e=&t->events[c->index];
        e->len=take_length(c,0);
        if (tr.pulse-c->pulse>=(unsigned)period) {
            e->len=period;
            tr.capture[i]=tr.capture[--tr.held];
        }
    }
    int bend=take_value(t,tick);
    for (int j=0;j<TAKE_HEADS;j++) if (tr.left[j]) {
        if (!--tr.left[j]) ens_release(TAKE_ID+j);
        else ens_take_bend(TAKE_ID+j,bend);
    }
    for (int i=0;i<t->n;i++) {
        if (tr.wait[i]) --tr.wait[i];
        const TalaEvent *e=&t->events[i];
        if (tr.wait[i] || tr.monitor[i] || (e->at!=tick && (tr.started || !tick))) continue;
        int age=(period+tick-e->at)%period;
        if (age>=e->len) continue;
        int slot=-1;
        for (int j=0;j<TAKE_HEADS;j++) if (!tr.left[j]) {slot=j;break;}
        if (slot<0) continue;
        int id=TAKE_ID+slot;
        tr.left[slot]=e->len-age;
        tr.active[slot]=i;
        ens_note(id,t->voice ? t->voice-1:e->voice,hz(e->pitch),e->vel/127.f);
        ens_take_bend(id,bend);
        s.last_note=s.frames;
    }
    tr.started=1;
}

static void take_control(int action,int d)
{
    TalaView *v=&s.v;
    TalaTake *t=&takes[v->pattern];
    if (action>=T_MIX1 && action<=T_REED4) {
        int k=action-T_MIX1;
        uint8_t *val=&v->backing[k/4][k%4];
        *val=step(*val,d,k==4?50:0,k==4?200:100);
        config();return;
    }
    if (action==T_TUNE) {v->tuning=step(v->tuning,d,-100,100);config();return;}
    if (action==T_INTERVAL) {v->interval=rotate(v->interval,d,4);config();return;}
    if (v->mode!=T_COMPOSE) return;
    switch (action) {
    case T_RECORD:
        if (v->fx || s.audition) return;
        if (v->rec>=T_ARM) {take_finish();return;}
        finish_write();v->lane=0;
        if (!v->running) v->rec=T_ARM;
        else take_begin();
        break;
    case T_GRID: v->grid=rotate(v->grid,d,5); break;
    case T_LEADIN: v->leadin=rotate(v->leadin,d,3); break;
    case T_LOOPVOICE:
        ++v->phrase_revision;
        v->loop_voice=t->voice=rotate(t->voice,d,T_VOICES+1); break;
    case T_ERASE:
        if (v->running || (d!=1 && d!=2)) return;
        take_stop();finish_write();remember();
        if (d==2) v->muted=s.masks[v->pattern]=0;
        else {
            t->n=t->bends=0;
            s.lines[v->pattern]=(Line){0};
            memset(&curves[v->pattern],0,sizeof(Curve));
            v->full=0;refresh_line();
        }
        break;
    }
}

static void take_view(TalaView *v)
{
    const TalaTake *t=&takes[v->pattern];
    v->live_count=t->n;
    if (t->n) memcpy(v->live,t->events,t->n*sizeof(TalaEvent));
    if (t->bends) {
        int j=0,cents=0;
        for (int i=0;i<96;i++) {
            int tick=i*v->count/4;
            while (j<t->bends && t->curve[j].at<=tick) cents=t->curve[j++].cents;
            v->ribbon[i]=cents ? step(50,cents/18,1,100):0;
        }
    }
}
