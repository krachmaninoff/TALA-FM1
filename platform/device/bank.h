#ifndef TALA_BANK_H
#define TALA_BANK_H

/* Include once after app.h and tala.h. Exclusive foreground access only.
   fm1-base protects each object with A/B and CRC. A session is committed
   only when all five objects agree and the inner record passes tala_check. */
#include <stddef.h>

enum { BANK_SLOTS=3, BANK_PARTS=5, BANK_HEAD=16, BANK_CHUNK=3712 };
_Static_assert(OBJ_BANK0+BANK_SLOTS*2*BANK_PARTS==OBJ_NOBJ &&
               BANK_HEAD+BANK_CHUNK<=PLAT_STORE_MAX && T_SESSION_SIZE==18432,
               "TBK1 layout changed");

/* Also lent to upstream restore; neither scratch buffer carries state. */
uint8_t tala_bank_block[PLAT_STORE_MAX] __attribute__((aligned(4))) PLAT_POOL;
static uint8_t bank_data[T_SESSION_SIZE] PLAT_POOL;
typedef struct {
    uint32_t gen;
    int side;
    char name[T_NAME_LEN+1];
} BankEntry;
static BankEntry bank_index[BANK_SLOTS];

static int bank_bytes(int part)
{
    return part==BANK_PARTS-1 ? T_SESSION_SIZE-part*BANK_CHUNK : BANK_CHUNK;
}

static int bank_object(int slot,int side,int part)
{
    return OBJ_BANK0+(2*slot+side)*BANK_PARTS+part;
}

/* TBK1, slot, side, part, envelope version, LE32 generation and complement.
   Both session formats use the original envelope and backup object map. */
static void bank_header(int slot,int side,int part,uint32_t gen)
{
    uint8_t *p=tala_bank_block;
    p[0]='T'; p[1]='B'; p[2]='K'; p[3]='1';
    p[4]=slot; p[5]=side; p[6]=part; p[7]=1;
    for (int i=0;i<4;i++) {
        p[8+i]=(uint8_t)(gen>>(8*i));
        p[12+i]=(uint8_t)~p[8+i];
    }
}

/* Negative: occupied but not ours. Zero: absent as reported by fm1-base.
   Read at full capacity so a longer format can't look like a short one. */
static int bank_read(int slot,int side,int part,uint32_t *gen)
{
    uint8_t *p=tala_bank_block;
    int n=plat_store_load(bank_object(slot,side,part),p,PLAT_STORE_MAX);
    if (n<0) return 0;
    if (n!=BANK_HEAD+bank_bytes(part) || p[0]!='T' || p[1]!='B' || p[2]!='K' || p[3]!='1' ||
        p[4]!=slot || p[5]!=side || p[6]!=part || p[7]!=1) return -1;
    uint32_t g=0;
    for (int i=0;i<4;i++) {
        if ((p[8+i]^p[12+i])!=255) return -1;
        g|=(uint32_t)p[8+i]<<(8*i);
    }
    if (!g) return -1;
    if (!part) {
        p+=BANK_HEAD;
        if (p[0]!='T' || p[1]!='A' || p[2]!='L' || p[3]!='A' || (p[4]!=1 && p[4]!=2) || p[5] ||
            p[6]!=(T_SESSION_SIZE&255) || p[7]!=T_SESSION_SIZE>>8) return -1;
    }
    *gen=g;
    return 1;
}

static void bank_take(int part)
{
    for (int i=0;i<bank_bytes(part);i++)
        bank_data[part*BANK_CHUNK+i]=tala_bank_block[BANK_HEAD+i];
}

/* Keep A's first chunk in bank_data and B's in scratch. Only read the
   older body on fallback. Success also leaves the checked session ready. */
static int bank_select(int slot)
{
    BankEntry *e=&bank_index[slot];
    uint32_t g[2]={0,0}, got;
    e->gen=0;
    e->side=1;
    e->name[0]=0;
    if (bank_read(slot,0,0,&g[0])==1) bank_take(0);
    bank_read(slot,1,0,&g[1]);
    int side=g[1]>g[0];
    for (int pass=0;pass<2 && g[side];pass++,side^=1) {
        if (pass) {
            if (bank_read(slot,side,0,&got)!=1 || got!=g[side]) continue;
            bank_take(0);
        } else if (side) bank_take(0);
        int part=1;
        for (;part<BANK_PARTS;part++) {
            if (bank_read(slot,side,part,&got)!=1 || got!=g[side]) break;
            bank_take(part);
        }
        if (part==BANK_PARTS && tala_check(bank_data,e->name)) {
            e->side=side;
            e->gen=g[side];
            return 1;
        }
    }
    return 0;
}

static void bank_scan(void)
{
    for (int i=0;i<BANK_SLOTS;i++) bank_select(i);
}

static int bank_last(void)
{
    int last=-1;
    for (int i=0;i<BANK_SLOTS;i++)
        if (bank_index[i].gen && (last<0 || bank_index[i].gen>bank_index[last].gen)) last=i;
    return last;
}

static const char *bank_name(int slot)
{
    return (unsigned)slot<BANK_SLOTS && bank_index[slot].gen ? bank_index[slot].name : NULL;
}

static int bank_load(int slot)
{
    return (unsigned)slot<BANK_SLOTS && bank_select(slot) && tala_unpack(bank_data);
}

static int bank_matches(int slot,int side,int part,uint32_t gen)
{
    uint32_t got;
    if (bank_read(slot,side,part,&got)!=1 || got!=gen) return 0;
    for (int i=0;i<bank_bytes(part);i++)
        if (bank_data[part*BANK_CHUNK+i]!=tala_bank_block[BANK_HEAD+i]) return 0;
    return 1;
}

static int bank_save(int slot,const char *name)
{
    if ((unsigned)slot>=BANK_SLOTS) return 0;
    /* name may point into the index refreshed below. */
    char label[T_NAME_LEN+1];
    int n=0;
    while (name && n<T_NAME_LEN && name[n]) { label[n]=name[n]; ++n; }
    label[n]=0;

    /* Never trust a cached target after a failed commit or verification.
       Check every destination before erasing anything, including orphan
       parts. Known mixed generations are a normal interrupted save. */
    BankEntry *e=&bank_index[slot];
    BankEntry previous=*e;
    bank_select(slot);
    /* A transient read error also looks like a missing object. Confirm a
       rollback before treating the previously selected side as writable. */
    if (e->gen<previous.gen) {
        bank_select(slot);
        if (e->gen<previous.gen) { *e=previous; return 0; }
    }
    int side=e->side^1, last=bank_last();
    uint32_t high=last<0 ? 0 : bank_index[last].gen;
    for (int b=0;b<2;b++) {
        if (e->gen && b==e->side) continue;
        for (int part=0;part<BANK_PARTS;part++) {
            uint32_t g;
            int r=bank_read(slot,b,part,&g);
            if (r<0) return 0;
            if (r && g>high) high=g;
        }
    }
    /* A read failure at power-on can also hide a newer bank. Require
       an independent, consistent scan before choosing the write side. */
    BankEntry verified=*e;
    bank_select(slot);
    if (e->gen!=verified.gen || e->side!=verified.side) {
        if (verified.gen>e->gen) *e=verified;
        return 0;
    }
    BankEntry next;
    bank_data[0]=0; /* A rejected pack must never recommit the previous read. */
    tala_pack(bank_data,label);
    if (!tala_check(bank_data,next.name)) return 0;
    if (slot==last) {
        int part=0;
        while (part<BANK_PARTS && bank_matches(slot,e->side,part,e->gen)) ++part;
        if (part==BANK_PARTS) return 1;
    }
    if (high==UINT32_MAX) return 0;
    next.gen=high+1;
    next.side=side;
    for (int i=1;i<=BANK_PARTS;i++) {
        int part=i%BANK_PARTS; /* commit zero last, after verifying the body */
        bank_header(slot,side,part,next.gen);
        for (int j=0;j<bank_bytes(part);j++)
            tala_bank_block[BANK_HEAD+j]=bank_data[part*BANK_CHUNK+j];
        if (plat_store_save(bank_object(slot,side,part),tala_bank_block,BANK_HEAD+bank_bytes(part)) ||
            !bank_matches(slot,side,part,next.gen)) {
            bank_select(slot);
            return 0;
        }
    }
    *e=next;
    return 1;
}
#endif
