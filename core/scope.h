#ifndef SCOPE_H
#define SCOPE_H
#include <stdint.h>
typedef struct { float note, vol, pan; uint8_t trg, fx, par, ins; } ChanInfo;
typedef struct {
    float wave[576][2];             /* currently audible samples */
    int rate, nch, playing;         /* nch 0 = not a tracker module */
    ChanInfo ch[64];
    double dt;                      /* seconds since last frame */
} ScopeIn;
/* code: init, frame, beat, point. Returns 0 and fills err (section, line, text) on failure; the old program keeps running. */
int  scope_set(const char *const code[4], char *err, int cap);
/* same, but keep=1 carries the variables of the running program over, so editing does not restart the picture */
int  scope_edit(const char *const code[4], char *err, int cap, int keep);
extern int ex_errpos;               /* byte offset of the last error inside its section */
double scope_var(const char *name);
void scope_frame(uint32_t *px, int w, int h, const ScopeIn *in);   /* 0xAABBGGRR */
#endif
