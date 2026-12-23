/* Picoamp core. MIT license, see LICENSE. */
#ifndef PA_H
#define PA_H
#include <stdint.h>
#include <stddef.h>
#include "scope.h"
typedef struct Dec Dec;
struct Dec {
    int rate, kbps, channels;
    int64_t frames;              /* total length in frames, 0 = unknown */
    char title[160], fmt[24];
    int  (*read)(Dec*, float *lr, int n);   /* stereo interleaved, <n only at end */
    void (*seek)(Dec*, int64_t frame);
    void (*close)(Dec*);
    int  (*chan)(Dec*, ChanInfo *o, int max);  /* tracker channel states, NULL for other formats */
    void *p;
};
/* data must stay valid until close */
Dec *pa_open(const uint8_t *data, size_t len);
Dec *mp3_open(const uint8_t *d, size_t n);
Dec *wav_open(const uint8_t *d, size_t n);
Dec *mod_open(const uint8_t *d, size_t n);
Dec *flac_open(const uint8_t *d, size_t n);
Dec *vorbis_open(const uint8_t *d, size_t n);
void text_clean(char *dst, size_t cap, const uint8_t *src, size_t n); /* latin1 -> utf8 */
#endif
