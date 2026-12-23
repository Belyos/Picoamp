/* Ogg demuxer, written from RFC 3533, plus comment tags and downmix for flac.c and vorbis.c. MIT. */
#include "ogg.h"
#include <stdlib.h>
#include <string.h>
static uint32_t le(const uint8_t *p,int n){ uint32_t v=0; while(n--) v=v<<8|p[n]; return v; }

#ifndef PA_NOCRC
static uint32_t crct[256];
static int crc_ok(const uint8_t *p,size_t n){
    if(!crct[1]) for(int i=255;i>=0;i--){ uint32_t c=(uint32_t)i<<24; for(int k=0;k<8;k++) c=c<<1^(c>>31?0x04C11DB7:0); crct[i]=c; }
    uint32_t c=0; for(size_t i=0;i<n;i++) c=c<<8^crct[c>>24^(i-22<4?0:p[i])];
    return c==le(p+22,4);
}
#endif
int ogg_page(Ogg *o,size_t pos,size_t lim){
    while(pos<lim&&pos<o->n&&o->n-pos>=27){
        const uint8_t *p=o->d+pos;
        if(memcmp(p,"OggS",5)){ p=memchr(p+1,'O',o->n-pos-1); if(!p) return 0; pos=p-o->d; continue; }
        size_t h=27+p[26],b=0; if(o->n-pos<h){ pos++; continue; }
        for(int i=0;i<p[26];i++) b+=p[27+i];
        if(o->n-pos<h+b){ pos++; continue; }
#ifndef PA_NOCRC
        if(!crc_ok(p,h+b)){ pos++; continue; }
#endif
        uint32_t s=le(p+14,4); if(!o->any&&s!=o->serial){ pos+=h+b; continue; }
        uint32_t q=le(p+18,4); if(q!=o->seq+1) o->synced=0;
        o->seq=q; o->flags=p[5]; o->gran=(int64_t)((uint64_t)le(p+10,4)<<32|le(p+6,4));
        o->page=pos; o->lace=p+27; o->nseg=p[26]; o->seg=0; o->body=pos+h; o->next=pos+h+b; return 1;
    }
    return 0;
}
int ogg_packet(Ogg *o,const uint8_t **p,size_t *len){
    for(;;){
        if(o->seg>=o->nseg){
            if(!ogg_page(o,o->next,o->n)) return 0;
            if(o->first&&(o->flags&2)&&o->page>=o->first){ o->next=o->n; o->nseg=0; return 0; }
            if(!o->synced||!(o->flags&1)) o->part=0;
            o->synced=1;
            if((o->flags&1)&&!o->part) while(o->seg<o->nseg){ int l=o->lace[o->seg++]; o->body+=l; if(l<255) break; }
            continue;
        }
        size_t a=o->body,l; int done=0; while(o->seg<o->nseg&&!done){ int k=o->lace[o->seg++]; o->body+=k; done=k<255; }
        l=o->body-a;
        if(!done||o->part){
            if(!o->part) o->len=0;
            if(o->len+l>o->cap){ size_t c=(o->len+l)*2; uint8_t *q=realloc(o->buf,c); if(!q) return 0; o->buf=q; o->cap=c; }
            if(l) memcpy(o->buf+o->len,o->d+a,l);
            o->len+=l; o->part=!done; if(!done) continue;
            *p=o->buf; *len=o->len;
        } else { *p=o->d+a; *len=l; }
        o->pgran=o->gran; for(int i=o->seg;i<o->nseg;i++) if(o->lace[i]<255) o->pgran=-1;
        o->peos=o->flags&4; return 1;
    }
}
void ogg_goto(Ogg *o,size_t page){ o->next=page; o->seg=o->nseg=0; o->part=o->synced=0; }
COLD int64_t ogg_end(Ogg *o){
    Ogg t=*o; int64_t g=-1; size_t e=o->n,to=o->n,w=65536;
    for(int far=0;;w*=4){
        size_t p=to-o->first>w?to-w:o->first;
        while(ogg_page(&t,p,to)){ if(t.gran>=0){ g=t.gran; e=t.next; } p=t.next; }
        if(g>=0||to-o->first<=w) break;
        if(w>(1<<20)){ if(far) break;                                          /* other streams follow: find where ours stops */
            far=1; t.any=1; size_t lo=o->first,hi=o->n;
            while(hi-lo>1){ size_t m=lo+(hi-lo)/2; if(ogg_page(&t,m,hi)&&le(o->d+t.page+14,4)==o->serial) lo=t.page; else hi=m; }
            t.any=0; to=lo+1; w=16384; }
    }
    if(g>=0) o->n=e;
    return g;
}
COLD int64_t ogg_find(Ogg *o,int64_t gran){
    size_t lo=o->first,hi=o->n; int64_t g=-1; Ogg t=*o;
    while(hi-lo>1){
        size_t m=lo+(hi-lo)/2,p=m; int ok; while((ok=ogg_page(&t,p,hi))&&t.gran<0) p=t.next;
        if(ok&&t.gran<=gran){ lo=t.page; g=t.gran; } else hi=m;
    }
    ogg_goto(o,lo); return g;
}
COLD void tag_title(Dec *D,const uint8_t *p,size_t n){
    static const char *const KEY[2]={"ARTIST=","TITLE="}; const uint8_t *v[2]={0}; size_t l[2]={0},k=0,c;
    if(n<8||(c=le(p,4))>n-8) return;
    const uint8_t *e=p+n; p+=4+c; c=le(p,4); p+=4;
    for(;c&&e-p>=4;c--){
        size_t s=le(p,4); p+=4; if(s>(size_t)(e-p)) break;
        for(int i=0;i<2;i++){ size_t j=0; while(KEY[i][j]&&j<s&&(p[j]>='a'&&p[j]<='z'?p[j]-32:p[j])==KEY[i][j]) j++; if(!KEY[i][j]&&!v[i]&&s>j){ v[i]=p+j; l[i]=s-j; } }
        p+=s;
    }
    for(int i=0;i<2;i++) if(v[i]){
        size_t cap=i?sizeof D->title-1:80; if(k){ memcpy(D->title+k," - ",3); k+=3; }
        size_t m=l[i]; if(m>cap-k){ m=cap-k; while(m&&(v[i][m]&0xC0)==0x80) m--; }
        for(size_t j=0;j<m;j++) D->title[k++]=v[i][j]<32?' ':v[i][j]; }
    D->title[k]=0;
}
/* L R front, l r side or back, C center, m back center, - dropped */
COLD void mix_set(const char *lay,int ch,float m[][2]){
    float s=0; for(int c=0;c<ch;c++){
        int k=ch>8?c&1?'R':'L':lay[c]; float a=k=='L'||k=='R'?1:k=='-'?0:k=='m'?.5f:.70710678f;
        m[c][0]=k=='R'||k=='r'?0:a; m[c][1]=k=='L'||k=='l'?0:a; s+=m[c][0]; }
    for(int c=0;c<ch;c++){ m[c][0]/=s; m[c][1]/=s; }
}
