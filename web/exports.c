/* Browser-only observations; no change to the device firmware. */
__attribute__((used, visibility("default"))) int web_value(unsigned field)
{
    const TalaView *v=&runtime_read(&tala_rt)->view;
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
    default:
        /* 36..47: mix, tanpura, reed in K1..K4 order. */
        if (field>=36 && field<48) return v->backing[(field-36)/4][field%4];
        return -1;
    }
}
