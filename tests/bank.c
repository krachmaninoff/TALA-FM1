/* zig cc -std=c11 -Ibuild/fm1-base/include tests/bank.c -o bank.exe
   Model the platform's atomic object boundary, not the underlying sectors. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define PLAT_HOST 1
#include "../platform/device/app.h"
#include "../src/tala.h"
#include "../platform/device/bank.h"

typedef struct { int len; uint8_t bytes[PLAT_STORE_MAX]; } Object;
static Object flash[OBJ_NOBJ], snapshot[OBJ_NOBJ];
static int reads,writes,cut,damage,late,miss,full;
static uint8_t live;

int plat_store_load(uint32_t id,void *dst,uint32_t cap)
{
    assert(id>OBJ_PANEL && id<OBJ_NOBJ);
    if (++reads==miss) return -1;
    if (!flash[id].len) return -1;
    unsigned n=flash[id].len;
    if (n>cap) n=cap;
    memcpy(dst,flash[id].bytes,n);
    return n;
}

int plat_store_save(uint32_t id,const void *src,uint32_t n)
{
    assert(id>OBJ_PANEL && id<OBJ_NOBJ && n<=PLAT_STORE_MAX);
    if (++writes==cut) return -8;
    flash[id].len=n;
    memcpy(flash[id].bytes,src,n);
    if (writes==damage) flash[id].bytes[n-1]^=1;
    return writes==late ? -1 : 0;
}

/* Session codec tested separately; exercise both prefixes and a distinct,
   checkable pattern across all five parts. */
void tala_pack(uint8_t *dst,const char *name)
{
    if (full) return;
    memset(dst,live,T_SESSION_SIZE);
    memcpy(dst,"TALA\2\0\0\110",8);
    memset(dst+8,0,T_NAME_LEN);
    memcpy(dst+8,name,strlen(name));
}

int tala_check(const uint8_t *p,char *name)
{
    if (memcmp(p,"TALA\1\0\0\110",8) && memcmp(p,"TALA\2\0\0\110",8)) return 0;
    for (int i=21;i<T_SESSION_SIZE;i++) if (p[i]!=p[20]) return 0;
    if (name) { memcpy(name,p+8,T_NAME_LEN); name[T_NAME_LEN]=0; }
    return 1;
}

int tala_unpack(const uint8_t *p)
{
    if (!tala_check(p,NULL)) return 0;
    live=p[20];
    return 1;
}

static void reboot(void)
{
    memset(bank_index,0xcc,sizeof bank_index);
    memset(bank_data,0xcd,sizeof bank_data);
    memset(tala_bank_block,0xce,sizeof tala_bank_block);
    reads=writes=cut=damage=late=miss=full=0;
    bank_scan();
}

static void restore(void)
{
    memcpy(flash,snapshot,sizeof flash);
    reboot();
}

static void refused(void)
{
    reboot();
    assert(!bank_save(0,"unsafe") && !writes);
    assert(bank_load(0) && live==22);
}

int main(void)
{
    const unsigned map[]=APP_STORE_MAP, ids[]=APP_BACKUP_OBJS;
    assert(OBJ_PANEL==0 && map[0]==0xdc000 && sizeof map/sizeof *map==31);
    assert(sizeof ids/sizeof *ids==30 && APP_BACKUP_MAGIC==0x414c4154u && APP_BACKUP_VERSION==1);
    for (unsigned i=0;i<30;i++) assert(ids[i]==i+1 && map[i+1]==0x97000+i*0x2000);
    reboot();
    assert(reads==6 && bank_last()==-1 && !bank_name(0) && !bank_load(0));
    assert(!bank_name(-1) && !bank_load(3) && !bank_save(-1,"bad") && !writes);
    live=11;
    assert(bank_save(0,"first") && writes==5);
    assert(bank_save(0,bank_name(0)) && writes==5);
    assert(bank_save(2,"third") && bank_save(1,"second"));
    /* A v1.1 backup: read only until an explicit save. The first successful
       upgrade leaves an intact V1 side for CRC fallback. */
    for (int id=1;id<=21;id+=10) flash[id].bytes[BANK_HEAD+4]=1;
    memcpy(snapshot,flash,sizeof flash);
    for (int i=1;i<=5;i++) {
        restore();
        assert(bank_load(0) && live==11 && !writes && !memcmp(snapshot,flash,sizeof flash));
        live=22; cut=i;
        assert(!bank_save(0,"upgrade") && writes==i);
        reboot();
        assert(bank_load(0) && live==11 && !strcmp(bank_name(0),"first"));
    }
    restore();
    full=1;
    assert(!bank_save(0,"full") && !writes && !memcmp(snapshot,flash,sizeof flash));
    full=0;
    live=22;
    assert(bank_save(0,"current") && bank_last()==0);
    assert(flash[1].bytes[BANK_HEAD+4]==1 && flash[6].bytes[BANK_HEAD+4]==2);
    reboot();
    assert(reads==18 && !strcmp(bank_name(0),"current") && bank_last()==0);
    memcpy(snapshot,flash,sizeof flash);
    full=1;
    assert(!bank_save(0,"current") && !writes && !memcmp(snapshot,flash,sizeof flash));
    for (int i=1;i<=5;i++) {
        restore();
        live=33; cut=i;
        assert(!bank_save(0,"cut") && writes==i);
        reboot();
        assert(bank_load(0) && live==22 && bank_last()==0);
        assert(bank_save(0,"retry") && !strcmp(bank_name(0),"retry"));
        restore();
        live=44; damage=i;
        assert(!bank_save(0,"bad") && writes==i);
        assert(bank_load(0) && live==22);
        restore();
        flash[5+i].bytes[100]^=1;
        reboot();
        assert(bank_last()==1 && bank_load(0) && live==11);
        assert(bank_save(0,"repair") && bank_last()==0);
    }
    restore();
    miss=reads+3; cut=2; /* a transient read must not redirect writes to the newest bank */
    live=55;
    assert(!bank_save(0,"miss"));
    reboot();
    assert(bank_load(0) && live==22);
    restore();
    live=55; late=5; /* commit reached flash despite error; retry without reboot */
    assert(!bank_save(0,"landed"));
    live=66; cut=8;
    assert(!bank_save(0,"retry"));
    reboot();
    assert(bank_load(0) && live==55 && !strcmp(bank_name(0),"landed"));
    assert(bank_load(2) && live==11 && !strcmp(bank_name(1),"second"));
    for (int i=0;i<16;i++) {
        restore();
        flash[5].bytes[i]^=1;
        refused();
    }
    restore(); flash[1].bytes[BANK_HEAD+4]=3; refused();
    restore(); flash[5].len++; refused();
    restore(); flash[1].len=0; flash[4].len=1; refused();
    restore(); flash[8]=flash[3];
    assert(bank_load(0) && live==11);
    restore(); flash[8].bytes[8]^=1; flash[8].bytes[12]^=1;
    assert(bank_load(0) && live==11);
    puts("bank: bounds, scan, wear, upgrade, full, cuts, readback, fallback, retry and format guards passed");
}
