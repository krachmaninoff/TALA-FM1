/* Foreground only. Long gestures consume their short action. Flash commands
   are deferred until app_frame: input may also run during a display DMA. */
#include "bank.h"
static TalaMenu tala_menu;
static int tala_backup_busy, tala_pending;
static uint32_t tala_confirm_at;
static uint32_t tala_forwarded, tala_transport;
static unsigned tala_audition_epoch;
enum { TALA_PLAY=1u<<B_PLAY, TALA_REC=1u<<B_REC, TALA_CHORD=TALA_PLAY|TALA_REC };
typedef struct { uint32_t since; int active; } TalaHold;
static TalaHold tala_save_hold,tala_lfo_hold,tala_edit_hold,tala_arp_hold;

static int tala_hold(TalaHold *h,uint32_t mask,int bit,uint32_t now)
{
    uint32_t b=1u<<bit;
    if ((mask&b) && !(tala_buttons&b)) *h=(TalaHold){now,1};
    if (!h->active) return 0;
    if (now-h->since>=600) { h->active=0; return 2; }
    if (!(mask&b)) { h->active=0; return 1; }
    return 0;
}

static void tala_cancel_holds(void)
{
    tala_save_hold.active=tala_lfo_hold.active=0;
    tala_edit_hold.active=tala_arp_hold.active=0;
}

static void tala_close_menu(void)
{
    tala_menu=(TalaMenu){0};
    tala_cancel_holds();
    tala_pending=0;
}

static int tala_queue_busy(void)
{
    const Ingress *q=&tala_rt.input;
    return q->head!=q->tail || q->request!=q->ack;
}

/* A queue panic flushes even an already admitted audition command. Never
   forward a menu attack until its replacement is ahead of it in the FIFO. */
static void tala_audition(uint32_t frame,int on)
{
    Ingress *q=&tala_rt.input;
    if (ingress_control(q,frame,T_AUDITION,on ? 1 : -1)) tala_audition_epoch=q->request;
    else {
        app_panic();
        tala_transport=TALA_CHORD;
    }
}

static void tala_names(void)
{
    TalaMenu *m=&tala_menu;
    m->pos=0;
    for (int i=0;i<3;i++) {
        const char *name=bank_name(i);
        int j=0;
        if (name) while (j<T_NAME_LEN && name[j]) { m->saved[i][j]=name[j]; ++j; }
        m->saved[i][j]=0;
    }
    int j=0;
    const char *name=m->saved[m->slot];
    while (j<T_NAME_LEN && name[j]) { m->name[j]=name[j]; ++j; }
    while (j<T_NAME_LEN) m->name[j++]=' ';
    m->name[j]=0;
}

static int tala_wrap(int i,int delta,int count) { return (i+delta%count+count)%count; }

static void tala_menu_turn(int role,int delta,uint32_t frame)
{
    static const char chars[]=" ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-";
    TalaMenu *m=&tala_menu;
    m->confirm=m->message=0;
    if (m->page==8) {
        if (role==EN_K4) m->slot=tala_wrap(m->slot,delta,2);
        else if (role>=EN_K1 && role<=EN_K3)
            ingress_control(&tala_rt.input,frame,T_GRID+role-EN_K1,delta);
    } else if (m->page>=5 && m->page<=7) {
        if (role==EN_SELECT) m->page=5+tala_wrap(m->page-5,delta,3);
        else if (role==EN_ALGO || role==EN_PRESET)
            ingress_control(&tala_rt.input,frame,role==EN_ALGO ? T_TUNE : T_VOICE,delta);
        else if (role>=EN_K1 && role<=EN_K4)
            ingress_control(&tala_rt.input,frame,T_MIX1+4*(m->page-5)+role-EN_K1,delta);
    } else if (role==EN_SELECT && m->page>=2 && m->page<=4) {
        m->slot=tala_wrap(m->slot,delta,m->page==2 ? 3 : 4);
        if (m->page==2) tala_names();
    } else if (m->page==2) {
        if (role==EN_K1) m->pos=tala_wrap(m->pos,delta,T_NAME_LEN);
        if (role==EN_K2) {
            int i=0;
            while (chars[i] && chars[i]!=m->name[m->pos]) ++i;
            m->name[m->pos]=chars[tala_wrap(i,delta,sizeof chars-1)];
        }
    }
}

/* Check after scanning knobs: a turn in the confirming poll must never
   erase either the old or the newly selected lane. */
static void tala_erase(uint32_t now)
{
    TalaMenu *m=&tala_menu;
    int confirmed=m->confirm==3 && now-tala_confirm_at<=3500;
    m->confirm=0;
    if (tala_backup_busy || tala_queue_busy()) { m->message=8; return; }
    if (runtime_read(&tala_rt)->view.running) { m->message=4; return; }
    if (!confirmed) {
        m->message=0;
        m->confirm=3;
        tala_confirm_at=now;
    } else {
        Ingress *q=&tala_rt.input;
        m->message=ingress_control(q,ingress_frame(q),T_ERASE,m->slot+1) ? 9 : 8;
    }
}

static void tala_menu_input(uint32_t held,uint32_t down,uint32_t frame,int compose)
{
    TalaMenu *m=&tala_menu;
    Ingress *q=&tala_rt.input;
    uint32_t now=plat_ms();
    if (m->page && (down&(1u<<B_HOME))) { tala_close_menu(); return; }
    if (m->page>=2) {
        if (tala_pending) return;
        if (now-tala_confirm_at>3500) m->confirm=0;
        if (down&TALA_PLAY) {
            if ((m->page>=5 && m->page<=7) || runtime_read(&tala_rt)->view.running)
                ingress_control(q,frame,T_PLAY,1);
            m->confirm=m->message=0;
            return;
        }
    }
    if (m->page==8) {
        if (runtime_read(&tala_rt)->view.running) m->confirm=0;
        return;
    }
    if (m->page>=5 && m->page<=7) {
        if (down&(1u<<B_EDIT)) ingress_control(q,frame,T_INTERVAL,1);
        if (down&(1u<<B_ARP)) ingress_control(q,frame,T_DRONE,1);
        return;
    }
    if (m->page>=2 && m->page<=4) {
        if (down&(1u<<B_EDIT)) {
            m->page=m->page==4 ? 2 : m->page+1;
            m->slot=m->confirm=m->message=0;
            if (m->page==2) tala_names();
        } else if (down&((1u<<B_SAVE)|(1u<<B_SEL))) {
            int save=!!(down&(1u<<B_SAVE));
            m->message=0;
            if (m->page==3) {
                int ok=ingress_control(q,frame,save ? T_PIN : T_RECALL,m->slot+1);
                m->message=ok ? (save ? 5 : 6) : 2;
            } else if (m->page==4 && save) m->confirm=0;
            else if (!save && m->page==2 && !bank_name(m->slot)) {m->confirm=0; m->message=3;}
            else if (m->confirm!=(save?1:2)) {
                m->confirm=save?1:2;
                tala_confirm_at=now;
            } else {
                tala_pending=m->confirm;
                m->confirm=0;
            }
        }
        return;
    }
    int a=tala_hold(&tala_save_hold,held,B_SAVE,now);
    int b=tala_hold(&tala_lfo_hold,held,B_LFO,now);
    int arp=tala_hold(&tala_arp_hold,held,B_ARP,now);
    int edit=0;
    if (!m->page && compose) edit=tala_hold(&tala_edit_hold,held,B_EDIT,now);
    else tala_edit_hold.active=0;
    if (a==2 || b==2 || arp==2 || edit==2) {
        int expr=m->page==1;
        tala_close_menu();
        ingress_control(q,frame,T_DISMISS,1);
        if (a==2) {
            m->page=2;
            int last=bank_last();
            m->slot=last<0 ? 0 : last;
            tala_names();
        } else if (b==2) m->page=expr ? 0 : 1;
        else m->page=edit==2 ? 8 : 5;
        return;
    }
    if (arp==1) ingress_control(q,frame,T_DRONE,1);
    if (m->page==1) {
        if (b==1) tala_close_menu();
    } else {
        if (edit==1 || (!compose && (down&(1u<<B_EDIT)))) ingress_control(q,frame,T_SCALE_BANK,1);
        if (a==1) ingress_control(q,frame,T_UNDO,1);
        if (b==1) ingress_control(q,frame,T_MOTION,1);
    }
}

/* No render can already be in progress on the single core. Interrupts stay
   enabled for the long operation, with app_render producing silence. */
static void tala_exclusive(int on)
{
#ifndef PLAT_HOST
    uint32_t flags=irq_save();
    tala_muting=on;
    if (on) audio_silence();
    irq_restore(flags);
#else
    (void)on;
#endif
}

static void tala_menu_commit(void)
{
    int op=tala_pending;
    if (!op) return;
    tala_pending=0;
    TalaMenu *m=&tala_menu;
    if (tala_backup_busy || tala_queue_busy()) {m->message=8;return;}
    if (runtime_read(&tala_rt)->view.running) {m->message=4;return;}
    if (tala_panel.held || !tala_can_save()) {m->message=7;return;}
    tala_exclusive(1);
    if (op==1) {
        int i=0;
        while (i<T_NAME_LEN && m->name[i]==' ') ++i;
        if (i==T_NAME_LEN) {
            const char base[]="SESSION 1";
            for (int j=0;j<9;j++) m->name[j]=base[j];
            m->name[8]+=m->slot;
        }
        m->message=bank_save(m->slot,m->name) ? 1 : 2;
        if (m->message==1) tala_names();
    } else if (m->page==4) {
        tala_factory(m->slot);
        m->message=6;
    } else m->message=bank_load(m->slot) ? 6 : 2;
    tala_exclusive(0);
    /* Successful loads and factory recall silence the engine like panic. */
    if (m->message==6) tala_audition(ingress_frame(&tala_rt.input),1);
}

static void tala_boot_session(void)
{
    tala_close_menu();
    tala_forwarded=0;
    tala_transport=0;
    bank_scan();
    int slot=bank_last();
    if (slot>=0 && bank_load(slot)) tala_resume_silent();
}

int app_backup_playing(void)
{
    return tala_transport || tala_pending || tala_queue_busy() ||
           runtime_read(&tala_rt)->view.rec>=T_ARM || !tala_can_save();
}
void app_backup_flush(void) { /* Only explicit saves are part of a backup. */ }
void app_backup_hold(int on) { tala_backup_busy=on; }
void app_backup_restored(void)
{
    tala_exclusive(1);
    tala_boot_session();
    tala_exclusive(0);
}
