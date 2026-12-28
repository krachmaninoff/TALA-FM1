#include "room.h"
#include "catalog.h"
#include <string.h>

/* A guest repeats its intent; the host repeats the entire committed state.
   A request names the revision it was made against, so even a retry with a
   NEW serial can't schedule a second fill after the first one has fired. */
enum {
    EPOCH=4, NONCE=8, SERIAL=12, SENT=16, REV=20,
    WANT=24, VOICE, HIT, REQUEST, DEST, UP_SIZE=DEST+2,
    ECHO=24, RECEIVED=28, RATE=32, RUN=36, CYCLE=40, SAM=44, AT=48,
    SEAT=52, MEMBERS, READY, PLAYERS, NEXT_PLAYERS, ACTIVE, CUE, TARGET,
    SECTION, VOICES, SCORE=VOICES+5, NEXT=SCORE+11, APPLIED=NEXT+11,
    DOWN_SIZE=APPLIED+5, BYE_SIZE=SERIAL+5
};

static uint32_t get(const uint8_t *p)
{
    return p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}
static void put(uint8_t *p,uint32_t x)
{
    p[0]=(uint8_t)x; p[1]=(uint8_t)(x>>8); p[2]=(uint8_t)(x>>16); p[3]=(uint8_t)(x>>24);
}
static uint8_t check(const uint8_t *p,unsigned n)
{
    unsigned x=0;
    while (n--) x=(x*33u)^*p++;
    return (uint8_t)x;
}
static int owner(unsigned i) {return i<BAND_SEATS || i==BAND_NONE;}
static int valid(const BandScore *s)
{
    return s->bpm>=20 && s->bpm<=300 && s->pattern<T_PATTERNS &&
           s->sa>=36 && s->sa<=59 && s->scale<T_SCALES &&
           s->tuning>=-100 && s->tuning<=100 && s->style<BAND_STYLES &&
           (s->span==1 || s->span==2 || s->span==4) && s->lock_scale<=1 &&
           owner(s->tabla) && owner(s->drone);
}
/* The nine byte fields are contiguous on both ABIs. Never copy tail padding. */
static void encode(uint8_t *p,const BandScore *s)
{
    p[0]=(uint8_t)s->bpm; p[1]=(uint8_t)(s->bpm>>8);
    memcpy(p+2,(const uint8_t *)s+2,9);
}
static int decode(BandScore *s,const uint8_t *p)
{
    s->bpm=(uint16_t)(p[0]+256u*p[1]);
    memcpy((uint8_t *)s+2,p+2,9);
    return valid(s);
}
static uint32_t advance(uint32_t n) {return n+1 ? n+1 : 1;}
static unsigned bit(unsigned seat) {return 1u<<seat;}
static void announce(Room *r) {r->send=(r->members|r->pending)&~1u;}

/* No silent owner reassignment to a seat which is absent or only listening. */
static int assigned(const BandScore *s,unsigned players)
{
    return (s->tabla==BAND_NONE || (players&bit(s->tabla))) &&
           (s->drone==BAND_NONE || (players&bit(s->drone)));
}

void room_init(Room *r,int role,uint32_t nonce,unsigned num,unsigned den,const BandScore *score)
{
    BandScore s=score ? *score : (BandScore){0};
    memset(r,0,sizeof *r);
    r->rate=den ? (float)num/(float)den : 0.f;
    if (r->rate<32000.f || r->rate>192000.f) return;
    r->hz=(uint32_t)(r->rate+.5f);
    r->nonce=nonce ? nonce : 1;
    r->plan.score=r->plan.next=s;
    if (role==BAND_HOST && valid(&s)) {
        r->epoch=r->peer_nonce[0]=r->generation=r->nonce;
        r->plan.role=BAND_HOST;
        r->members=r->ready=r->locked=1;
    } else if (role==BAND_GUEST) {
        r->plan.role=BAND_GUEST;
        r->plan.seat=BAND_NONE;
        r->send=1;
    }
}

int room_peer(Room *r,uint32_t ip)
{
    if (r->plan.role==BAND_GUEST)
        return r->plan.seat<5 && (r->members&bit(r->plan.seat)) && ip==r->address[0] ? 0 : -1;
    for (int i=1;i<5;i++) if (ip==r->address[i] && (r->members&bit(i))) return i;
    return -1;
}
int room_confirm(Room *r,int seat)
{
    if (r->plan.role!=BAND_HOST || (unsigned)seat>=5 || !(r->pending&bit(seat))) return 0;
    r->pending&=~bit(seat);
    r->members|=bit(seat);
    r->lost=0;
    announce(r);
    return 1;
}
static void relinquish(BandScore *s,int i)
{
    if (s->tabla==i) s->tabla=0;
    if (s->drone==i) s->drone=0;
}
static void drop_player(BandPlan *b,int seat)
{
    unsigned keep=~bit(seat);
    b->players&=keep; b->next_players&=keep; b->active&=keep;
    b->voices[seat]=0;
    relinquish(&b->score,seat); relinquish(&b->next,seat);
    if (b->target==seat) {
        b->target=0;
        if (b->cue==CUE_JOIN || b->cue==CUE_SOLO || b->cue==CUE_SWAP) {b->cue=0; b->at=0;}
    }
}
int room_remove(Room *r,int seat)
{
    BandPlan *b=&r->plan;
    if (b->role!=BAND_HOST || (unsigned)seat>=5 || !seat || !r->address[seat]) return 0;
    unsigned keep=~bit(seat);
    if (r->members&bit(seat)) {
        r->revoked_ip[seat]=r->address[seat];
        r->revoked_nonce[seat]=r->peer_nonce[seat];
        r->revoke|=bit(seat);
        r->lost=1;
        if (b->run && (int32_t)(r->now-r->seen[seat])<(int32_t)r->hz) {
            unsigned parts=0;
            if (b->score.tabla==seat || (b->cue && b->next.tabla==seat)) parts|=PART_TABLA;
            if (b->score.drone==seat || (b->cue && b->next.drone==seat)) parts|=PART_DRONE;
            if (parts) {r->hold|=parts; r->hold_until=r->now+r->hz;}
        }
    }
    r->address[seat]=r->peer_nonce[seat]=0;
    r->members&=keep; r->pending&=keep; r->ready&=keep;
    drop_player(b,seat);
    announce(r);
    return 1;
}
int room_ready(Room *r,int on)
{
    BandPlan *b=&r->plan;
    if (b->role!=BAND_GUEST || b->seat>=5 || !(r->members&bit(b->seat)) || b->run) return 0;
    r->want=on!=0;
    r->send=1;
    return 1;
}
int room_play(Room *r,uint32_t now)
{
    BandPlan *b=&r->plan;
    /* A retry while waiting for lock/ack is still consent, never a toggle. */
    if (b->role==BAND_GUEST) return room_ready(r,1);
    if (b->role!=BAND_HOST || b->run || !(r->ready&~1u) || !valid(&b->score) ||
        !assigned(&b->score,r->ready)) return 0;
    b->run=r->generation=advance(r->generation);
    b->start=r->sam=now+r->hz;
    b->cycle=r->cycle=1;
    b->players=b->next_players=(uint8_t)r->ready;
    b->next=b->score;
    r->now=now;
    r->revision=advance(r->revision);
    announce(r);
    return 1;
}

/* Only predict one or two cycles from an actual sam, never accumulate a
   rounded period. Even two 16-count cycles at 20 BPM fit in 32 bits. */
static uint32_t period(const Room *r,const BandScore *s)
{
    return (uint32_t)(r->rate*(60*tala_scores[s->pattern].grid.counts)/s->bpm+.5f);
}
int room_cue(Room *r,int cue,int target,int section,const BandScore *next)
{
    BandPlan *b=&r->plan;
    if (!b->run || b->cue || cue<=CUE_NONE || cue>CUE_JOIN || (unsigned)target>=5 ||
        (unsigned)section>=4) return 0;
    unsigned mask=bit(target);
    if (cue==CUE_JOIN) {
        if (!(r->ready&mask) || (b->players&mask)) return 0;
    } else if ((cue==CUE_SOLO || cue==CUE_SWAP) && !(b->players&mask)) return 0;
    if (b->role==BAND_GUEST) {
        if (cue>CUE_SWAP || r->request || !(b->players&bit(b->seat))) return 0;
        r->request=(uint8_t)cue; r->target=(uint8_t)target;
        r->send=1;
        return 1;
    }
    if (cue==CUE_SET && !next) return 0;
    if (next && ((cue!=CUE_SET && cue!=CUE_SECTION) || !valid(next) ||
        !assigned(next,b->players) || r->hold)) return 0;
    b->next=next ? *next : b->score;
    b->next_players=b->players;
    if (cue==CUE_JOIN) b->next_players|=mask;
    b->cue=(uint8_t)cue; b->target=(uint8_t)target; b->section=(uint8_t)section;
    b->at=r->cycle+1;
    if ((int32_t)(r->sam+period(r,&b->score)-r->now)<(int32_t)(r->hz/2)) ++b->at;
    r->revision=advance(r->revision);
    announce(r);
    return 1;
}

static int persistent(int cue)
{
    return cue==CUE_SET || cue==CUE_SECTION || cue==CUE_SOLO || cue==CUE_RETURN;
}
static void commit(Room *r,BandPlan *b)
{
    if (persistent(b->cue)) r->applied=r->revision;
    b->score=b->next;
    b->players=b->next_players;
    if (b->cue==CUE_END) {
        b->run=b->cycle=b->start=0;
        b->leased=b->lease=0;
        b->players=b->next_players=0;
        b->trim=0;
    }
    b->at=b->cue=0;
}
static void disconnect(Room *r)
{
    uint32_t nonce=advance(r->nonce);
    float rate=r->rate;
    room_init(r,BAND_GUEST,nonce,r->hz,1,NULL);
    r->rate=rate;
    r->lost=1;
}

void room_poll(Room *r,uint32_t now,const BandPlaying *a,int voice,int hit)
{
    BandPlan *b=&r->plan;
    r->now=now;
    r->voice=(unsigned)voice<T_VOICES ? (uint8_t)voice : 0;
    r->hit=hit!=0;
    int running=b->run && a && a->run==b->run && a->cycle;
    if (running) r->local_cycle=a->cycle;
    if (b->role==BAND_GUEST) {
        if (r->epoch && ((int32_t)(now-r->seen[0])>(int32_t)(2*r->hz) ||
            (b->leased && (int32_t)(now-b->lease)>=0))) {disconnect(r);return;}
        if (!running) return;
        if (b->cue && a->cycle>=b->at) {
            /* Receipt on the foreground thread is not proof the renderer
               consumed the update before sam. Never acknowledge a missed SET. */
            if (persistent(b->cue) && (a->cycle!=b->at || a->cue!=b->cue)) {
                disconnect(r);return;
            }
            if (b->cue==CUE_END) r->generation=b->run;
            commit(r,b);
        }
        /* sam stays fixed while audio consumes the correction. Don't keep
           adding the same observed error on every received heartbeat. */
        if (b->run && r->cycle==a->cycle && r->corrected!=a->cycle) {
            int32_t error=(int32_t)(a->sam-r->sam);
            int32_t limit=(int32_t)(r->hz/8);
            b->trim=error>limit ? limit : error < -limit ? -limit : error;
            b->correction=a->cycle;
            r->corrected=a->cycle;
        }
        return;
    }
    if (b->role!=BAND_HOST) return;
    if (r->hold && (int32_t)(now-r->hold_until)>=0) r->hold=0;
    b->voices[0]=r->voice;
    b->active=(uint8_t)((b->active&~1u)|r->hit);
    for (int i=1;i<5;i++) if (r->address[i] && (int32_t)(now-r->seen[i])>(int32_t)(2*r->hz)) {
        room_remove(r,i);
    }
    if (!b->run) return;
    if (running) {r->cycle=a->cycle; r->sam=a->sam;}
    if (b->cue && (r->cycle>=b->at || (b->cue==CUE_END && !running &&
        (int32_t)(now-r->sam)>=(int32_t)(period(r,&b->score)*(b->at-r->cycle))))) {
        commit(r,b);
        if (!b->run) r->cycle=r->sam=0;
        announce(r);
    }
    if (b->run && !b->cue) for (int i=1;i<5;i++) if (r->ready&~b->players&bit(i)) {
        room_cue(r,CUE_JOIN,i,0,NULL);
        break;
    }
}

int room_tx(Room *r,uint32_t now,uint32_t *ip,uint8_t *p)
{
    BandPlan *b=&r->plan;
    int host=b->role==BAND_HOST;
    if (!b->role) return 0;
    if (host && r->revoke) {
        unsigned i=1;
        while (!(r->revoke&bit(i))) ++i;
        r->revoke&=~bit(i);
        *ip=r->revoked_ip[i];
        p[0]='T'; p[1]='L'; p[2]=0x13; p[3]=0;
        put(p+EPOCH,r->epoch);put(p+NONCE,r->revoked_nonce[i]);put(p+SERIAL,++r->sequence);
        p[BYE_SIZE-1]=check(p,BYE_SIZE-1);
        return BYE_SIZE;
    }
    /* Probe more often while acquiring lock. Keep the playing lease unchanged. */
    if (!r->send && now-r->last_tx>=r->hz/(!host && !r->locked ? 24:12)) {
        if (host) announce(r); else r->send=1;
    }
    if (!r->send) return 0;
    unsigned i=0;
    while (!(r->send&bit(i))) ++i;
    r->send&=~bit(i);
    r->last_tx=now;
    *ip=host ? r->address[i] : 0;
    p[0]='T'; p[1]='L'; p[2]=0x13; p[3]=b->role;
    put(p+EPOCH,r->epoch); put(p+NONCE,host ? r->peer_nonce[i] : r->nonce);
    put(p+SERIAL,++r->sequence); put(p+SENT,now); put(p+REV,r->revision);
    if (host) {
        /* RX can be one DMA half ahead of a published UI snapshot. */
        if ((int32_t)(now-r->seen[i])<0) put(p+SENT,r->seen[i]);
        put(p+ECHO,r->echo[i]); put(p+RECEIVED,r->seen[i]); put(p+RATE,r->hz);
        put(p+RUN,b->run); put(p+CYCLE,r->cycle); put(p+SAM,r->sam); put(p+AT,b->at);
        put(p+APPLIED,r->applied);
        p[SEAT]=(uint8_t)i; p[MEMBERS]=(uint8_t)r->members; p[READY]=(uint8_t)r->ready;
        p[PLAYERS]=b->players; p[NEXT_PLAYERS]=b->next_players; p[ACTIVE]=b->active;
        p[CUE]=b->cue; p[TARGET]=b->target; p[SECTION]=b->section;
        memcpy(p+VOICES,b->voices,5);
        encode(p+SCORE,&b->score); encode(p+NEXT,b->cue ? &b->next : &b->score);
    } else {
        p[WANT]=(uint8_t)(r->want && r->locked); p[VOICE]=r->voice; p[HIT]=r->hit;
        p[REQUEST]=r->request; p[DEST]=r->target;
    }
    int n=host ? DOWN_SIZE : UP_SIZE;
    p[n-1]=check(p,n-1);
    return n;
}

static int upstream(Room *r,uint32_t ip,const uint8_t *p,uint32_t now)
{
    uint32_t epoch=get(p+EPOCH),nonce=get(p+NONCE),seq=get(p+SERIAL);
    if (!ip || !nonce || (epoch && epoch!=r->epoch) || p[WANT]>1 || p[HIT]>1 ||
        p[VOICE]>=T_VOICES || p[REQUEST]>CUE_SWAP || p[DEST]>=5) return 0;
    int i=0;
    for (int j=1;j<5;j++) {
        /* Even a delayed initial hello (epoch zero) must not resurrect
           a revoked connection or occupy the replacement's slot. */
        if (ip==r->revoked_ip[j] && nonce==r->revoked_nonce[j]) return 0;
        if (r->address[j]==ip) {
            if (r->peer_nonce[j]!=nonce || (int32_t)(seq-r->serial[j])<=0) return 0;
            i=j;
            break;
        }
        if (!i && !r->address[j]) i=j;
    }
    if (!i) return 0;
    unsigned mask=bit(i);
    if (!r->address[i]) {
        if (epoch) return 0;
        r->address[i]=ip; r->peer_nonce[i]=nonce;
        r->pending|=mask;
        r->send|=mask;
    }
    r->seen[i]=now; r->echo[i]=get(p+SENT); r->serial[i]=seq;
    /* In Lobby, answer probes on the next service instead of waiting for
       an unrelated heartbeat. Each guest keeps its own bit in the send set. */
    if (!r->plan.run) r->send|=mask;
    if (epoch && (r->members&mask)) {
        BandPlan *b=&r->plan;
        b->voices[i]=p[VOICE];
        b->active=(uint8_t)((b->active&~mask)|(p[HIT] ? mask : 0));
        if (p[WANT]) r->ready|=mask;
        else if (!(b->next_players&mask)) r->ready&=~mask;
        r->now=now;
        if (p[REQUEST] && (b->players&mask) && get(p+REV)==r->revision)
            room_cue(r,p[REQUEST],p[DEST],0,NULL);
    }
    return 1;
}

/* Difference first, then scale: absolute timestamps have arbitrary origins
   and may wrap independently. The four timestamps remove host queue time.
   Prefer short paths; age the minimum so a changed network can recover. */
static int clock_sample(Room *r,const uint8_t *p,uint32_t now)
{
    uint32_t sent=get(p+SENT),echo=get(p+ECHO),hz=get(p+RATE),wait=sent-get(p+RECEIVED);
    if (hz<32000 || hz>192000 || wait>2*hz || now-echo>2*r->hz) return 0;
    float scale=r->rate/(float)hz;
    if (get(p+CYCLE)) {
        int32_t age=(int32_t)(sent-get(p+SAM));
        if (age < -(int32_t)hz || age>(int32_t)(hz*50)) return 0;
    }
    uint32_t span=sent-r->host_time;
    if (!r->samples || echo!=r->probe) {
        int32_t dt=(int32_t)(now-echo)-(int32_t)(wait*scale);
        uint32_t delay=dt>0 ? (uint32_t)dt/2 : 0;
        r->probe=echo;
        int good=!r->samples || span>2*hz || delay<=r->best+r->hz/500;
        if (good) {
            uint32_t estimate=now-delay;
            if (r->samples && span<=2*hz && delay>=r->best) {
                uint32_t prior=r->local_time+(uint32_t)(span*scale);
                estimate=prior+(int32_t)(estimate-prior)/4;
            } else r->best=delay;
            r->host_time=sent; r->local_time=estimate;
        } else r->best+=r->hz/2000;
        /* A delayed but fresh echo proves connectivity without replacing
           our best timestamp. Don't require three near-record minima on RF. */
        if (r->samples<3 && (good || delay<=r->hz/25)) {
            if (++r->samples==3) {r->locked=1;if (r->want) r->send=1;}
        }
    }
    if (get(p+CYCLE)) {
        if (sent-r->host_time>2*hz) return 0;
        r->sam=r->local_time+(int32_t)((int32_t)(get(p+SAM)-r->host_time)*scale);
    }
    return 1;
}

static int downstream(Room *r,uint32_t ip,const uint8_t *p,uint32_t now)
{
    uint32_t epoch=get(p+EPOCH),seq=get(p+SERIAL),cycle=get(p+CYCLE);
    BandPlan b={.role=BAND_GUEST,.seat=p[SEAT],.run=get(p+RUN),.players=p[PLAYERS],
        .next_players=p[NEXT_PLAYERS],.active=p[ACTIVE],.cue=p[CUE],.at=get(p+AT),
        .target=p[TARGET],.section=p[SECTION]};
    unsigned members=p[MEMBERS],ready=p[READY];
    if (!epoch || get(p+NONCE)!=r->nonce || (r->epoch && (epoch!=r->epoch ||
        ip!=r->address[0] || b.seat!=r->plan.seat || (int32_t)(seq-r->serial[0])<=0)) ||
        !b.seat || b.seat>=5 || members>31 || !(ready&1) || (ready&~members) ||
        (b.players&~ready) || (b.next_players&~ready) || (b.active&~members) ||
        !!b.run!=!!cycle || !!b.run!=(b.players&1) || b.cue>CUE_JOIN || b.target>=5 || b.section>=4 ||
        (b.cue ? (!cycle || b.at<=cycle || b.at-cycle>2) : b.at!=0) ||
        (b.cue==CUE_JOIN && (b.players&bit(b.target))) ||
        b.next_players!=(b.cue==CUE_JOIN ? b.players|bit(b.target) : b.players) ||
        !decode(&b.score,p+SCORE) || !decode(&b.next,p+NEXT) ||
        (b.run && (!assigned(&b.score,b.players) || !assigned(&b.next,b.next_players)))) return 0;
    for (int i=0;i<5;i++) if (p[VOICES+i]>=T_VOICES) return 0;
    if (!clock_sample(r,p,now)) return 0;
    r->seen[0]=now; r->serial[0]=seq; r->address[0]=ip;
    r->peer_nonce[0]=r->epoch=epoch;
    if (r->members&~members&bit(b.seat)) {disconnect(r);return 1;}
    r->members=members; r->ready=ready;
    if (members&bit(b.seat)) r->lost=0;
    memcpy(b.voices,p+VOICES,5);
    BandPlan *old=&r->plan;
    if (!(b.next_players&bit(b.seat))) b.run=0; /* listening, not performing */
    /* A delayed host response must not extend an expired delegation. Use
       the guest's own echoed timestamp, never the arrival time. */
    if (b.run) {
        b.leased=1;
        b.lease=r->probe+3*r->hz/4;
        if ((int32_t)(now-b.lease)>=0 || (old->leased && old->run==b.run &&
            (int32_t)(now-old->lease)>=0)) {disconnect(r);return 1;}
    }
    /* A guest can finish just before the host's final in-flight snapshot.
       Conversely, keep END armed if the host stops just before our sam. */
    if (b.run && b.run==r->generation) return 1;
    if (!b.run && old->run && old->cue==CUE_END && r->local_cycle<old->at) {
        uint32_t end=r->sam+(old->at-r->cycle)*period(r,&old->score);
        if ((int32_t)(now-end)<(int32_t)(r->hz/8)) return 1;
    }
    r->cycle=cycle;
    uint32_t revision=get(p+REV),applied=get(p+APPLIED);
    if (b.run && old->run==b.run) {
        if (old->cue && old->at<=cycle && old->at>r->local_cycle) {
            /* Host first. Keep the known edge armed, even if REV now names
               the following cue. Only removals and the lease take effect now. */
            int solo=old->cue==CUE_SOLO;
            old->active=b.active;
            memcpy(old->voices,b.voices,5);
            for (int i=1;i<5;i++) if (old->next_players&~b.players&bit(i)) drop_player(old,i);
            /* The soloist may have left just after the host applied SOLO. */
            if (solo && !old->cue && applied==r->revision) r->applied=applied;
            if (applied!=(persistent(old->cue) ? r->revision:r->applied)) {
                disconnect(r);return 1;
            }
            old->lease=b.lease;
            return 1;
        }
        /* Guest first. Project an already executed cue onto this heartbeat
           without replaying it. Never infer a missed section from score bytes. */
        if (persistent(b.cue) && b.at<=r->local_cycle) applied=revision;
        if (applied!=r->applied) {disconnect(r);return 1;}
    }
    r->applied=applied;
    if (r->revision!=revision) r->request=0;
    r->revision=revision;
    if (old->run!=b.run) {
        r->local_cycle=r->corrected=0;
        if (b.run) {
            int joining=!(b.players&bit(b.seat));
            b.cycle=joining ? b.at : 1;
            b.start=r->sam+(b.cycle-cycle)*period(r,&b.score);
            if (!r->want || cycle>b.cycle || (int32_t)(b.start-now)<=0) {
                disconnect(r); /* missed the offer; never launch mid-cycle */
                return 1;
            }
        }
    } else {
        b.start=old->start; b.cycle=old->cycle; b.trim=old->trim; b.correction=old->correction;
    }
    if (b.cue && b.at<=r->local_cycle) commit(r,&b);
    *old=b;
    return 1;
}

int room_rx(Room *r,uint32_t ip,const uint8_t *p,unsigned n,uint32_t now)
{
    int host=r->plan.role==BAND_HOST;
    if (r->plan.role==BAND_GUEST && p && n==BYE_SIZE && p[0]=='T' && p[1]=='L' &&
        p[2]==0x13 && p[3]==0 && r->epoch && get(p+EPOCH)==r->epoch &&
        get(p+NONCE)==r->nonce && ip==r->address[0] && (int32_t)(get(p+SERIAL)-r->serial[0])>0 &&
        p[n-1]==check(p,n-1)) {disconnect(r);return 1;}
    if (!r->plan.role || !p || n!=(host ? UP_SIZE : DOWN_SIZE) || p[0]!='T' ||
        p[1]!='L' || p[2]!=0x13 || p[3]!=(host ? BAND_GUEST : BAND_HOST) ||
        p[n-1]!=check(p,n-1)) return 0;
    return host ? upstream(r,ip,p,now) : downstream(r,ip,p,now);
}
