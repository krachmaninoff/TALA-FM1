/* One input-loop owner. Keep physical transitions in order, even when a
   release and the next attack both arrive between two polls. */
typedef struct { uint32_t analog, held; } TalaPanel;

static unsigned panel_velocity(unsigned raw, int sensed)
{
    /* A digital key can close before the auxiliary probe has a sample.
       Never borrow the previous note's velocity. The probe has much less
       resolution than the driven rows, so give it a narrower range. */
    if (!raw) return 92;
    return sensed ? 44 + (raw * 5 + 4) / 8 : 64 + (raw * 3 + 4) / 8;
}

static void panel_poll(TalaPanel *p, Ingress *q, uint32_t frame, int mute)
{
    uint32_t remote = plat_remote_keys();
    touch_ev_t e;
    while (touch_take(&e)) {
        uint32_t bit = 1u << e.key;
        if (e.type == TOUCH_PRESS) p->analog |= bit;
        else p->analog &= ~bit;
        if (((p->held ^ p->analog) & bit) && !(remote & bit)) {
            unsigned v = (p->analog & bit) ? panel_velocity(e.vel, 1) : 0;
            if (!mute) ingress_key(q, frame, 53 + e.key, v);
            p->held ^= bit;
        }
    }
    touch_update();
    uint32_t keys = p->analog | remote | (plat_keys() & ~plat_analog_mask());
    uint32_t changed = keys ^ p->held;
    for (unsigned k = 0; changed && k < NKEYS; ++k) {
        uint32_t bit = 1u << k;
        if (!(changed & bit)) continue;
        changed &= ~bit;
        unsigned v = 0;
        if (keys & bit)
            v = (remote & bit) ? 100 : panel_velocity(touch_vel_contact(k), 0);
        if (!mute) ingress_key(q, frame, 53 + k, v);
    }
    p->held = keys;
}
