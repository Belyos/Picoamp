/* Ogg demuxer and helpers shared by flac.c and vorbis.c (ogg.c). MIT. */
#ifndef OGG_H
#define OGG_H
#include "pa.h"
#define COLD __attribute__((cold,noinline))                      /* setup code: small, not fast */
#define NOIN __attribute__((noinline))
typedef struct {
    const uint8_t *d, *lace; size_t n, first, page, next, body;  /* first: page where audio starts */
    uint8_t *buf; size_t cap, len;                               /* packets that span pages */
    uint32_t serial, seq; int any, seg, nseg, flags, part, synced;
    int64_t gran, pgran; int peos;                               /* pgran: granule if the packet is the last of its page, else -1 */
} Ogg;
int ogg_page(Ogg *o, size_t pos, size_t lim);                    /* load the next page of the stream starting in [pos,lim) */
int ogg_packet(Ogg *o, const uint8_t **p, size_t *len);
int64_t ogg_end(Ogg *o);                                         /* last granule; clips o->n to this stream */
int64_t ogg_find(Ogg *o, int64_t gran);                          /* go to the last page with granule <= gran, -1: start */
void ogg_goto(Ogg *o, size_t page);
void tag_title(Dec *D, const uint8_t *p, size_t n);              /* Vorbis comment block */
void mix_set(const char *layout, int ch, float m[][2]);          /* stereo downmix weights */
#endif
