/* Standalone host test: cc -std=c99 -Wall -Wextra -Werror tests/gestures.c
   Exercise the foreground at the ingress boundary, without a board or DSP. */
#include <assert.h>
#include <stdio.h>
#include "../src/runtime.h"

#define PLAT_HOST 1
#define TALA_BANK_H
#define NKEYS 27
#define BIT(k) (1u<<(k))
enum { B_FX,B_SEL,B_ENV,B_LFO,B_EDIT,B_GLO,B_HOME,B_SAVE,B_ARP,B_SEQ,B_PLAY,B_REC,B_OCTDN,B_OCTUP };
enum { EN_SELECT,EN_ALGO,EN_PRESET,EN_K1,EN_K2,EN_K3,EN_K4,NE };
static uint32_t now,keys,tala_buttons;
static int turns[NE],panics,attacks,releases,midi,audition,refuse;
static TalaRuntime tala_rt;
static TalaView *const view=&tala_rt.slots[0].view;
static Ingress *const queue=&tala_rt.input;
static uint32_t plat_ms(void) { return now; }
static int plat_enc(int i) { int d=turns[i]; turns[i]=0; return d; }
static uint32_t plat_remote_keys(void) { return keys; }
static uint32_t plat_keys(void) { return 0; }
static uint32_t plat_analog_mask(void) { return 0; }
typedef struct { int key,type,vel; } touch_ev_t;
enum { TOUCH_PRESS };
static int touch_take(touch_ev_t *e) { (void)e; return 0; }
static void touch_update(void) {}
static int touch_vel_contact(int k) { (void)k; return 0; }
#include "../platform/device/panel.h"
static TalaPanel tala_panel;

static void bank_scan(void) {}
static int bank_last(void) { return -1; }
static int bank_load(int i) { (void)i; return 0; }
static const char *bank_name(int i) { (void)i; return NULL; }
static int bank_save(int i,const char *name) { (void)i; (void)name; assert(0); return 0; }
void tala_factory(int i) { (void)i; assert(0); }
void tala_resume_silent(void) {}
int tala_can_save(void) { return !view->running; }
const TalaSnapshot *runtime_read(TalaRuntime *r) { return r->slots; }
uint32_t ingress_frame(const Ingress *q) { return q->cursor; }
bool ingress_control(Ingress *q,uint32_t frame,int op,int d)
{
    assert(frame==q->cursor && d && q->head<INGRESS_CAPACITY);
    if (refuse) return false;
    q->slots[q->head++]=(IngressCommand){.code=op,.delta=d};
    if (op==T_AUDITION) audition=d>0;
    return true;
}
bool ingress_key(Ingress *q,uint32_t frame,int key,int vel)
{
    assert(frame==q->cursor && key==53);
    if (vel) ++attacks;
    else ++releases;
    return true;
}
bool ingress_midi(Ingress *q,uint32_t frame,uint32_t us,int port,int status,int a,int b)
{
    (void)us; (void)port; (void)a; (void)b;
    assert(frame==q->cursor);
    if (status==0xff) audition=0;
    ++midi;
    return true;
}
static void app_panic(void);
#include "../platform/device/menu.h"
static void app_panic(void)
{
    ++panics;
    audition=0;
    tala_close_menu();
    queue->tail=queue->head;
}
#include "../platform/device/gestures.h"

static void poll(uint32_t mask)
{
    if (tala_gestures(mask,ingress_frame(queue))) tala_audition(ingress_frame(queue),0);
}
static void tap(int button) { poll(BIT(button)); poll(0); }
static void turn(int i,int delta) { turns[i]=delta; poll(0); }
static void expect(int op,int d)
{
    assert(queue->tail<queue->head);
    const IngressCommand *c=&queue->slots[queue->tail++];
    assert(c->code==op && c->delta==d);
}
static void open_page(int button,int page)
{
    poll(BIT(button)); now+=599; poll(BIT(button));
    assert(!tala_menu.page && !tala_queue_busy());
    ++now; poll(BIT(button)); poll(0);
    expect(T_DISMISS,1); expect(T_AUDITION,1);
    assert(tala_menu.page==page && !tala_queue_busy());
}
static void close_page(void)
{
    tap(B_HOME); expect(T_AUDITION,-1);
    assert(!tala_menu.page && !tala_queue_busy());
}

int main(void)
{
    tala_boot_session();
    tap(B_REC); assert(panics==1);
    tap(B_PLAY); expect(T_PLAY,1);
    tap(B_EDIT); expect(T_SCALE_BANK,1);
    view->mode=T_COMPOSE;
    for (int running=0;running<=1;running++) {
        view->running=running;
        poll(TALA_REC); assert(!tala_queue_busy() && app_backup_playing());
        poll(0); expect(T_RECORD,1);
        tap(B_REC); expect(T_RECORD,1);
        poll(TALA_PLAY); assert(!tala_queue_busy());
        poll(0); expect(T_PLAY,1);
    }
    view->rec=T_ARM;
    assert(tala_lights(0,0)==TALA_CHORD && tala_lights(TALA_REC,256)==TALA_PLAY);
    view->running=0; assert(app_backup_playing());
    for (int state=T_REC;state<=T_DUB;state++) {
        view->rec=state; assert(tala_lights(TALA_PLAY,256)==TALA_REC);
    }
    view->rec=T_STEP; assert(!app_backup_playing());
    assert(tala_lights(TALA_CHORD|BIT(B_ENV),0)==BIT(B_ENV));

    for (int i=0;i<2;i++) {
        uint32_t first=i ? TALA_PLAY : TALA_REC;
        unsigned before=queue->head;
        poll(BIT(B_SAVE)|BIT(B_EDIT));
        keys=1; turns[EN_K1]=1; poll(first|BIT(B_SEL));
        now+=800; poll(first);
        tala_input_midi(queue,0,0,0x90,60,90);
        tala_input_midi(queue,0,0,0xe0,0,65);
        tala_input_midi(queue,0,0,0x80,60,0);
        tala_input_midi(queue,0,0,0xf8,0,0);
        assert(midi==2*(i+1) && !attacks && queue->head==before);
        poll(TALA_CHORD); poll(first); poll(TALA_CHORD); poll(first^TALA_CHORD);
        poll(0); keys=0; poll(0);
        assert(panics==2+i && queue->head==before && !attacks);
    }
    poll(TALA_CHORD); poll(0); assert(panics==4);
    tap(B_REC); assert(app_backup_playing()); expect(T_RECORD,1);
    keys=1; poll(0); keys=0;
    int before=releases;
    poll(TALA_PLAY); poll(0);
    assert(attacks==1 && releases==before+1); expect(T_PLAY,1);
    poll(TALA_REC); tala_input_midi(queue,0,0,0xb0,120,0); poll(0);
    assert(!tala_queue_busy());

    now=UINT32_MAX-400;
    poll(BIT(B_EDIT)); now+=599; poll(0); expect(T_SCALE_BANK,1);
    open_page(B_EDIT,8);
    for (int k=0;k<3;k++) { turn(EN_K1+k,-2); expect(T_GRID+k,-2); }
    keys=1; poll(0); keys=0; poll(0); assert(attacks==1);
    view->running=1; tap(B_SEL); tap(B_SEL);
    assert(!tala_menu.confirm && tala_menu.message==4 && !tala_queue_busy());
    view->running=0; tap(B_SEL); assert(tala_menu.confirm==3);
    now+=3501; tap(B_SEL); assert(tala_menu.confirm==3 && !tala_queue_busy());
    turns[EN_K4]=1; tap(B_SEL);
    assert(tala_menu.slot==1 && !tala_menu.confirm && !tala_queue_busy());
    tap(B_SEL); now+=3500; tap(B_SEL); expect(T_ERASE,2);
    assert(tala_menu.message==9 && !tala_menu.confirm);
    turn(EN_K4,-1); tap(B_SEL); app_backup_hold(1); tap(B_SEL); app_backup_hold(0);
    assert(!tala_menu.confirm && tala_menu.message==8);
    tap(B_SEL); assert(ingress_control(queue,0,T_PLAY,1)); tap(B_SEL); expect(T_PLAY,1);
    assert(!tala_menu.confirm && !tala_queue_busy());
    tap(B_SEL); refuse=1; tap(B_SEL); refuse=0;
    assert(tala_menu.message!=9 && !tala_menu.confirm);
    tap(B_SEL); tap(B_SEL); expect(T_ERASE,1); close_page();

    tap(B_ARP); expect(T_DRONE,1);
    open_page(B_ARP,5);
    for (int p=5;p<=7;p++) {
        assert(tala_menu.page==p);
        for (int k=0;k<4;k++) { turn(EN_K1+k,3); expect(T_MIX1+4*(p-5)+k,3); }
        turn(EN_SELECT,1);
    }
    assert(tala_menu.page==5);
    tap(B_EDIT); expect(T_INTERVAL,1);
    turn(EN_ALGO,-3); expect(T_TUNE,-3);
    turn(EN_PRESET,2); expect(T_VOICE,2);
    tala_input_midi(queue,0,0,0xff,0,0); expect(T_AUDITION,1);
    queue->request++; queue->ack++; audition=0;
    keys=1; poll(0); expect(T_AUDITION,1); assert(audition && attacks==2);
    close_page(); assert(!audition && attacks==2); keys=0; poll(0);
    open_page(B_LFO,1); turn(EN_K1,1); expect(T_ARTICULATION,1); close_page();
    open_page(B_SAVE,2);
    for (int i=0;i<3;i++) { tap(B_EDIT); assert(tala_menu.page==2+(i+1)%3); }
    tap(B_SAVE); tap(B_SAVE); assert(tala_pending);
    poll(TALA_CHORD); tala_menu_commit(); poll(0);
    assert(!tala_pending && !tala_menu.page && panics==5);
    open_page(B_ARP,5); tap(B_REC);
    assert(panics==6 && !tala_menu.page && !audition);
    refuse=1; tap(B_REC); refuse=0;
    assert(panics==7 && !tala_queue_busy());
    poll(0); assert(!app_backup_playing());
    puts("Gestures: transport, chord interlock, LEDs, menu routing, audition and guarded erase passed");
}
