#ifndef AVS_H
#define AVS_H
#include <stddef.h>
#include "scope.h"
typedef struct Avs Avs;
/* Loads a Winamp AVS preset. NULL = not a preset (or out of memory). report gets one line per problem:
   "unsupported: NAME" for each skipped effect kind, "code: NAME: section:line: text" for code that does not compile. */
Avs *avs_load(const uint8_t *d, size_t n, char *report, int cap);
/* Replaces a running preset by an edited version without restarting the picture. want = number of the effect being worked on, counting every
   effect in file order from 1; err gets the first error of its code (position in ex_errpos). keep=0 runs its init code again. Never fails: returns the old one at worst. */
Avs *avs_edit(Avs *old, const uint8_t *d, size_t n, int want, int keep, char *err, int cap);
double avs_var(Avs*, const char *name);                                /* variable of that effect */
void avs_frame(Avs*, uint32_t *px, int w, int h, const ScopeIn *in);   /* 0xAABBGGRR; call once per displayed frame */
void avs_free(Avs*);
#endif
