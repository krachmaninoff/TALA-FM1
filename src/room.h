#ifndef TALA_ROOM_H
#define TALA_ROOM_H
#include "ensemble_link.h"

/* Foreground only. Pass snapshots, not pointers into Room, to the renderer.
   now and audio.sam share a wrapping sample counter. Supply a fresh nonzero
   nonce per connection. Only accept downstream datagrams from the AP. */
typedef struct {
    BandPlan plan;
    unsigned members,ready,pending,locked,lost;
    uint32_t address[BAND_SEATS],peer_nonce[BAND_SEATS],nonce,epoch;

    uint32_t seen[5],serial[5],echo[5],sequence,last_tx,now,hz;
    uint32_t generation,revision,cycle,sam,local_cycle,corrected;
    uint32_t host_time,local_time,best,probe;
    /* A revoked player may lose the goodbye packet. While hold is set,
       mask those parts in both scores of the host's renderer snapshot.
       applied tracks the last persistent cue at local sam, not the latest
       advertised revision (which can already describe another cue). */
    uint32_t revoked_ip[5], revoked_nonce[5], hold_until, applied;
    unsigned revoke,hold;
    float rate;
    unsigned send,want,samples;
    uint8_t request,target,voice,hit;
} Room;

void room_init(Room *r,int role,uint32_t nonce,unsigned num,unsigned den,const BandScore *score);
/* Returns 1 for an accepted datagram, 0 for unrelated, malformed or stale. */
int room_rx(Room *r,uint32_t ip,const uint8_t *p,unsigned n,uint32_t now);
void room_poll(Room *r,uint32_t now,const BandPlaying *audio,int voice,int hit);
/* Drain to zero with a BAND_MTU buffer. Destination zero means upstream. */
int room_tx(Room *r,uint32_t now,uint32_t *ip,uint8_t *data);
/* Commands return 1 on acceptance. A guest request is not a commitment:
   only plan.cue from the host is actionable. Only SET (required) and
   SECTION (optional) take a replacement score. */
int room_confirm(Room *r,int seat);
int room_ready(Room *r,int on);
int room_play(Room *r,uint32_t now);
int room_cue(Room *r,int cue,int target,int section,const BandScore *next);
int room_remove(Room *r,int seat);
/* Confirmed direct peer only. Also check epoch and peer_nonce[seat] for
   separate transfers: address/seat can be recycled after timeout. */
int room_peer(Room *r,uint32_t ip);
#endif
