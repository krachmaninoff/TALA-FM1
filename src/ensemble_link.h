#ifndef TALA_ENSEMBLE_LINK_H
#define TALA_ENSEMBLE_LINK_H
#include <stdint.h>
enum { BAND_OFF,BAND_HOST,BAND_GUEST };
enum { BAND_FREE,BAND_TRADE,BAND_REPEAT,BAND_COMPLETE,BAND_RHYTHM,BAND_SAM,BAND_DRONE,BAND_ARRANGE,BAND_STYLES };
enum { CUE_NONE,CUE_FILL,CUE_BREAK,CUE_RETURN,CUE_SOLO,CUE_SWAP,CUE_END,CUE_SECTION,CUE_SET,CUE_JOIN };
enum { PART_MELODY,PART_TABLA,PART_DRONE,PART_BOTH };
enum { PH_LISTEN=1,PH_ANSWER,PH_KEEP,PH_REVOICE,PH_TRANSPOSE,PH_LAYER,PH_SHARE,PH_REPEAT,PH_CLEAR };
enum { BAND_SEATS=5, BAND_MTU=256, BAND_NONE=255 };
/* Cycle numbers are one-based. Masks use bit 0 for the host. A role is
   advisory for players, exclusive for automatic drums and backing. */
typedef struct {
    uint16_t bpm;
    uint8_t pattern,sa,scale;
    int8_t tuning;
    uint8_t style,span,lock_scale,tabla,drone; /* span 1/2/4, owner 0..4 or 255 */
} BandScore;
typedef struct {
    BandScore score;
    uint32_t start,cycle,at; /* start localized to receiver frames, cycle at start; cue at future cycle */
    int32_t trim; /* signed phase correction remaining in frames */
    uint8_t role,seat,players,voices[5],active,cue,target,section;
    uint32_t run; /* nonzero unique id while scheduled/running */
    BandScore next; /* complete replacement effective at 'at' */
    uint8_t next_players;
    uint32_t correction; /* receiver-local measurement number, never on wire */
    uint32_t lease; /* guest deadline on its own sample clock */
    uint8_t leased;
} BandPlan;
typedef struct {
    uint32_t run,cycle,sam; /* local frame of last count 1 */
    uint8_t seat,players,leader,next,style,cue,capture,guide,active,notes,warning,section;
    uint8_t voices[5],hits;
    uint8_t tabla,drone,recording,bed_on;
} BandPlaying;
/* Views 9..14: Lobby, Circle, Signals, Phrases, Practice, Sections. */
typedef struct {
    int role,seat,members,ready,locked,choice,field,status,turns,watch,source,notes,guide,capture;
    int cue,target,section,phrase,request,confirm,delta,entry,position,network,show_key;
    uint32_t at;
    int sync_samples,want,starting,quiet;
    BandScore score;
    char ssid[33],pass[13];
} BandPanel;
#endif
