#include "exchange.h"
#include "catalog.h"
#include <string.h>

/* TP1: direction | origin, room epoch, link guest nonce, link serial,
   whole phrase CRC, exact length, fragment index, link seat | audience.
   CRC-32 also covers each datagram before it can affect replay state. */
enum { DOWN=128, HEADER=24, OVERHEAD=HEADER+4, CHUNK=BAND_MTU-OVERHEAD };

static unsigned word(const uint8_t *p) {return p[0]+256u*p[1];}
static uint32_t get(const uint8_t *p) {return word(p)|((uint32_t)word(p+2)<<16);}
static void put(uint8_t *p,uint32_t v)
{
    p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); p[2]=(uint8_t)(v>>16); p[3]=(uint8_t)(v>>24);
}
/* Four call sites; share one bitwise loop on the small flash target. */
#ifdef __GNUC__
__attribute__((noinline))
#endif
static uint32_t crc(const uint8_t *p,unsigned n)
{
    uint32_t v=~0u;
    while (n--) {
        v^=*p++;
        for (int j=0;j<8;j++) v=(v>>1)^((0u-(v&1))&0xedb88320u);
    }
    return ~v;
}

static int valid(const BandPhrase *s)
{
    const TalaTake *t=&s->take;
    if (s->pattern>=T_PATTERNS || s->sa<36 || s->sa>59 || s->voice>=T_VOICES ||
        s->tuning < -100 || s->tuning>100 || !t->n || t->n>T_LIVE_MAX ||
        t->bends>T_CURVE_MAX || t->voice>T_VOICES) return 0;
    int period=24*tala_scores[s->pattern].grid.counts;
    for (int i=0;i<t->n;i++) {
        const TalaEvent *e=t->events+i;
        if (e->at>=period || !e->len || e->len>period || e->pitch>127 ||
            !e->vel || e->vel>127 || e->voice>=T_VOICES) return 0;
    }
    int last=-1;
    for (int i=0;i<t->bends;i++) {
        const TalaBend *b=t->curve+i;
        if (b->at<=last || b->at>=period || b->cents < -200 || b->cents>900) return 0;
        last=b->at;
    }
    return 1;
}

static unsigned encode(uint8_t *p,const BandPhrase *s)
{
    const TalaTake *t=&s->take;
    p[0]=s->pattern; p[1]=s->sa; p[2]=s->voice; p[3]=(uint8_t)(s->tuning+100);
    p[4]=t->n; p[5]=t->bends; p[6]=t->voice;
    uint8_t *q=p+7;
    for (int i=0;i<t->n;i++,q+=7) {
        const TalaEvent *e=t->events+i;
        put(q,e->at|((uint32_t)e->len<<16));
        q[4]=e->pitch; q[5]=e->vel; q[6]=e->voice;
    }
    for (int i=0;i<t->bends;i++,q+=4)
        put(q,t->curve[i].at|((uint32_t)(t->curve[i].cents+200)<<16));
    return (unsigned)(q-p);
}

static int decode(BandPhrase *s,const uint8_t *p,unsigned n)
{
    if (p[4]>T_LIVE_MAX || p[5]>T_CURVE_MAX || n!=7+7u*p[4]+4u*p[5]) return 0;
    memset(s,0,sizeof *s);
    s->pattern=p[0]; s->sa=p[1]; s->voice=p[2]; s->tuning=(int8_t)(p[3]-100);
    TalaTake *t=&s->take;
    t->n=p[4]; t->bends=p[5]; t->voice=p[6]; p+=7;
    for (int i=0;i<t->n;i++,p+=7)
        t->events[i]=(TalaEvent){word(p),word(p+2),p[4],p[5],p[6]};
    for (int i=0;i<t->bends;i++,p+=4)
        t->curve[i]=(TalaBend){word(p),(int)word(p+2)-200};
    return valid(s);
}

void exchange_reset(Exchange *x) {memset(x,0,sizeof *x);}

static unsigned bit(unsigned i) {return 1u<<i;}
static int connected(Exchange *x,const Room *r)
{
    unsigned me=r->plan.seat;
    if (x->epoch!=r->epoch || x->nonce!=r->nonce) {
        exchange_reset(x);
        x->epoch=r->epoch; x->nonce=r->nonce;
    }
    return r->epoch && r->nonce && r->peer_nonce[0]==r->epoch &&
        me<BAND_SEATS && r->members<bit(BAND_SEATS) && (r->members&1) &&
        (r->members&bit(me)) && (me ? r->plan.role==BAND_GUEST :
        r->plan.role==BAND_HOST && r->nonce==r->epoch);
}

static int same(const ExchangeLane *a,const Room *r,unsigned i)
{
    return (r->members&bit(i)) && a->nonce[i]==r->peer_nonce[i] && a->nonce[i] &&
           a->address[i]==r->address[i] && (!i || a->address[i]);
}

/* Freeze identities at the first fragment, before a seat can be reused. */
static void snapshot(ExchangeLane *a,const Room *r,unsigned audience)
{
    memcpy(a->address,r->address,sizeof a->address);
    for (unsigned i=0;i<BAND_SEATS;i++)
        a->nonce[i]=(r->members&bit(i)) ? r->peer_nonce[i] : 0;
    a->audience=audience;
    a->received=a->send=a->part=a->pass=0;
}

static void queue(Exchange *x,ExchangeLane *a,unsigned mask)
{
    if (!++x->sequence) ++x->sequence;
    a->serial=x->sequence;
    a->send=mask;
}

int exchange_share(Exchange *x,const Room *r,const BandPhrase *song)
{
    if (!connected(x,r) || !song || !valid(song)) return 0;
    unsigned me=r->plan.seat;
    ExchangeLane *a=x->lane+me;
    snapshot(a,r,r->members);
    unsigned mask=0;
    for (unsigned i=0;i<BAND_SEATS;i++) if (i!=me && same(a,r,i)) mask|=bit(i);
    if (!mask) return 0;
    a->size=encode(a->bytes,song);
    a->sum=crc(a->bytes,a->size);
    queue(x,a,me ? 1 : mask);
    return 1;
}

int exchange_rx(Exchange *x,const Room *r,uint32_t ip,const uint8_t *p,unsigned n)
{
    if (!p || n<=OVERHEAD || n>BAND_MTU || p[0]!='T' || p[1]!='P' || p[2]!=1 ||
        !connected(x,r) || get(p+4)!=r->epoch) return 0;
    unsigned me=r->plan.seat,src=p[3]^(me ? DOWN : 0),peer=me ? 0 : src;
    unsigned size=word(p+20),part=p[22],off=part*CHUNK,group=p[23]&31;
    uint32_t seq=get(p+12),sum=get(p+16);
    if (src>=BAND_SEATS || src==me || !(r->members&bit(src)) || (p[23]>>5)!=(me|peer) ||
        !(group&bit(me)) || !(group&bit(src)) || ip!=r->address[peer] || (!me && !ip) ||
        !get(p+8) || get(p+8)!=(me ? r->nonce : r->peer_nonce[peer]) || !seq ||
        size<14 || size>sizeof x->lane[0].bytes || off>=size ||
        n!=OVERHEAD+(size-off<CHUNK ? size-off : CHUNK) || crc(p,n-4)!=get(p+n-4)) return 0;

    ExchangeLane *a=x->lane+src;
    int current=same(a,r,peer);
    if (!current || a->receipt!=seq) {
        if (current && (int32_t)(seq-a->receipt)<=0) return 0;
        snapshot(a,r,group);
        a->receipt=seq; a->size=size; a->sum=sum;
    }
    if (a->size!=size || a->sum!=sum || a->audience!=group || (a->received&bit(part))) return 0;
    memcpy(a->bytes+off,p+HEADER,n-OVERHEAD);
    a->received|=bit(part);
    if (a->received!=bit((size+CHUNK-1)/CHUNK)-1) return 1;
    if (crc(a->bytes,size)!=sum || !decode(&x->scratch,a->bytes,size)) return 0;
    x->inbox=x->scratch;
    if (!me) queue(x,a,group&r->members&~(1u|bit(src)));
    return 2;
}

int exchange_tx(Exchange *x,const Room *r,uint32_t now,uint32_t *ip,uint8_t *p)
{
    (void)now; /* paced by app_frame; never catch up in bursts */
    if (!connected(x,r)) return 0;
    unsigned me=r->plan.seat;
    for (unsigned k=0;k<BAND_SEATS;k++) {
        unsigned src=x->next;
        x->next=(src+1)%BAND_SEATS;
        ExchangeLane *a=x->lane+src;
        if (!a->send) continue;
        if (!me && !same(a,r,src)) {a->send=0;continue;}
        unsigned i=0;
        for (;i<BAND_SEATS;i++) if (a->send&bit(i)) {
            if (same(a,r,i)) break;
            a->send&=~bit(i);
            a->pass=a->part=0;
        }
        if (i==BAND_SEATS) continue;
        unsigned parts=(a->size+CHUNK-1)/CHUNK;
        unsigned part=(a->part+a->pass)%parts,off=part*CHUNK;
        unsigned len=a->size-off<CHUNK ? a->size-off : CHUNK;
        *ip=me ? 0 : a->address[i];
        p[0]='T'; p[1]='P'; p[2]=1; p[3]=(uint8_t)(src|(me ? 0 : DOWN));
        put(p+4,r->epoch); put(p+8,me ? r->nonce : a->nonce[i]);
        put(p+12,a->serial); put(p+16,a->sum);
        p[20]=(uint8_t)a->size; p[21]=(uint8_t)(a->size>>8);
        p[22]=(uint8_t)part; p[23]=(uint8_t)(a->audience|((me|i)<<5));
        memcpy(p+HEADER,a->bytes+off,len);
        put(p+HEADER+len,crc(p,HEADER+len));
        if (++a->part==parts) {
            a->part=0;
            if (++a->pass==3) {a->send&=~bit(i); a->pass=0;}
        }
        return (int)(len+OVERHEAD);
    }
    return 0;
}
