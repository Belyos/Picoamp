#ifndef AVS_H
#define AVS_H
#include <stddef.h>
#include "scope.h"
typedef struct Avs Avs;
/* Loads a Winamp AVS preset. NULL = not a preset (or out of memory). report gets one line per problem:
   "unsupported: NAME" for each skipped effect kind, "code: NAME: section:line: text" for code that does not compile. */
Avs *avs_load(const uint8_t *d, size_t n, char *report, int cap);
void avs_frame(Avs*, uint32_t *px, int w, int h, const ScopeIn *in);   /* 0xAABBGGRR; call once per displayed frame */
void avs_free(Avs*);
#endif
