#include "runtime.h"
#include "tala_atomic.h"

/* Three distinct owners: audio, mailbox, foreground. Exchange both releases
   the old slot after final access and acquires exclusive use of its replacement. */
enum { READY=4 };
static unsigned swap_slot(TalaRuntime *r,unsigned slot)
{
    return tala_exchange(&r->middle,slot) & ~READY;
}

static void capture(TalaRuntime *r,unsigned slot)
{
    TalaSnapshot *s=&r->slots[slot];
    const Ingress *q=&r->input;
    tala_view(&s->view);
    s->frame=ingress_frame(q);
    s->blocks=r->blocks;
    s->rejected=r->rejected;
    s->stopped_panics=r->stopped_panics;
    s->applied=q->rx.applied;
    s->late=q->rx.late;
    s->flushed=q->rx.flushed;
    s->panics=q->rx.panics;
}

void runtime_init(TalaRuntime *r,unsigned num,unsigned den,uint32_t frame,uint32_t us)
{
    tala_init(num,den);
    ingress_init(&r->input,frame,us);
    r->reader=0;
    r->middle=1;
    r->writer=2;
    r->blocks=r->rejected=r->stopped_panics=r->skipped=0;
    capture(r,r->reader);
}

bool runtime_render(TalaRuntime *r,int32_t *lr,unsigned frames,unsigned gain,uint32_t poll_us)
{
    if (!ingress_render(&r->input,lr,frames,gain,poll_us)) {
        ++r->rejected;
        return false;
    }
    ++r->blocks;
    capture(r,r->writer);
    r->writer=swap_slot(r,r->writer|READY);
    return true;
}

const TalaSnapshot *runtime_read(TalaRuntime *r)
{
    /* Only this reader clears READY. A racing publish can only give us
       something newer; never dereference the speculative load's index. */
    if (tala_acquire(&r->middle)&READY) {
        uint32_t previous=r->slots[r->reader].blocks;
        r->reader=swap_slot(r,r->reader);
        r->skipped+=r->slots[r->reader].blocks-previous-1u;
    }
    return &r->slots[r->reader];
}

void runtime_panic(TalaRuntime *r)
{
    ingress_panic(&r->input);
}

void runtime_panic_stopped(TalaRuntime *r)
{
    /* Exclusive access, including ingress indices. No synthetic render or
       time advance. Retire any outstanding request and unread publication. */
    Ingress *q=&r->input;
    tala_panic();
    q->rx.flushed+=q->head-q->tail;
    q->tail=q->head;
    q->ack=q->request;
    ++r->stopped_panics;
    r->skipped+=r->blocks-r->slots[r->reader].blocks;
    r->middle&=~READY;
    capture(r,r->reader);
}
