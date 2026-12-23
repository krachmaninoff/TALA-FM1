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

/* Only fm1-base owns persistent state: the unit's panel calibration. */
enum { OBJ_PANEL, OBJ_NOBJ };
#define APP_STORE_MAP {0xDC000u}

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
