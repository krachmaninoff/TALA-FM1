#ifndef TALA_PRIVATE_STRING_H
#define TALA_PRIVATE_STRING_H
#include <stddef.h>
void *memset(void *, int, size_t);
void *memcpy(void *,const void *,size_t);
int memcmp(const void *,const void *,size_t);

/* screen.c: internal labels and copies of note names or "--" only. */
static inline size_t rt_width_chars(const char *s)
{
    size_t i=0;
    while (i<32 && s[i]) ++i;
    return i;
}
static inline void rt_label(char out[5],const char *s)
{
    unsigned i=0;
    while (i<2 && s[i]) { out[i]=s[i]; ++i; }
    out[i]=0;
}
#define strlen rt_width_chars
#define strcpy rt_label
#endif
