#ifndef TALA_ATOMIC_H
#define TALA_ATOMIC_H

#include <limits.h>
#include <stdint.h>

#if UINT_MAX != UINT32_MAX
#error TALA publication words require 32-bit unsigned
#endif

#ifdef TALA_PI32_SINGLE_CORE

/* Single core, no DMA users. Use the existing BSP primitives through the
   adapter. Restore the incoming state even inside a maskable ISR. */
unsigned tala_irq_save(void);
void tala_irq_restore(unsigned saved);

static inline unsigned tala_acquire(const unsigned *p)
{
    unsigned saved=tala_irq_save();
    unsigned value=*p;
    tala_irq_restore(saved);
    return value;
}

static inline void tala_publish(unsigned *p,unsigned value)
{
    unsigned saved=tala_irq_save();
    *p=value;
    tala_irq_restore(saved);
}

static inline unsigned tala_exchange(unsigned *p,unsigned value)
{
    unsigned saved=tala_irq_save();
    unsigned old=*p;
    *p=value;
    tala_irq_restore(saved);
    return old;
}

#else

#if !defined(__GCC_ATOMIC_INT_LOCK_FREE) || __GCC_ATOMIC_INT_LOCK_FREE != 2
#error TALA requires always-lock-free unsigned __atomic operations
#endif

static inline unsigned tala_acquire(const unsigned *p)
{
    return __atomic_load_n(p,__ATOMIC_ACQUIRE);
}

static inline void tala_publish(unsigned *p,unsigned value)
{
    __atomic_store_n(p,value,__ATOMIC_RELEASE);
}

static inline unsigned tala_exchange(unsigned *p,unsigned value)
{
    return __atomic_exchange_n(p,value,__ATOMIC_ACQ_REL);
}

#endif
#endif
