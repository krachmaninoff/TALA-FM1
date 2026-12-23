/* Exercise the pinned sensor implementation, including a late top-row sample. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#define NKEYS 27
static uint32_t digital;
static uint32_t plat_keys(void) { return digital; }
static uint32_t plat_ms(void) { return 50; }
static uint32_t plat_remote_keys(void) { return 0; }
static uint32_t plat_analog_mask(void) { return (1u<<20)-1; }
static void plat_sense(int on) { (void)on; }
static int clamp(int x,int a,int b) { return x<a?a:x>b?b:x; }
#include "touch.h"
#include "touch.c"

typedef struct { unsigned n, key[8], velocity[8]; } Ingress;
static void ingress_key(Ingress *q, uint32_t frame, unsigned key, unsigned velocity)
{
    assert(frame==42 && q->n<8);
    q->key[q->n]=key;
    q->velocity[q->n++]=velocity;
}
#include "../platform/device/panel.h"

int main(void)
{
    touch_on(1);
    app_key_probe(20,100,0);
    app_key_probe(20,101,1);
    unsigned soft=touch_vel(20);
    app_key_probe(20,100,0);
    assert(!touch_vel_contact(20));
    assert(touch_vel(20)==soft && soft==1);
    unsigned prev=0;
    for (unsigned rise=1;rise<=45;rise++) {
        app_key_probe(20,100+rise,1);
        unsigned value=touch_vel_contact(20);
        assert(value>=prev && value<=127);
        prev=value;
    }
    assert(prev==127);
    app_key_probe(20,100,0);
    TalaPanel p={0};
    for (unsigned k=0;k<27;k++) {
        Ingress q={0};
        if (k<20) {
            sn_push(EV_ON,k,1,0);
            panel_poll(&p,&q,42,0);
            sn_push(EV_OFF,k,1,0);
            sn_push(EV_ON,k,127,0);
            panel_poll(&p,&q,42,0);
            sn_push(EV_OFF,k,127,0);
        } else {
            digital=1u<<k;
            panel_poll(&p,&q,42,0);
            assert(q.velocity[0]==92);
            digital=0;
            panel_poll(&p,&q,42,0);
            app_key_probe(k,100,0);
            app_key_probe(k,145,1);
            digital=1u<<k;
            panel_poll(&p,&q,42,0);
            digital=0;
            app_key_probe(k,100,0);
        }
        panel_poll(&p,&q,42,0);
        assert(!p.held && q.n==4 && q.key[0]==53+k && q.key[2]==53+k);
        assert(q.velocity[0]>=40 && q.velocity[2]>q.velocity[0]);
        assert(!q.velocity[1] && !q.velocity[3]);
    }
    Ingress q={0};
    sn_push(EV_ON,3,100,0);
    digital=1u<<23;
    panel_poll(&p,&q,42,1);
    panel_poll(&p,&q,42,0);
    assert(!q.n);
    for (unsigned v=2;v<=127;v++) for (int row=0;row<2;row++) {
        unsigned diff=panel_velocity(v,row)-panel_velocity(v-1,row);
        assert(diff<=1 && panel_velocity(v,row)<=127);
    }
    puts("Panel: all 27 keys, re-strikes, missing probes, panic and dynamics passed");
}
