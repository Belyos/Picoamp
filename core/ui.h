#ifndef UI_H
#define UI_H
#include <stdint.h>
#include <stddef.h>
/* callback takes ownership of data when it returns 1 or 2 (2 = stop) */
int zip_each(const uint8_t*d,size_t n,int(*cb)(void*,const char*name,uint8_t*data,size_t len),void*u);
#define UI_W 275
enum { EV_NONE, EV_PREV, EV_PLAY, EV_PAUSE, EV_STOP, EV_NEXT, EV_OPEN, EV_SHUF, EV_REP, EV_EQWIN, EV_PLWIN, EV_SEEK, EV_VOL, EV_BAL, EV_MENU, EV_EQ, EV_TIME, EV_VIS, EV_MIN, EV_CLOSE, EV_PRESET, EV_ADD, EV_LOGO };
typedef struct {
    int state;                      /* 0 stop 1 play 2 pause */
    int64_t pos, len;               /* ms */
    int kbps, khz, ch, shuffle, repeat, eqwin, plwin, eqon, remain, vis;
    float vol, bal, eq[11];         /* 0..1, -1..1, -12..12 dB, [0]=preamp */
    char title[400];
    float scroll, thumb; int still;            /* playlist scroll 0..1 */
    float wave[1024];               /* mono samples currently audible */
    int64_t now;                    /* ms clock */
    double val;                     /* payload of last event */
} UI;
extern UI ui;
int  skin_load(const uint8_t *zip,size_t n);        /* 0 = not a usable skin; NULL = built-in */
void ui_draw(uint32_t *px,int h);                   /* UI_W*h, 0xAABBGGRR */
int  ui_touch(int action,int x,int y,int h);        /* 0 down 1 up 2 move 3 cancel */
void ui_plrect(int h,int r[4]);                     /* text area */
uint32_t ui_plcolor(int i);                         /* 0 normal 1 current 2 bg 3 selected; 0xAARRGGBB */
#endif
