/* Host only: zig cc -Ibuild/fm1-base/include tests/radio.c (also -DPLAT_WEB
   or -DTEST_NO_RADIO). No stack, hardware, socket or file operations. */
#undef NDEBUG
#include <assert.h>
#include <limits.h>
#include <string.h>
#if !defined(PLAT_WEB) && !defined(TEST_NO_RADIO)
#define FM1B_WIFI 1
#define FM1B_WIFI_OWN 1
#define FM1B_WIFI_AP 1
#define FM1B_BLE 1
/* Reproduce the unity build's existing private name. */
static void radio_begin(const char *msg) { (void)msg; }
static void (*const base_begin)(const char *)=radio_begin;
#else
#define PLAT_HOST 1
#endif
#include "../platform/device/app.h"
#include "../src/ensemble_link.h"
#include "../platform/device/radio.h"

static uint32_t now,peer;
static int sent,received;
static uint8_t bytes[BAND_MTU];
uint32_t plat_ms(void) { return now; }
uint32_t plat_ticks24(void) { return now*24000u; }
static void band_receive(uint32_t ip,const uint8_t *d,unsigned n)
{
    assert(d==bytes && n==sizeof bytes);
    peer=ip; received++;
}

#ifdef PLAT_WEB
void band_web_send(uint32_t ip,const uint8_t *d,unsigned n)
{
    assert(d==bytes && n==sizeof bytes);
    peer=ip; sent++;
}
#elif !defined(TEST_NO_RADIO)
_Static_assert(!APP_BLE_AT_BOOT,"advertising at boot");
static int disabled,ap,sta,mode,busy,joins,closed,scans,malformed;
static uint32_t client;
static void (*rx)(void *,uint32_t,uint16_t,const uint8_t *,uint32_t,int64_t);
static struct plat_wifi_ap table[]={
    {.sec=PLAT_WIFI_SEC_OPEN,.ssid_len=9,.ssid="TALA-AAAA"},
    {.sec=PLAT_WIFI_SEC_PSK,.ssid_len=33,.ssid="TALA-BBBB"},
    {.sec=PLAT_WIFI_SEC_PSK,.ssid_len=9,.ssid="TALA-\001CCC"},
    {.sec=PLAT_WIFI_SEC_PSK,.ssid_len=9,.ssid="TALA-DEAD"},
    {.sec=PLAT_WIFI_SEC_PSK,.ssid_len=9,.ssid="TALA-CAFE"}
};
void plat_ble_enable(int on) { assert(!on); disabled++; }
void plat_wifi_mode(int m) { assert(!m || (disabled && m==WIFI_MODE_MAN)); mode=m; }
int plat_wifi_ap_default_key(char *out)
{
    assert(disabled && !mode && !app_wifi_store()[0]);
    memset(out,'b',12); out[12]=0;
    if (malformed) out[10]=0;
    memcpy(app_wifi_store(),out,13); app_wifi_store_dirty();
    return 1;
}
void plat_wifi_ap_forget(void) { memset(app_wifi_store(),0,13); }
int plat_wifi_ap_start(const uint8_t *s,uint32_t len,const char *k,int ch)
{
    assert(!mode && len==9 && !memcmp(s,"TALA-",5) && !memcmp(k,s,len) && !strcmp(k+len,"bbbb") && ch==6);
    ap=WIFI_AP_STARTING; return 0;
}
void plat_wifi_ap_stop(void) { ap=WIFI_AP_OFF; }
int plat_wifi_ap_state(void) { return ap; }
int plat_wifi_ap_client(int i,uint8_t mac[6],uint32_t *ip)
{
    (void)mac; assert(i>=0 && i<4); *ip=client; return i==3;
}
int plat_wifi_state(void) { return sta; }
void plat_wifi_leave(void) { sta=WIFI_OFF; }
int plat_wifi_scan(void) { assert(sta==WIFI_ON && mode==WIFI_MODE_MAN); scans++; return 0; }
uint32_t plat_wifi_scans(void) { return (uint32_t)scans; }
int plat_wifi_found_ap(int i,struct plat_wifi_ap *a)
{
    if ((unsigned)i>=sizeof table/sizeof *table) return 0;
    *a=table[i]; return 1;
}
int plat_wifi_join_ssid(const uint8_t *s,uint32_t len,const char *key)
{
    assert(len==9 && !memcmp(s,table[4].ssid,len) && !strcmp(key,"TALA-CAFEbcd9"));
    joins++; sta=WIFI_JOINING; return 0;
}
int plat_wifi_joining(struct plat_wifi_ap *a) { *a=table[4]; return 1; }
void plat_wifi_forget(int slot) { assert(!slot); }
int plat_net_udp_open(uint16_t port,void (*cb)(void *,uint32_t,uint16_t,const uint8_t *,uint32_t,int64_t),void *ctx)
{
    assert(!rx && port==42716 && !ctx);
    if (busy) return -1;
    rx=cb; return 0;
}
void plat_net_udp_close(uint16_t port) { assert(port==42716 && rx); rx=0; closed++; }
int plat_net_udp_send(uint16_t src,uint32_t ip,uint16_t dst,const void *d,uint32_t n)
{
    assert(rx && src==42716 && dst==src && d==bytes && n==sizeof bytes);
    sent++; peer=ip; return 0;
}
#endif

int main(void)
{
    BandPanel p={0};
    radio_init(); radio_poll(&p); radio_ok(&p); radio_turn(&p,EN_SELECT,1);
    radio_send(0,bytes,sizeof bytes);
    assert(!p.network && !sent && !received);
    uint32_t id=radio_nonce(); assert(id && id!=radio_nonce());
#ifdef PLAT_WEB
    radio_begin(&p,BAND_HOST); assert(p.network==5);
    radio_send(0,bytes,sizeof bytes); radio_send(2,bytes,sizeof bytes+1);
    radio_send(2,bytes,sizeof bytes); assert(sent==1 && peer==2);
    radio_begin(&p,BAND_GUEST); assert(p.network==5);
    radio_send(0,bytes,sizeof bytes); assert(sent==2 && !peer);
#elif defined(TEST_NO_RADIO)
    radio_begin(&p,BAND_HOST); assert(p.network==6);
    radio_begin(&p,BAND_GUEST); assert(p.network==6);
#else
    (void)base_begin;
    assert(!disabled && !mode && !rx && !ap && !scans);
    struct plat_ble_rec rec={0}; assert(!app_ble_save(&rec) && !app_ble_load(&rec));
    radio_begin(&p,BAND_HOST); radio_poll(&p);
    assert(!rx && p.network==4 && !p.show_key && !app_wifi_store()[0]);
    ap=WIFI_AP_UP; radio_poll(&p); assert(rx && p.network==5);
    radio_ok(&p); assert(p.show_key);
    client=0xc0a80402u;
    radio_send(0,bytes,1); radio_send(client+1,bytes,1); radio_send(client,0,1);
    radio_send(client,bytes,0); radio_send(client,bytes,257); assert(!sent);
    radio_send(client,bytes,256); assert(sent==1 && peer==client);
    rx(0,client+1,42716,bytes,256,0); rx(0,client,42715,bytes,256,0);
    rx(0,client,42716,0,256,0); rx(0,client,42716,bytes,257,0); rx(0,client,42716,bytes,0,0);
    assert(!received); rx(0,client,42716,bytes,256,0); assert(received==1 && peer==client);
    client=0; rx(0,0,42716,bytes,256,0); rx(0,peer,42716,bytes,256,0); assert(received==1);
    radio_begin(&p,BAND_GUEST); radio_poll(&p);
    assert(!rx && closed==1 && !ap && !p.pass[0] && !p.show_key && !scans && p.network==1);
    sta=WIFI_ON; radio_poll(&p); radio_poll(&p);
    assert(p.network==2 && !strcmp(p.ssid,"TALA-DEAD"));
    radio_turn(&p,EN_SELECT,INT_MAX); assert(!strcmp(p.ssid,"TALA-CAFE"));
    radio_ok(&p); assert(!joins && p.network==3 && !p.show_key);
    for (int i=0;i<4;i++) radio_turn(&p,EN_K1+i,i+1);
    radio_turn(&p,EN_SELECT,6); assert(!strcmp(p.pass,"bcde"));
    radio_turn(&p,EN_K4,-5); assert(!strcmp(p.pass,"bcd9"));
    radio_ok(&p); assert(joins==1 && p.network==4);
    for (unsigned i=0;i<sizeof p.pass;i++) assert(!p.pass[i]);
    sta=WIFI_CONNECTED; radio_poll(&p); assert(rx && p.network==5);
    radio_send(1,bytes,256); radio_send(0,bytes,256); assert(sent==2 && peer==0xc0a80401u);
    rx(0,peer+1,42716,bytes,256,0); rx(0,peer,42716,bytes,256,0); assert(received==2 && !peer);
    app_wifi_store()[335]=42; sta=WIFI_FAILED; radio_poll(&p);
    assert(p.network==6 && !app_wifi_store()[335] && !rx && !mode && closed==2);
    busy=1; radio_begin(&p,BAND_HOST); ap=WIFI_AP_UP; radio_poll(&p);
    assert(p.network==6 && !ap && closed==2 && !p.pass[0]);
    malformed=1; radio_begin(&p,BAND_HOST); assert(p.network==6 && !p.pass[0]);
    now=UINT32_MAX-1; radio_begin(&p,BAND_GUEST); now+=30000; radio_poll(&p);
    assert(p.network==6 && !mode);
    radio_poll(&p); assert(p.network==6 && !mode && closed==2);
#endif
    radio_end(); assert(!p.network && !p.role && !p.pass[0]);
    return 0;
}
