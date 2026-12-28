/* Build separate objects for this file, src/exchange.c, room.c and catalog.c.
   zig cc -std=c99 -O1 -Wall -Wextra -Werror -pedantic -Isrc
          -fsanitize=undefined -fno-sanitize-recover=all; exit = failing line. */
#include "exchange.h"
#include "catalog.h"
#include <string.h>

#define CHECK(c) do { if (!(c)) return __LINE__; } while (0)
static Exchange x[BAND_SEATS];
static Room r[BAND_SEATS];
static uint32_t now=0xfffff000u;
static unsigned send(unsigned i,uint32_t *ip,uint8_t *p)
{
    now+=768;
    return (unsigned)exchange_tx(x+i,r+i,now,ip,p);
}
static int equal(const BandPhrase *a,const BandPhrase *b)
{
    const TalaTake *t=&a->take,*u=&b->take;
    if (a->sa!=b->sa || a->pattern!=b->pattern || a->voice!=b->voice || a->tuning!=b->tuning ||
        t->voice!=u->voice || t->bends!=u->bends || t->n!=u->n) return 0;
    for (int i=0;i<t->n;i++) {
        const TalaEvent *e=t->events+i,*f=u->events+i;
        if (e->at!=f->at || e->len!=f->len || e->pitch!=f->pitch ||
            e->vel!=f->vel || e->voice!=f->voice) return 0;
    }
    for (int i=0;i<t->bends;i++) if (t->curve[i].at!=u->curve[i].at ||
        t->curve[i].cents!=u->curve[i].cents) return 0;
    return 1;
}

/* Recompute both checksums to exercise semantic checks on a single fragment. */
static void seal(uint8_t *dst,const uint8_t *p,unsigned n)
{
    uint32_t c=UINT32_MAX;
    for (unsigned i=0;i<n;i++) {
        c^=p[i];
        for (int j=0;j<8;j++) c=c&1 ? (c>>1)^0xedb88320u : c>>1;
    }
    for (int i=0;i<4;i++) dst[i]=(uint8_t)(~c>>(8*i));
}

int main(void)
{
    const BandScore score={90,1,48,3,-12,BAND_TRADE,1,1,0,0};
    uint8_t p[BAND_MTU],first[BAND_MTU];
    uint32_t ip;
    unsigned n;
    BandPhrase s={.pattern=1,.sa=59,.voice=T_VOICES-1,.tuning=-100};
    s.take.voice=T_VOICES;
    s.take.n=T_LIVE_MAX; s.take.bends=T_CURVE_MAX;
    for (int i=0;i<T_LIVE_MAX;i++)
        s.take.events[i]=(TalaEvent){383-i,384-i,i,127-i,i%T_VOICES};
    for (int i=0;i<T_CURVE_MAX;i++) s.take.curve[i]=(TalaBend){4*i,i%2 ? 900 : -200};

    room_init(r,BAND_HOST,77,48000,1,&score);
    for (unsigned i=1;i<BAND_SEATS;i++) {
        room_init(r+i,BAND_GUEST,99+i,48000,1,NULL);
        n=(unsigned)room_tx(r+i,now,&ip,p);
        CHECK(n && room_rx(r,i,p,n,now));
    }
    CHECK(!exchange_share(x,r,&s));
    for (int i=1;i<4;i++) CHECK(room_confirm(r,i));
    for (int i=1;i<=4;i++) {
        n=(unsigned)room_tx(r,now,&ip,p);
        CHECK(n && ip==(unsigned)i && room_rx(r+i,0,p,n,now));
    }
    CHECK(!exchange_share(x+4,r+4,&s));
    for (int i=0;i<5;i++) CHECK(!send(i,&ip,p));
    CHECK(exchange_share(x+1,r+1,&s));
    n=send(1,&ip,first);
    CHECK(n==BAND_MTU && ip==0);
    for (unsigned j=0;j<n;j++) {
        first[j]^=1;
        CHECK(!exchange_rx(x,r,1,first,n));
        first[j]^=1;
        CHECK(!exchange_rx(x,r,1,first,j));
    }
    CHECK(!exchange_rx(x,r,1,first,n+1) && !exchange_rx(x,r,2,first,n));
    CHECK(!exchange_rx(x+2,r+2,0,first,n));
    CHECK(exchange_rx(x,r,1,first,n)==1 && !exchange_rx(x,r,1,first,n));
    CHECK(!send(0,&ip,p) && !x->inbox.take.n);
    CHECK(room_confirm(r,4)); /* late confirmation cannot expand the audience */
    int done=0;
    for (int j=1;(n=send(1,&ip,p));j++) {
        CHECK(j<16 && n<=BAND_MTU && !ip);
        if (j%5==1) continue; /* same loss position each pass */
        int result=exchange_rx(x,r,1,p,n);
        if (result==2) ++done;
        CHECK(!exchange_rx(x,r,1,p,n));
        if (!done) CHECK(!x->inbox.take.n && !send(0,&ip,p));
    }
    CHECK(done==1 && equal(&s,&x->inbox) && !exchange_rx(x,r,1,first,BAND_MTU));
    unsigned delivered=0;
    for (int j=0;(n=send(0,&ip,p));j++) {
        CHECK(j<31 && (ip==2 || ip==3) && n<=BAND_MTU);
        if (!(j%3)) continue;
        CHECK(!exchange_rx(x+ip,r+ip,1,p,n));
        if (exchange_rx(x+ip,r+ip,0,p,n)==2) {
            CHECK(!(delivered&(1u<<ip)) && equal(&s,&x[ip].inbox));
            delivered|=1u<<ip;
        }
        CHECK(!exchange_rx(x+ip,r+ip,0,p,n) && !send(ip,&ip,first));
    }
    CHECK(delivered==12);

    /* Host share; cancel recycled IP, nonce and removed seat while queued. */
    s.take.n=1; s.take.bends=2; s.tuning=100;
    CHECK(exchange_share(x,r,&s));
    ++r->peer_nonce[2]; ++r->address[3]; CHECK(room_remove(r,4));
    n=send(0,&ip,p);
    CHECK(n && ip==1 && exchange_rx(x+1,r+1,0,p,n)==2 && equal(&s,&x[1].inbox));
    CHECK(!exchange_rx(x+2,r+2,0,p,n));
    for (int j=0;(n=send(0,&ip,p));j++) CHECK(j<3 && ip==1 && !exchange_rx(x+1,r+1,0,p,n));

    /* Invalid single-fragment takes with valid checksums leave inbox intact. */
    static const uint8_t bad[][2]={{0,T_PATTERNS},{1,60},{2,T_VOICES},{3,201},
        {4,97},{5,97},{6,T_VOICES+1},{7,128},{9,129},{11,128},{12,0},{12,128},
        {13,T_VOICES},{17,5},{18,0},{20,77},{21,5}};
    for (unsigned i=0;i<sizeof bad/sizeof bad[0];i++) {
        CHECK(exchange_share(x+1,r+1,&s));
        n=send(1,&ip,p);
        CHECK(n==50);
        p[24+bad[i][0]]=bad[i][1];
        seal(p+16,p+24,n-28); seal(p+n-4,p,n-4);
        CHECK(!exchange_rx(x,r,1,p,n) && x->inbox.take.n==T_LIVE_MAX);
    }
    CHECK(!send(0,&ip,p));
    CHECK(exchange_share(x+1,r+1,&s));
    n=send(1,&ip,p);
    r->members&=~2u;
    CHECK(!exchange_rx(x,r,1,p,n));
    r->members|=2;
    ++r->peer_nonce[1]; CHECK(!exchange_rx(x,r,1,p,n)); --r->peer_nonce[1];
    CHECK(exchange_rx(x,r,1,p,n)==2 && equal(&s,&x->inbox));
    ++r->peer_nonce[1]; CHECK(!send(0,&ip,first));
    ++r->epoch; r->nonce=r->peer_nonce[0]=r->epoch; --r->peer_nonce[1];
    CHECK(!exchange_rx(x,r,1,p,n) && !send(0,&ip,p));
    s.take.events[0].len=0; CHECK(!exchange_share(x,r,&s));
    s.take.n=0; CHECK(!exchange_share(x,r,&s));
    r->plan.seat=BAND_NONE; CHECK(!exchange_share(x,r,&x[1].inbox));
    exchange_reset(x+1); CHECK(!send(1,&ip,p) && !x[1].inbox.take.n);
    return 0;
}
