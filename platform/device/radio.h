/* Foreground only, including the own stack's UDP callback. The panel passed
   to radio_begin must remain live until radio_end. */
#ifndef TALA_RADIO_H
#define TALA_RADIO_H

/* device/unity.c already defines a private radio_begin(const char *). */
#if !defined(PLAT_HOST) && (FM1B_WIFI || FM1B_BLE)
#define radio_begin tala_radio_begin
#endif

#if defined(PLAT_WEB)
extern void band_web_send(uint32_t ip,const uint8_t *p,unsigned n);
#elif FM1B_WIFI_OWN && FM1B_WIFI_AP
#define TALA_RADIO_WIFI 1
#endif

#ifdef APP_WIFI_STORE
static uint8_t radio_store[PLAT_WIFI_STORE_SIZE];
uint8_t *app_wifi_store(void) { return radio_store; }
void app_wifi_store_dirty(void) {}
#endif
#ifdef APP_BLE_STORE
/* The radio needs the BLE stack, not advertising, pairing or saved bonds. */
int app_ble_load(struct plat_ble_rec *r) { (void)r; return 0; }
int app_ble_save(const struct plat_ble_rec *r) { (void)r; return 0; }
#endif

static void band_receive(uint32_t ip,const uint8_t *data,unsigned n);
static BandPanel *radio_panel;
static int radio_role;

static uint32_t radio_nonce(void)
{
    /* Public session identifiers only. Passwords come from the stack. */
    static uint32_t serial;
    serial+=0x9e3779b9u;
#if defined(PLAT_HOST) || defined(PLAT_WEB)
    uint32_t x=serial+plat_ms();
#else
    uint32_t x=serial+plat_ticks24();
#endif
    x^=x<<13; x^=x>>17; x^=x<<5;
    return x ? x : 1;
}

static void radio_wipe(void *data,unsigned n)
{
    volatile uint8_t *b=data;
    while (n--) *b++=0;
}

static void radio_clear(BandPanel *p)
{
    radio_wipe(p->pass,sizeof p->pass);
    radio_wipe(p->ssid,sizeof p->ssid);
    p->position=p->show_key=p->network=0;
}

#ifdef TALA_RADIO_WIFI
enum { RADIO_PORT=42716, RADIO_NAME=9, RADIO_KEY=4 };
#define RADIO_HOST_IP 0xC0A80401u
_Static_assert(PLAT_WIFI_AP_KEY_MAX==sizeof(((BandPanel *)0)->pass) && PLAT_WIFI_AP_KEY_MAX>RADIO_KEY,
               "keep the stack's complete output buffer, even for a shorter key");
static const char radio_letters[]="abcdefghjkmnpqrstuvwxyz23456789"; /* fm1-base wn_gen_chars */
static uint32_t radio_since,radio_sweep;
static int radio_scanning,radio_bound,radio_choice,radio_count;

static int radio_valid_key(const char *key,int length)
{
    for (int i=0;i<length;i++) {
        int j=0;
        while (radio_letters[j] && radio_letters[j]!=key[i]) ++j;
        if (!radio_letters[j]) return 0;
    }
    return !key[length];
}

/* WPA2 requires at least eight bytes. The network name is public; only
   the four fresh knob characters are secret. Keep this local to pairing. */
static int radio_connect(const BandPanel *p,int host)
{
    if (!radio_valid_key(p->pass,RADIO_KEY)) return -1;
    char password[RADIO_NAME+RADIO_KEY+1];
    __builtin_memcpy(password,p->ssid,RADIO_NAME);
    __builtin_memcpy(password+RADIO_NAME,p->pass,RADIO_KEY+1);
    const uint8_t *name=(const uint8_t *)p->ssid;
    int result=host ? plat_wifi_ap_start(name,RADIO_NAME,password,6) :
                      plat_wifi_join_ssid(name,RADIO_NAME,password);
    radio_wipe(password,sizeof password);
    return result;
}

static int radio_client(uint32_t ip)
{
    if (!ip) return 0;
    for (int i=0;i<4;i++) {
        uint32_t addr=0;
        if (plat_wifi_ap_client(i,0,&addr) && addr==ip) return 1;
    }
    return 0;
}

static void radio_rx(void *ctx,uint32_t ip,uint16_t port,const uint8_t *data,uint32_t n,int64_t at)
{
    (void)ctx; (void)at;
    if (!radio_bound || !data || !n || n>BAND_MTU || port!=RADIO_PORT) return;
    if (radio_role==BAND_HOST) {
        if (radio_client(ip)) band_receive(ip,data,n);
    } else if (ip==RADIO_HOST_IP) band_receive(0,data,n);
}

/* Only list WPA2 sessions with our exact printable name. Keep the platform's
   RSSI order and use its stable, single-sweep table instead of copying it. */
static int radio_select(BandPanel *p,int choice)
{
    struct plat_wifi_ap a;
    int count=0;
    for (int i=0;i<12 && plat_wifi_found_ap(i,&a);i++) {
        if (a.sec!=PLAT_WIFI_SEC_PSK || a.ssid_len!=RADIO_NAME ||
            __builtin_memcmp(a.ssid,"TALA-",5)) continue;
        int j=5;
        for (;j<RADIO_NAME;j++) {
            int c=a.ssid[j];
            if (!(c>='0' && c<='9') && !(c>='A' && c<='F')) break;
        }
        if (j!=RADIO_NAME) continue;
        if (count++==choice) {
            __builtin_memcpy(p->ssid,a.ssid,RADIO_NAME);
            p->ssid[RADIO_NAME]=0;
        }
    }
    return count;
}

static int radio_wrap(int pos,int delta,int n)
{
    return (pos+n+delta%n)%n;
}
#endif

#ifdef TALA_RADIO_WIFI
static void radio_stop(void)
{
    if (radio_bound) {
        radio_bound=0;
        plat_net_udp_close(RADIO_PORT);
    }
    if (radio_role==BAND_HOST) plat_wifi_ap_stop();
    else if (plat_wifi_state()!=WIFI_STARTING) plat_wifi_leave();
    plat_wifi_mode(WIFI_MODE_OFF);
    radio_wipe(radio_store,sizeof radio_store);
    radio_role=BAND_OFF;
}

static void radio_error(BandPanel *p)
{
    radio_stop();
    radio_clear(p);
    p->network=6;
}
#endif

static void radio_end(void)
{
    if (!radio_panel) return;
#ifdef TALA_RADIO_WIFI
    if (radio_role!=BAND_OFF) radio_stop();
#endif
    radio_clear(radio_panel);
    radio_panel->role=radio_role=BAND_OFF;
    radio_panel=0;
}

static void radio_init(void)
{
    (void)band_receive;
    radio_end(); /* cold boot: zero-initialised OFF; no radio calls */
}

static void radio_begin(BandPanel *p,int role)
{
    radio_end();
    radio_clear(p);
    p->role=BAND_OFF;
    if (role!=BAND_HOST && role!=BAND_GUEST) return;
    radio_panel=p;
    p->role=radio_role=role;
#ifdef PLAT_WEB
    p->network=5;
#elif defined(TALA_RADIO_WIFI)
    plat_ble_enable(0); /* inhibit advertising when Wi-Fi starts the shared radio */
    radio_since=plat_ms();
    if (role==BAND_HOST) {
        uint32_t id=radio_nonce();
        __builtin_memcpy(p->ssid,"TALA-",5);
        for (int i=5;i<RADIO_NAME;i++,id>>=4) p->ssid[i]="0123456789ABCDEF"[id&15];
        p->network=4;
        /* One-shot AP, not MODE AP. Drop the generator's saved copy now. */
        int ok=plat_wifi_ap_default_key(p->pass);
        plat_wifi_ap_forget();
        if (!ok || !radio_valid_key(p->pass,PLAT_WIFI_AP_KEY_MAX-1)) {radio_error(p);return;}
        /* One stack-generated character per physical knob. */
        radio_wipe(p->pass+RADIO_KEY,sizeof p->pass-RADIO_KEY);
        if (radio_connect(p,1)) radio_error(p);
    } else {
        p->network=1;
        radio_scanning=0;
        plat_wifi_mode(WIFI_MODE_MAN);
    }
#else
    p->network=6;
#endif
}

static void radio_turn(BandPanel *p,int encoder,int delta)
{
#ifdef TALA_RADIO_WIFI
    if (p!=radio_panel || !delta || radio_role!=BAND_GUEST) return;
    if (p->network==2 && encoder==EN_SELECT && radio_count) {
        radio_choice=radio_wrap(radio_choice,delta,radio_count);
        radio_select(p,radio_choice);
    } else if (p->network==3) {
        if (encoder>=EN_K1 && encoder<=EN_K4) {
            char *c=p->pass+(encoder-EN_K1);
            int i=0;
            while (radio_letters[i] && radio_letters[i]!=*c) i++;
            *c=radio_letters[radio_wrap(i,delta,sizeof radio_letters-1)];
        }
    }
#else
    (void)p; (void)encoder; (void)delta;
#endif
}

static void radio_ok(BandPanel *p)
{
#ifdef TALA_RADIO_WIFI
    if (p!=radio_panel || !radio_role) return;
    if (radio_role==BAND_HOST) {
        if (p->network==5) p->show_key=!p->show_key;
    } else if (p->network==2) {
        for (int i=0;i<RADIO_KEY;i++) p->pass[i]=radio_letters[0];
        p->position=0;p->network=3;
    } else if (p->network==3) {
        p->show_key=0;
        if (radio_connect(p,0)) {
            radio_error(p);
            return;
        }
        radio_wipe(p->pass,sizeof p->pass); /* join copied the request */
        radio_since=plat_ms();
        p->network=4;
    }
#else
    (void)p;
#endif
}

static void radio_poll(BandPanel *p)
{
#ifdef TALA_RADIO_WIFI
    if (p!=radio_panel || !radio_role) return;
    int up;
    if (radio_role==BAND_HOST) {
        int state=plat_wifi_ap_state();
        if (state!=WIFI_AP_STARTING && state!=WIFI_AP_UP) { radio_error(p); return; }
        up=state==WIFI_AP_UP;
    } else {
        int state=plat_wifi_state();
        if (state==WIFI_FAILED) { radio_error(p); return; }
        if (p->network==2 || p->network==3) return;
        if (p->network==1 && state==WIFI_ON) {
            /* The manager resets the sweep counter while starting. */
            if (!radio_scanning) {
                radio_sweep=plat_wifi_scans();
                radio_scanning=plat_wifi_scan()==0;
            } else if (plat_wifi_scans()!=radio_sweep) {
                radio_choice=0;
                radio_count=radio_select(p,0);
                if (radio_count) p->network=2;
                else radio_error(p);
                return;
            }
        }
        up=p->network!=1 && state==WIFI_CONNECTED;
    }
    if (!up) {
        if (radio_bound || plat_ms()-radio_since>=20000u) radio_error(p);
    } else if (!radio_bound) {
        if (radio_role==BAND_GUEST) {
            struct plat_wifi_ap ap;
            if (!plat_wifi_joining(&ap) || ap.sec!=PLAT_WIFI_SEC_PSK || ap.ssid_len!=RADIO_NAME ||
                __builtin_memcmp(ap.ssid,p->ssid,RADIO_NAME)) { radio_error(p); return; }
            plat_wifi_forget(0); /* discard the cached PMK without leaving */
        }
        if (plat_net_udp_open(RADIO_PORT,radio_rx,0)) { radio_error(p); return; }
        radio_bound=1;
        p->network=5;
    }
#else
    (void)p;
#endif
}

static void radio_send(uint32_t ip,const uint8_t *data,unsigned n)
{
    if (!radio_panel || radio_panel->network!=5 || !data || !n || n>BAND_MTU ||
        (radio_role==BAND_HOST)!=(ip!=0)) return;
#ifdef PLAT_WEB
    band_web_send(ip,data,n);
#elif defined(TALA_RADIO_WIFI)
    if (radio_bound && (!ip || radio_client(ip)))
        plat_net_udp_send(RADIO_PORT,ip ? ip : RADIO_HOST_IP,RADIO_PORT,data,n);
#endif
}
#endif
