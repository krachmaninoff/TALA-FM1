#ifndef TALA_FM1_APP_H
#define TALA_FM1_APP_H

#include <stdint.h>
#include "plat.h"

#define APP_NAME "TALA"
#define APP_SPLASH_RGB RGB(255, 184, 84)
#ifndef PLAT_HOST
#define APP_SPLASH
void app_splash(void);
#endif
#define APP_BLOCK 256u
#define APP_TOUCH

#if FM1B_WIFI_OWN
#define APP_WIFI_STORE
uint8_t *app_wifi_store(void);
void app_wifi_store_dirty(void);
#endif
#if FM1B_BLE || FM1B_WIFI_OWN
#define APP_BLE_AT_BOOT 0
#define APP_BLE_STORE
#endif

/* Preserve the calibration's id and address. Each object owns two sectors. */
enum { OBJ_PANEL, OBJ_BANK0, OBJ_NOBJ=OBJ_BANK0+30 };
#define TALA_PAIR(i) (0x97000u+0x2000u*(i))
#define TALA_BANK_MAP(i) TALA_PAIR(i), TALA_PAIR(i+1), TALA_PAIR(i+2), TALA_PAIR(i+3), TALA_PAIR(i+4)
#define APP_STORE_MAP {0xDC000u, TALA_BANK_MAP(0), TALA_BANK_MAP(5), TALA_BANK_MAP(10), \
                      TALA_BANK_MAP(15), TALA_BANK_MAP(20), TALA_BANK_MAP(25)}
_Static_assert(TALA_PAIR(0)>=PLAT_DATA_LO && TALA_PAIR(30)<=0xDC000u && 0xDE000u<=PLAT_DATA_HI,
               "session pairs must fit below panel calibration");
#define APP_BACKUP_OBJS {1,2,3,4,5, 6,7,8,9,10, 11,12,13,14,15, \
                         16,17,18,19,20, 21,22,23,24,25, 26,27,28,29,30}
#define APP_BACKUP_MAGIC 0x414C4154u
#define APP_BACKUP_VERSION 1u
#define APP_BACKUP_WHAT "replaces all sessions"
#define APP_BACKUP_BUF tala_bank_block
int app_backup_playing(void);
void app_backup_flush(void);
void app_backup_hold(int on);
void app_backup_restored(void);

void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);

#ifdef PLAT_HOST
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
#endif

#endif
