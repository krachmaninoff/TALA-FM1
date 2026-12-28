/* zig cc -std=c99 -O1 -g0 -Wall -Wextra -Werror -pedantic -fsanitize=undefined
   -fno-sanitize-recover=all -Isrc tests/room.c src/room.c src/catalog.c -o build/<unique>.exe
   Print the failing line and return a nonzero status even on 8-bit exit codes. */
#include "room.h"
#include "catalog.h"
#include <stdio.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"room.c:%d: %s\n",__LINE__,#x); return 1; } } while (0)
static Room node[5];
static BandPlaying audio[5];
static const BandScore rupak={90,0,48,3,-12,BAND_TRADE,1,1,0,0};
static unsigned ms,packets,drops,blocked;
static struct {
    unsigned due,from,to,n;
    uint8_t bytes[BAND_MTU];
} queue[32];

/* Host crosses UINT32_MAX during the count-in. Guest 1's crystal runs
   about 90 ppm fast, and guest 2's clock origin is half a wrap away. */
static uint32_t clock_at(unsigned i,unsigned t)
{
    if (!i) return (uint32_t)(t*750u/17u)-145000u;
    return (t*(i==1 ? 44104u : 44100u))/1000u+i*0x40000000u;
}
static int near(uint32_t a,uint32_t b)
{
    return a-b+440u<=880u;
}
static int service(unsigned end)
{
    while (ms<end) {
        for (unsigned j=0;j<32;j++) if (queue[j].due==ms+1) {
            unsigned to=queue[j].to,ip=queue[j].from,n=queue[j].n;
            uint8_t *p=queue[j].bytes;
            queue[j].due=0;
            if (blocked==ip+1 || blocked==to+1) continue;
            uint32_t now=clock_at(to,ms);
            if (room_rx(&node[to],ip,p,n,now)) {
                CHECK(!room_rx(&node[to],ip,p,n,now));
                CHECK(!room_rx(&node[to],ip,p,n-1,now));
            }
        }
        for (unsigned i=0;i<5;i++) {
            uint32_t now=clock_at(i,ms),ip;
            room_poll(&node[i],now,&audio[i],(int)i,i==2);
            for (int k=0;;k++) {
                uint8_t p[BAND_MTU];
                int n=room_tx(&node[i],now,&ip,p);
                if (!n) break;
                CHECK(k<4 && n>0 && n<=BAND_MTU && ip<5 && (!i!=!ip));
                if (++packets%9==0) {++drops;continue;}
                unsigned j=0;
                while (j<32 && queue[j].due) ++j;
                CHECK(j<32);
                queue[j].from=i; queue[j].to=ip; queue[j].n=(unsigned)n;
                /* 3..7 ms, with a delayed packet that can be overtaken. */
                queue[j].due=ms+1+(packets%23==0 ? 105 : 3+packets%5);
                memcpy(queue[j].bytes,p,(unsigned)n);
            }
        }
        ++ms;
    }
    return 0;
}

static void sam(unsigned count,unsigned cycle,unsigned t)
{
    for (unsigned i=0;i<count;i++) {
        audio[i].cycle=cycle;
        audio[i].cue=node[i].plan.at==cycle ? node[i].plan.cue:CUE_NONE;
        audio[i].run=node[i].plan.run;
        audio[i].sam=clock_at(i,t);
    }
}

static int grids(void)
{
    static const unsigned tempos[]={20,73,120,180,300};
    for (unsigned i=0;i<T_PATTERNS;i++) for (unsigned t=0;t<5;t++) {
        BandScore score=rupak;
        score.pattern=(uint8_t)i; score.bpm=(uint16_t)tempos[t];
        Room r;
        room_init(&r,BAND_HOST,1,24000000,544,&score);
        r.members=r.ready=3;
        CHECK(room_play(&r,0xffff0000u));
        BandPlaying a={.cycle=51,.run=r.plan.run,.sam=0xffff0000u};
        uint32_t boundary=a.sam+45000000u*tala_scores[i].grid.counts/(17u*score.bpm);
        for (unsigned late=0;late<=1;late++) {
            Room h=r;
            room_poll(&h,boundary-(late ? 100 : 25000),&a,0,0);
            CHECK(room_cue(&h,CUE_FILL,0,0,NULL) && h.plan.at==52+late);
        }
    }
    return 0;
}

/* Deliver one fresh heartbeat pair, independent of the simulator's queue. */
static int heartbeat(Room *h,Room *g,unsigned t)
{
    uint8_t bytes[BAND_MTU];
    uint32_t ip,seat=g->plan.seat;
    if (seat>=5) return 0;
    g->send=1;
    int n=room_tx(g,clock_at(seat,t),&ip,bytes);
    if (!n || ip || !room_rx(h,seat,bytes,(unsigned)n,clock_at(0,t+1))) return 0;
    h->send=1u<<seat;
    n=room_tx(h,clock_at(0,t+1),&ip,bytes);
    return n && ip==seat && room_rx(g,0,bytes,(unsigned)n,clock_at(seat,t+2));
}

/* Same cue, either renderer crosses sam first. The clock echo and removals
   remain live even when the musical snapshot is on the other side of sam. */
static int skew(int cue,int host_first)
{
    Room h=node[0],g=node[1];
    BandScore next=rupak;
    next.bpm=120;next.tabla=2;
    CHECK(room_cue(&h,cue,1,2,cue==CUE_SET || cue==CUE_SECTION ? &next:NULL));
    CHECK(heartbeat(&h,&g,ms) && g.plan.cue==cue);
    uint32_t revision=g.revision,at=g.plan.at;
    BandPlaying host={.cycle=at,.run=h.plan.run,.sam=clock_at(0,ms+5)};
    BandPlaying guest={.cycle=at,.run=g.plan.run,.sam=clock_at(1,ms+5)};
    Room stalled=g;
    room_poll(&stalled,guest.sam,&guest,1,0);
    CHECK(stalled.lost && !stalled.plan.run);
    guest.cue=cue;
    if (host_first) room_poll(&h,host.sam,&host,0,0);
    else room_poll(&g,guest.sam,&guest,1,0);
    CHECK(room_remove(&h,2));
    uint8_t bye[BAND_MTU];uint32_t ip;
    CHECK(room_tx(&h,host.sam,&ip,bye)>0 && ip==2);
    if (host_first) CHECK(room_cue(&h,CUE_FILL,0,0,NULL)); /* REV already moved on */
    CHECK(heartbeat(&h,&g,ms+6) && !g.lost && g.plan.run==host.run);
    CHECK(g.plan.lease==clock_at(1,ms+6)+3*g.hz/4);
    CHECK(!((g.members|g.ready|g.plan.players|g.plan.next_players|g.plan.active)&4));
    CHECK(g.plan.score.tabla!=2 && g.plan.next.tabla!=2);
    if (host_first) {
        CHECK(g.plan.cue==cue && g.plan.at==at && g.revision==revision);
        room_poll(&g,guest.sam+256,&guest,1,0);
    } else {
        CHECK(!g.plan.cue && g.applied==revision);
        room_poll(&h,host.sam+256,&host,0,0);
    }
    CHECK(heartbeat(&h,&g,ms+12) && !g.lost && g.locked && g.applied==revision);
    CHECK(g.plan.cue==h.plan.cue && g.plan.score.bpm==h.plan.score.bpm);
    return 0;
}

static int missed(int cue)
{
    Room h=node[0],g=node[1],late=g;
    /* No change of score bytes: the section itself still matters. */
    CHECK(room_cue(&h,cue,0,2,&rupak));
    Room before=h;
    BandPlaying edge={.run=h.plan.run,.cycle=h.plan.at,.sam=clock_at(1,ms)};
    room_poll(&late,edge.sam,&edge,1,0);
    CHECK(heartbeat(&before,&late,ms) && late.lost && !late.plan.run);
    edge.sam=clock_at(0,ms);
    room_poll(&h,edge.sam,&edge,0,0);
    CHECK(room_cue(&h,CUE_FILL,0,0,NULL));
    CHECK(heartbeat(&h,&g,ms) && g.lost && !g.plan.run && !g.locked);
    /* A known, older boundary cannot excuse a later missed revision. */
    g=node[1];h=node[0];
    CHECK(room_cue(&h,CUE_FILL,0,0,NULL) && heartbeat(&h,&g,ms));
    room_poll(&h,edge.sam+128,&edge,0,0);
    CHECK(room_cue(&h,cue,0,2,&rupak));
    edge.cycle=h.plan.at;edge.sam+=256;
    room_poll(&h,edge.sam,&edge,0,0);
    CHECK(heartbeat(&h,&g,ms+8) && g.lost && !g.plan.run);
    return 0;
}

static int membership(void)
{
    Room h=node[0],g=node[1],fresh;
    uint8_t bytes[BAND_MTU];uint32_t ip,now=clock_at(0,ms);
    CHECK(heartbeat(&h,&g,ms));
    /* RX can be a few frames ahead of the published audio snapshot. */
    room_poll(&h,now,audio,0,0);
    room_poll(&g,clock_at(1,ms),audio+1,1,0);
    CHECK(room_peer(&h,1)==1 && room_peer(&g,0)==0);
    Room stale=h;
    CHECK(room_remove(&h,1) && room_peer(&h,1)<0);
    /* Replay both an old handshake and a later heartbeat without BYE. */
    room_init(&fresh,BAND_GUEST,g.nonce,g.hz,1,NULL);
    int n=room_tx(&fresh,0,&ip,bytes);
    CHECK(n && !room_rx(&h,1,bytes,(unsigned)n,now) && !h.pending);
    g.send=1;n=room_tx(&g,clock_at(1,ms+3),&ip,bytes);
    CHECK(n && !room_rx(&h,1,bytes,(unsigned)n,now) && !h.pending);
    room_init(&fresh,BAND_GUEST,g.nonce+1,g.hz,1,NULL);
    n=room_tx(&fresh,0,&ip,bytes);
    CHECK(n && room_rx(&h,1,bytes,(unsigned)n,now) && h.pending==2);
    CHECK(room_confirm(&h,1) && !(h.ready&2) && !(h.plan.players&2));
    n=room_tx(&h,now,&ip,bytes);
    CHECK(n && ip==1 && !room_rx(&fresh,0,bytes,(unsigned)n,0));
    CHECK(room_rx(&g,0,bytes,(unsigned)n,clock_at(1,ms+4)) && g.lost);

    /* A fresh snapshot listing us only as pending revokes consent too. */
    g=node[1];
    stale.members&=~2u;stale.ready&=~2u;stale.pending|=2;
    stale.plan.players&=~2u;stale.plan.next_players&=~2u;
    stale.send=2;n=room_tx(&stale,clock_at(0,ms+3),&ip,bytes);
    CHECK(n && room_rx(&g,0,bytes,(unsigned)n,clock_at(1,ms+5)));
    CHECK(g.lost && !g.want && !g.plan.run && room_peer(&g,0)<0);

    /* A fresh echo after expiry cannot restart a run retired by audio. */
    h=node[0];g=node[1];
    CHECK(heartbeat(&h,&g,ms+800) && g.lost && !g.plan.run);

    /* If the soloist leaves just after sam, drop the target, not the room. */
    h=node[0];g=node[1];
    CHECK(room_cue(&h,CUE_SOLO,2,0,NULL) && heartbeat(&h,&g,ms));
    BandPlaying edge={.run=h.plan.run,.cycle=h.plan.at,.sam=now+128};
    room_poll(&h,edge.sam,&edge,0,0);
    CHECK(room_remove(&h,2) && room_tx(&h,edge.sam,&ip,bytes) && ip==2);
    CHECK(heartbeat(&h,&g,ms+5) && !g.lost && !g.plan.cue && !(g.plan.players&4));
    CHECK(g.applied==h.applied);
    return 0;
}

/* A listener with an armed JOIN already has a lease, not an active seat. */
static int scheduled(void)
{
    Room h=node[0],joining=node[4],other=node[1];
    uint32_t ip,now=clock_at(0,ms);
    uint8_t bytes[BAND_MTU];
    CHECK(joining.plan.leased && !(joining.plan.players&16) && joining.plan.start!=0);
    CHECK(room_remove(&h,4) && !h.plan.cue && !h.plan.at && !h.hold);
    CHECK(h.plan.players==15 && h.plan.next_players==15 && !(h.ready&16));
    int n=room_tx(&h,now,&ip,bytes);
    CHECK(n && ip==4 && heartbeat(&h,&other,ms));
    CHECK(!other.lost && !other.plan.cue && other.plan.next_players==15);
    Room drop=joining;
    CHECK(room_rx(&joining,0,bytes,(unsigned)n,clock_at(4,ms)) && joining.lost);
    CHECK((int32_t)(drop.plan.start-drop.plan.lease)>0);
    room_poll(&drop,drop.plan.lease,NULL,4,0);
    CHECK(drop.lost && !drop.plan.run && !drop.plan.cue);
    return 0;
}

/* Removing somebody else keeps the join armed across the host edge. */
static int join_edge(void)
{
    Room h=node[0],joining=node[4];
    uint32_t ip,now=clock_at(0,ms);
    uint8_t bytes[BAND_MTU];
    CHECK(room_remove(&h,2) && h.plan.cue==CUE_JOIN && h.plan.next_players==27);
    CHECK(room_tx(&h,now,&ip,bytes) && ip==2);
    BandPlaying a={.cycle=h.plan.at,.run=h.plan.run,.sam=now};
    room_poll(&h,now,&a,0,0);
    Room committed=h;
    CHECK(heartbeat(&h,&joining,ms) && !joining.lost && joining.plan.cue==CUE_JOIN);
    CHECK(joining.plan.next_players==27 && joining.plan.start==node[4].plan.start);
    a.sam=joining.plan.start;
    room_poll(&joining,clock_at(4,ms+3),&a,4,0);
    CHECK(!joining.plan.cue && joining.plan.players==27 && !joining.lost);
    /* Missing the entire offer must not cause a mid-cycle launch. */
    joining=node[4];joining.plan.run=joining.plan.leased=joining.plan.cue=0;
    joining.plan.at=0;joining.plan.next_players=joining.plan.players;
    CHECK(heartbeat(&committed,&joining,ms+5) && joining.lost && !joining.plan.run);
    return 0;
}

/* A stale client must never play through a host change it missed, and a
   handoff must cover a lost goodbye even when sample timestamps wrap. */
static int faults(const Room *host,const Room *client,unsigned time)
{
    Room h=*host,g=*client;
    uint32_t now=clock_at(0,time),guest=clock_at(1,time),ip;
    uint8_t bytes[BAND_MTU];
    h.plan.score.tabla=h.plan.score.drone=1;
    h.now=now;
    CHECK(room_remove(&h,1) && h.hold==PART_BOTH);
    CHECK(!h.plan.score.tabla && !h.plan.score.drone);
    int n=room_tx(&h,now,&ip,bytes);
    CHECK(n>0 && ip==1);
    Room drop=g;
    CHECK(room_rx(&g,0,bytes,(unsigned)n,guest));
    CHECK(g.lost && !g.plan.run && !room_rx(&g,0,bytes,(unsigned)n,guest));
    room_poll(&drop,guest+drop.hz*9/10,&audio[1],1,0);
    CHECK(drop.lost && !drop.plan.run);
    room_poll(&h,now+h.hz*9/10,&audio[0],0,0);
    CHECK(h.hold==PART_BOTH);
    room_poll(&h,now+h.hz,&audio[0],0,0);
    CHECK(!h.hold);
    BandScore next=rupak;next.bpm=120;next.tabla=1;
    CHECK(!room_cue(&h,CUE_SET,0,0,&next));
    /* No SET packet reached the guest, only the post-commit heartbeat. */
    h=*host;g=*client;next.tabla=0;
    CHECK(room_cue(&h,CUE_SET,0,0,&next));
    BandPlaying edge={.run=h.plan.run,.cycle=h.plan.at,.sam=now};
    room_poll(&h,now,&edge,0,0);
    CHECK(!h.plan.cue && h.plan.score.bpm==120);
    h.send=2;n=room_tx(&h,now,&ip,bytes);
    CHECK(ip==1 && room_rx(&g,0,bytes,(unsigned)n,guest+256));
    CHECK(g.lost && !g.plan.run);
    return 0;
}

/* A host with an older LCD snapshot replies to a guest whose DMA clock
   started independently. Duplicate PLAY during sync must not undo consent. */
static int lobby(void)
{
    Room h,g;uint8_t p[BAND_MTU];uint32_t ip;
    room_init(&h,BAND_HOST,72,24000000,544,&rupak);
    room_init(&g,BAND_GUEST,86,24000000,544,NULL);
    uint32_t guest=0xfffff000u,host=0x100000u;
    const unsigned delays[]={256,1536,1280,1024,512};
    for (unsigned i=0;i<5;i++,guest+=5120,host+=5120) {
        int n=room_tx(&g,guest,&ip,p);
        CHECK(n>0 && !ip && room_rx(&h,0xc0a80402u,p,n,host));
        if (!i) CHECK(room_confirm(&h,1));
        n=room_tx(&h,host-256,&ip,p);
        CHECK(n>0 && ip==0xc0a80402u && room_rx(&g,0,p,n,guest+delays[i]));
        if (!i) {
            CHECK(!g.locked && !room_play(&h,host));
            CHECK(room_play(&g,guest) && room_play(&g,guest) && g.want);
        }
        if (i==2) CHECK(g.locked && g.samples==3 && !(h.ready&2));
        CHECK(!g.lost && !h.lost);
    }
    CHECK(g.ready==3 && h.ready==3);
    Room outage=h;
    room_poll(&outage,h.seen[1]+h.hz*19/10,NULL,0,0);
    CHECK(outage.members==3 && !outage.lost);
    room_poll(&outage,h.seen[1]+h.hz*21/10,NULL,0,0);
    CHECK(outage.members==1 && outage.lost);
    CHECK(room_play(&h,host) && !room_play(&h,host));
    int n=room_tx(&h,host,&ip,p);
    CHECK(n>0 && room_rx(&g,0,p,n,guest+256) && g.plan.run==h.plan.run);
    CHECK(g.plan.players==3 && near(g.plan.start,guest+g.hz+128));
    return 0;
}

int main(void)
{
    int pairing=lobby();if (pairing) return pairing;
    int line=grids();
    if (line) return line;
    Room *h=node,*g=node+1,*late=node+4,extra;
    room_init(h,BAND_HOST,91,24000000,544,&rupak);
    for (int i=1;i<5;i++) room_init(node+i,BAND_GUEST,100u+i,44100,1,NULL);
    CHECK(!service(900));
    CHECK(h->members==1 && h->pending==30 && room_peer(h,1)<0);
    CHECK(!room_play(h,0) && !room_ready(g,1));
    uint8_t p[BAND_MTU];
    uint32_t ip;
    room_init(&extra,BAND_GUEST,200,44100,1,NULL);
    int n=room_tx(&extra,0,&ip,p);
    CHECK(n>0 && !room_rx(h,5,p,(unsigned)n,0));
    for (int i=1;i<5;i++) CHECK(room_confirm(h,i) && !room_confirm(h,i));
    CHECK(!service(1400));
    for (int i=1;i<5;i++) {
        CHECK(node[i].locked && room_peer(node+i,0)==0 && node[i].members==31);
        CHECK(room_peer(h,(unsigned)i)==i && h->peer_nonce[i]==node[i].nonce);
    }
    CHECK(!room_play(h,0));
    for (int i=1;i<4;i++) CHECK(room_play(node+i,0));
    CHECK(room_ready(late,1) && room_ready(late,0));
    CHECK(!service(2300) && h->ready==15);
    CHECK(room_play(h,clock_at(0,ms)) && !room_play(h,0));
    CHECK(!service(3300) && !late->plan.run && h->plan.players==15);
    for (unsigned i=0;i<4;i++) {
        CHECK(node[i].plan.run==h->plan.run && node[i].plan.cycle==1);
        CHECK(near(node[i].plan.start,clock_at(i,3300)));
    }
    sam(4,1,3300);
    audio[1].sam+=1000;
    CHECK(!service(3500) && g->plan.trim>560 && g->plan.trim<1440);
    line=faults(h,g,ms);if (line) return line;
    line=membership();if (line) return line;
    static const int controls[]={CUE_SET,CUE_SECTION,CUE_SOLO,CUE_RETURN};
    for (unsigned i=0;i<4;i++) {
        for (int first=0;first<2;first++) {
            line=skew(controls[i],first);if (line) return line;
        }
        if (i<2) {line=missed(controls[i]);if (line) return line;}
    }
    CHECK(!room_cue(g,CUE_END,0,0,NULL) && !room_cue(g,CUE_SET,0,0,&rupak));
    CHECK(room_cue(g,CUE_FILL,0,0,NULL));
    CHECK(!service(7600));
    for (int i=0;i<4;i++) CHECK(node[i].plan.cue==CUE_FILL && node[i].plan.at==2);
    CHECK(!room_cue(h,CUE_FILL,0,0,NULL));
    CHECK(!service(7967));
    sam(4,2,7967);
    CHECK(!service(8200) && !h->plan.cue && !g->plan.cue);
    CHECK(room_play(late,0));
    CHECK(!service(9100) && h->plan.cue==CUE_JOIN && h->plan.at==3);
    CHECK(late->plan.cycle==3 && near(late->plan.start,clock_at(4,12633)));
    CHECK(late->plan.next_players==31 && late->plan.run==h->plan.run);
    line=scheduled();if (line) return line;
    CHECK(!service(12633));
    line=join_edge();if (line) return line;
    sam(5,3,12633);
    CHECK(!service(17000));
    BandScore next=rupak;
    next.pattern=11; next.bpm=300; next.style=BAND_SAM;
    CHECK(room_cue(h,CUE_SET,0,1,&next) && h->plan.at==5);
    CHECK(!service(17300));
    sam(5,4,17300);
    CHECK(!service(21967));
    for (int i=0;i<5;i++) {
        BandPlan *b=&node[i].plan;
        CHECK(b->players==31 && b->score.bpm==90 && b->next.pattern==11 && b->at==5);
        CHECK(b->voices[4]==4 && b->active==4);
    }
    sam(5,5,21967);
    CHECK(!service(22167) && late->plan.score.bpm==300);
    CHECK(room_cue(h,CUE_BREAK,0,0,NULL) && h->plan.at==6);
    CHECK(!service(22967));
    sam(5,6,22967);
    CHECK(!service(23667));
    CHECK(room_cue(h,CUE_END,0,0,NULL) && h->plan.at==8);
    CHECK(!service(23967));
    sam(5,7,23967);
    CHECK(!service(24967) && late->plan.cue==CUE_END);
    /* A last snapshot in flight cannot restart an early finisher. An idle
       snapshot cannot cancel END just before a slower renderer reaches sam. */
    Room slower=*g;
    h->send=2;
    n=room_tx(h,clock_at(0,ms),&ip,p);
    sam(5,8,24967);
    room_poll(g,clock_at(1,ms),&audio[1],1,0);
    CHECK(room_rx(g,0,p,(unsigned)n,clock_at(1,ms+5)) && !g->plan.run && !g->lost);
    room_poll(h,clock_at(0,ms),&audio[0],0,0);
    n=room_tx(h,clock_at(0,ms),&ip,p);
    CHECK(room_rx(&slower,0,p,(unsigned)n,clock_at(1,ms+5)) && slower.plan.cue==CUE_END);
    room_poll(&slower,clock_at(1,ms+10),&audio[1],1,0);
    CHECK(!slower.plan.run);
    CHECK(!service(25200) && !h->plan.run && !g->plan.run);

    /* A valid captured reply cannot bind a new connection. */
    h->send=2;
    n=room_tx(h,clock_at(0,ms),&ip,p);
    CHECK(ip==1 && n>0);
    for (int i=0;i<n;i++) {
        p[i]^=1;
        CHECK(!room_rx(g,0,p,(unsigned)n,clock_at(1,ms)));
        p[i]^=1;
    }
    CHECK(!room_rx(g,9,p,(unsigned)n,clock_at(1,ms)));
    blocked=2;
    CHECK(!service(27500));
    CHECK(h->lost && g->lost && !g->locked && !g->plan.run && room_peer(h,1)<0);
    CHECK(!room_rx(g,0,p,(unsigned)n,clock_at(1,ms)));
    blocked=0;
    CHECK(!service(28200) && h->pending==2 && room_confirm(h,1));
    CHECK(!service(28800) && !g->lost && g->locked && !(h->ready&2));
    CHECK(room_remove(h,1) && !room_remove(h,1) && drops>100);
    return 0;
}
