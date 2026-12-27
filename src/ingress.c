#include "ingress.h"
#include "tala_atomic.h"

enum { CONTROL, KEY, MIDI0, MIDI1 };
#define HALF UINT32_C(0x80000000)

void ingress_init(Ingress *q,uint32_t frame,uint32_t us)
{
    *q=(Ingress){.cursor=frame,.last_us=us};
}

uint32_t ingress_frame(const Ingress *q) { return tala_acquire(&q->cursor); }

void ingress_panic(Ingress *q)
{
    unsigned req=tala_acquire(&q->request);
    if (req==tala_acquire(&q->ack)) tala_publish(&q->request,req+1);
}

static bool push(Ingress *q,IngressCommand c,bool critical)
{
    if (tala_acquire(&q->request)!=tala_acquire(&q->ack)) {
        ++q->tx.blocked;
        return false;
    }
    unsigned head=tala_acquire(&q->head), used=head-tala_acquire(&q->tail);
    uint32_t ahead=c.frame-ingress_frame(q);
    /* Quarter-range window keeps both endpoints comparable to each other. */
    if ((ahead>=HALF/2 && ahead<=HALF+HALF/2) ||
        (used && c.frame-q->last_frame>=HALF)) ++q->tx.unordered;
    else if (used>=INGRESS_CAPACITY-(critical ? 0 : INGRESS_RESERVE)) ++q->tx.overflow;
    else {
        q->slots[head%INGRESS_CAPACITY]=c;
        q->last_frame=c.frame;
        if (used+1>q->tx.peak) q->tx.peak=used+1;
        tala_publish(&q->head,head+1);
        return true;
    }
    if (critical) {
        ++q->tx.emergency;
        ingress_panic(q);
    }
    return false;
}

bool ingress_control(Ingress *q,uint32_t frame,int control,int delta)
{
    if ((unsigned)control>T_INTERVAL || !delta) { ++q->tx.invalid; return false; }
    return push(q,(IngressCommand){frame,0,delta,CONTROL,(uint8_t)control,0,0},
                control==T_PLAY || control==T_RECORD || control==T_PANIC || control==T_AUDITION || (control==T_BEND && delta<0));
}

bool ingress_key(Ingress *q,uint32_t frame,int note,int velocity)
{
    if ((unsigned)note>127 || (unsigned)velocity>127) { ++q->tx.invalid; return false; }
    return push(q,(IngressCommand){frame,0,0,KEY,0,(uint8_t)note,(uint8_t)velocity},!velocity);
}

bool ingress_midi(Ingress *q,uint32_t frame,uint32_t us,int port,int status,int a,int b)
{
    if ((unsigned)port>1 || status<128 || status>255 || (unsigned)a>127 || (unsigned)b>127) {
        ++q->tx.invalid;
        return false;
    }
    int type=status&0xf0;
    bool critical=type==0x80 || (type==0x90 && !b) ||
        (type==0xb0 && ((a==64 && b<64) || a==120 || a==123)) ||
        status==0xf2 || status==0xf8 || status==0xfa || status==0xfb ||
        status==0xfc || status==0xff;
    return push(q,(IngressCommand){frame,us,0,(uint8_t)(MIDI0+port),
                (uint8_t)status,(uint8_t)a,(uint8_t)b},critical);
}

/* A delayed packet must not turn a negative interval into a 71-minute gap. */
static uint32_t watermark(Ingress *q,uint32_t us)
{
    if (us-q->last_us>=HALF) ++q->rx.stale_us;
    else q->last_us=us;
    return q->last_us;
}

bool ingress_render(Ingress *q,int32_t *lr,unsigned frames,unsigned gain,uint32_t poll_us)
{
    if (!lr || !frames || frames>INGRESS_MAX_BLOCK) return false;
    unsigned req=tala_acquire(&q->request), ack=tala_acquire(&q->ack);
    /* Snapshot once: even a continually refilling producer cannot extend this block. */
    unsigned head=tala_acquire(&q->head), tail=tala_acquire(&q->tail);
    uint32_t start=ingress_frame(q);
    unsigned pos=0, count=0;
    if (req!=ack) {
        q->rx.flushed+=head-tail;
        ++q->rx.panics;
        tail=head;
        tala_panic();
    }
    while (tail!=head) {
        const IngressCommand *c=&q->slots[tail%INGRESS_CAPACITY];
        uint32_t offset=c->frame-start;
        if (offset>=HALF) {
            uint32_t late=start-c->frame;
            ++q->rx.late;
            if (late>q->rx.max_late) q->rx.max_late=late;
            offset=0;
        }
        if (offset>=frames) break;
        if (offset>pos) {
            tala_render(lr+2*pos,offset-pos,gain);
            pos=offset;
        }
        if (c->kind==CONTROL) tala_control(c->code,c->delta);
        else if (c->kind==KEY) tala_key(c->a,c->b);
        else tala_midi(c->kind-MIDI0,c->code,c->a,c->b,watermark(q,c->us));
        ++tail;
        ++count;
    }
    q->rx.applied+=count;
    if (count>q->rx.peak) q->rx.peak=count;
    tala_render(lr+2*pos,frames-pos,gain);
    tala_poll(watermark(q,poll_us));
    tala_publish(&q->cursor,start+frames);
    tala_publish(&q->tail,tail); /* slots reusable only after last read */
    if (req!=ack) tala_publish(&q->ack,req);
    return true;
}
