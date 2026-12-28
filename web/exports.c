/* One instance per AudioWorklet. The foreground and JS bridge run serially
   on the render thread. Never retain the firmware's packet pointer. */
#define TALA_WEB_EXPORT __attribute__((used, visibility("default")))
enum { WEB_BAND_QUEUE=32 };
static struct {
    uint32_t ip;
    unsigned n;
    uint8_t bytes[BAND_MTU];
} web_outbox[WEB_BAND_QUEUE];
static unsigned web_head, web_count, web_dropped;
static uint8_t web_packet[BAND_MTU];

TALA_WEB_EXPORT void band_web_send(uint32_t ip,const uint8_t *p,unsigned n)
{
    if (!p || !n || n>BAND_MTU || ip>1 || web_count==WEB_BAND_QUEUE) {
        ++web_dropped;
        return;
    }
    unsigned i=(web_head+web_count++)%WEB_BAND_QUEUE;
    web_outbox[i].ip=ip;
    web_outbox[i].n=n;
    __builtin_memcpy(web_outbox[i].bytes,p,n);
}

TALA_WEB_EXPORT uint8_t *web_band_buffer(void) { return web_packet; }

/* Zero if empty. Upper half: destination (host 0, guest 1); lower: size. */
TALA_WEB_EXPORT unsigned web_band_pop(void)
{
    if (!web_count) return 0;
    unsigned i=web_head;
    web_head=(web_head+1)%WEB_BAND_QUEUE;
    --web_count;
    __builtin_memcpy(web_packet,web_outbox[i].bytes,web_outbox[i].n);
    return (web_outbox[i].ip<<16) | web_outbox[i].n;
}

TALA_WEB_EXPORT void web_band_receive(uint32_t ip,unsigned n)
{
    if (ip<=1 && n && n<=BAND_MTU) band_receive(ip,web_packet,n);
}

TALA_WEB_EXPORT void web_band_action(int code)
{
    if (code>=1 && code<=12) band_web_action(code);
}

TALA_WEB_EXPORT int web_value(unsigned field)
{
    const TalaView *v=&runtime_read(&tala_rt)->view;
    const BandPanel *p=&band_panel;
    const BandPlaying *a=&v->band;
    switch (field) {
    case 0: return v->mode;
    case 1: return v->fx;
    case 2: return v->fx_page;
    case 3: return v->running;
    case 4: return v->fill;
    case 5: return v->drone;
    case 6: return v->voice;
    case 7: return v->scale;
    case 8: return v->bpm;
    case 9: return v->bend;
    case 10: return v->external;
    case 11: return v->split;
    case 12: return v->latch_count;
    case 13: return v->beat;
    case 14: return v->count;
    case 15: return v->lane;
    case 16: return v->lost;
    case 17: return tala_menu.page;
    case 18: return tala_menu.slot;
    case 19: return v->articulation;
    case 20: return v->ornament;
    case 21: return v->depth;
    case 22: return v->rate;
    case 23: return v->glide;
    case 24: return v->velocity;
    case 25: return v->rec;
    case 26: return v->grid;
    case 27: return v->leadin;
    case 28: return v->remaining;
    case 29: return v->tick;
    case 30: return v->loop_voice;
    case 31: return v->full;
    case 32: return v->live_count;
    case 33: return v->interval;
    case 34: return v->tuning;
    case 35: return v->sa_mhz;
    case 48: return tala_menu.confirm;
    case 49: return v->undo;
    /* Numeric foreground panel only; never export radio strings. */
    case 50: return p->role;
    case 51: return p->seat;
    case 52: return p->members;
    case 53: return p->ready;
    case 54: return p->locked;
    case 55: return p->choice;
    case 56: return p->field;
    case 57: return p->status;
    case 58: return p->turns;
    case 59: return p->watch;
    case 60: return p->source;
    case 61: return p->notes;
    case 62: return p->guide;
    case 63: return p->capture;
    case 64: return p->cue;
    case 65: return p->target;
    case 66: return p->section;
    case 67: return p->phrase;
    case 68: return p->request;
    case 69: return p->confirm;
    case 70: return p->delta;
    case 71: return p->entry;
    case 72: return p->position;
    case 73: return p->network;
    case 74: return p->show_key;
    case 75: return p->at;
    case 76: return p->score.bpm;
    case 77: return p->score.pattern;
    case 78: return p->score.sa;
    case 79: return p->score.scale;
    case 80: return p->score.tuning;
    case 81: return p->score.style;
    case 82: return p->score.span;
    case 83: return p->score.lock_scale;
    case 84: return p->score.tabla;
    case 85: return p->score.drone;
    case 86: return a->run;
    case 87: return a->cycle;
    case 88: return a->sam;
    case 89: return a->seat;
    case 90: return a->players;
    case 91: return a->leader;
    case 92: return a->next;
    case 93: return a->style;
    case 94: return a->cue;
    case 95: return a->capture;
    case 96: return a->guide;
    case 97: return a->active;
    case 98: return a->notes;
    case 99: return a->warning;
    case 100: return a->section;
    case 106: return a->hits;
    case 107: return web_dropped;
    default:
        if (field>=101 && field<106) return a->voices[field-101];
        /* 36..47: mix, tanpura, reed in K1..K4 order. */
        if (field>=36 && field<48) return v->backing[(field-36)/4][field%4];
        return -1;
    }
}
