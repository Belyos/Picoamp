/* FLAC decoder (native and Ogg), written for Picoamp after the FLAC format (RFC 9639) for Picoamp. MIT. */
#include "ogg.h"
#include <stdlib.h>
#include <string.h>
#ifdef PA_NOCRC                                                    /* for fuzzing: let damaged data through */
#define CRC 0
#else
#define CRC 1
#endif

typedef struct { const uint8_t *d; size_t n, o; uint64_t c; int k; } B;   /* c: next bits, MSB first, k of them valid */
static NOIN void fill(B *b){
    if(b->o+8<=b->n){
        const uint8_t *q=b->d+b->o; int k=(63-b->k)>>3;
        uint32_t h=(uint32_t)q[0]<<24|q[1]<<16|q[2]<<8|q[3],l=(uint32_t)q[4]<<24|q[5]<<16|q[6]<<8|q[7];
        b->c|=((uint64_t)h<<32|l)>>b->k; b->o+=k; b->k+=k*8;
    } else while(b->k<=56){ b->c|=(uint64_t)(b->o<b->n?b->d[b->o]:0)<<(56-b->k); b->o++; b->k+=8; }
}
static int over(const B *b){ return b->o-b->k/8>b->n; }
static inline uint32_t get(B *b,int n){ if(!n) return 0; if(b->k<n) fill(b); uint32_t v=(uint32_t)(b->c>>(64-n)); b->c<<=n; b->k-=n; return v; }
static NOIN int64_t sget(B *b,int n){ uint64_t v=0; if(n>32){ v=get(b,n-32); n=32; v=v&1?~(uint64_t)0:0; } else { uint32_t u=get(b,n); return (int32_t)(u<<(32-n))>>(32-n); } return (int64_t)(v<<32|get(b,n)); }
static inline uint32_t unary(B *b){
    uint32_t q=0;
    for(;;){
        if(b->k<32) fill(b);
        int z=b->c?__builtin_clzll(b->c):64;
        if(z<b->k){ b->c=b->c<<z<<1; b->k-=z+1; return q+z; }
        q+=b->k; b->c=b->c<<(b->k-1)<<1; b->k=0; if(b->o>=b->n) return q;
    }
}

typedef struct {
    const uint8_t *d, *st; size_t n, first, pos; int ns, og; Ogg o;       /* st: seek table, ns entries */
    int rate, bps, ch, fbs, cap, bs, oi, on, sync;
    int32_t *s; int64_t *w; float *out, mix[8][2];
    int64_t base, start, want, exp, end, gap;                             /* absolute sample numbers */
} F;
static uint8_t c8[256]; static uint16_t c16[2][256]; static int ready;
static COLD void init(void){
    if(ready) return;
    for(int i=0;i<256;i++){ int a=i,b=i<<8; for(int k=0;k<8;k++){ a=a<<1^(a&128?0x107:0); b=b<<1^(b&0x8000?0x18005:0); } c8[i]=(uint8_t)a; c16[0][i]=(uint16_t)b; }
    for(int i=0;i<256;i++) c16[1][i]=(uint16_t)(c16[0][i]<<8^c16[0][c16[0][i]>>8]);
    ready=1;
}
static unsigned crc16(const uint8_t *p,size_t n){ unsigned c=0; for(;n>1;n-=2,p+=2) c=c16[1][(c>>8)^p[0]]^c16[0][(c&255)^p[1]]; if(n) c=(c<<8&0xFFFF)^c16[0][(c>>8)^p[0]]; return c; }

/* frame header at p: sets bs, start and the channel code, returns its size or 0 */
static NOIN int header(F *f,const uint8_t *p,size_t n,int *ca){
    static const uint8_t BPS[8]={0,8,12,0,16,20,24,32};
    if(n<6||p[0]!=0xFF||(p[1]&0xFE)!=0xF8||(p[3]&1)) return 0;
    int b=p[2]>>4,r=p[2]&15,c=p[3]>>4,z=p[3]>>1&7,k=5,m=0,bs; uint64_t v=p[4];
    if(!b||r==15||c>10||z==3||(c<8?c+1:2)!=f->ch||(z&&BPS[z]!=f->bps)) return 0;
    if(v>=0x80){ while(m<7&&(v<<m&0x80)) m++; if(m<2||v==0xFF) return 0; v&=0x7F>>m; if(n<(size_t)k+m) return 0; while(--m){ if((p[k]&0xC0)!=0x80) return 0; v=v<<6|(p[k++]&63); } }
    if(n<(size_t)k+5) return 0;
    if(b==1) bs=192; else if(b<6) bs=576<<(b-2); else if(b==6) bs=p[k++]+1; else if(b==7){ bs=(p[k]<<8|p[k+1])+1; k+=2; } else bs=256<<(b-8);
    if(r==12) k++; else if(r>12) k+=2;
    unsigned x=0; for(int i=0;i<k;i++) x=c8[x^p[i]];
    if(CRC&&x!=p[k]) return 0;
    if(bs>65535) return 0;
    f->bs=bs; f->start=(int64_t)(p[1]&1?v:v*(f->fbs?f->fbs:bs)); *ca=c; return k+1;
}
static int residual(B *b,int32_t *s,int bs,int ord){
    int m=get(b,2),po=get(b,4),i=ord,pb=m?5:4; if(m>1||(bs>>po)<ord||(bs&((1<<po)-1))) return 0;
    for(int p=1;p<=1<<po;p++){
        int k=get(b,pb),e=(bs>>po)*p; if(over(b)) return 0;
        if(k==(1<<pb)-1){ k=get(b,5); if(k) for(;i<e;i++) s[i]=(int32_t)sget(b,k); else for(;i<e;i++) s[i]=0; }
        else for(;i<e;i++){
            uint32_t u; int z=b->c?__builtin_clzll(b->c):64;
            if(z+1+k<=b->k){ uint64_t c=b->c<<z<<1; u=(uint32_t)z<<k|(uint32_t)(c>>1>>(63-k)); b->c=c<<k; b->k-=z+1+k; }
            else { u=unary(b); if(b->o>b->n+8) return 0; u=u<<k|get(b,k); }
            s[i]=(int32_t)(u>>1^(0u-(u&1)));
        }
    }
    return !over(b);
}
/* orders up to 12 cover practically every file: let the compiler unroll them */
#define LPC(T,U,O) { for(int i=O;i<bs;i++){ U a=0; for(int j=0;j<O;j++) a+=(U)c[j]*(U)s[i-1-j]; s[i]=(int32_t)((uint32_t)s[i]+(uint32_t)((T)a>>sh)); } }
#define LPCS(T,U) switch(ord){ case 4:LPC(T,U,4) break; case 6:LPC(T,U,6) break; case 8:LPC(T,U,8) break; case 12:LPC(T,U,12) break; default:LPC(T,U,ord) }
static int subframe(B *b,int32_t *s,int64_t *w,int bs,int bps){             /* w: 33 bit side channel of 32 bit audio */
    static const int8_t FX[5][4]={{0},{1},{2,-1},{3,-3,1},{4,-6,4,-1}};
    if(get(b,1)) return 0;
    int t=get(b,6),ws=0,ord,sh=0,pr=4; int32_t c[32];
    if(get(b,1)){ uint32_t u=unary(b); if(u>=(uint32_t)bps-1) return 0; ws=u+1; bps-=ws; }
    if(t==0){ int64_t v=sget(b,bps); for(int i=0;i<bs;i++) if(w) w[i]=v; else s[i]=(int32_t)v; }
    else if(t==1){ for(int i=0;i<bs;i++) if(w) w[i]=sget(b,bps); else s[i]=(int32_t)sget(b,bps); }
    else {
        if(t>=32) ord=t-31; else if(t>=8&&t<=12) ord=t-8; else return 0;
        if(ord>bs) return 0;
        for(int i=0;i<ord;i++){ int64_t v=sget(b,bps); if(w) w[i]=v; else s[i]=(int32_t)v; }
        if(t>=32){ pr=get(b,4)+1; sh=(int)sget(b,5); if(pr==16||sh<0) return 0; for(int i=0;i<ord;i++) c[i]=(int32_t)sget(b,pr); }
        else for(int i=0;i<ord;i++) c[i]=FX[ord][i];
        if(!residual(b,s,bs,ord)) return 0;
        if(w) for(int i=ord;i<bs;i++){ uint64_t a=0; for(int j=0;j<ord;j++) a+=(uint64_t)w[i-1-j]*(uint64_t)(int64_t)c[j]; w[i]=(int64_t)((uint64_t)((int64_t)a>>sh)+(uint64_t)(int64_t)s[i]); }
        else if(t<32){ uint32_t *q=(uint32_t*)s;
            if(ord==1) for(int i=1;i<bs;i++) q[i]+=q[i-1];
            else if(ord==2) for(int i=2;i<bs;i++) q[i]+=2*q[i-1]-q[i-2];
            else if(ord==3) for(int i=3;i<bs;i++) q[i]+=3*(q[i-1]-q[i-2])+q[i-3];
            else if(ord==4) for(int i=4;i<bs;i++) q[i]+=4*(q[i-1]+q[i-3])-6*q[i-2]-q[i-4]; }
        else { int lg=0; while(1<<lg<ord) lg++; if(bps+pr+lg<=32) LPCS(int32_t,uint32_t) else LPCS(int64_t,int64_t) }
    }
    if(ws) for(int i=0;i<bs;i++){ if(w) w[i]=(int64_t)((uint64_t)w[i]<<ws); else s[i]=(int32_t)((uint32_t)s[i]<<ws); }
    return !over(b);
}
/* decode the frame at p into f->out, returns its size or 0 */
static size_t frame(F *f,const uint8_t *p,size_t n){
    int ca,h=header(f,p,n,&ca),bs=f->bs; if(!h) return 0;
    if(bs>f->cap){
        int32_t *s=realloc(f->s,(size_t)bs*f->ch*4); if(!s) return 0; f->s=s;
        float *o=realloc(f->out,(size_t)bs*8); if(!o) return 0; f->out=o;
        if(f->bps==32){ int64_t *w=realloc(f->w,(size_t)bs*8); if(!w) return 0; f->w=w; }
        f->cap=bs;
    }
    B b={p,n,h,0,0}; int32_t *s=f->s,*r=s+bs; int64_t *w=0;
    for(int c=0;c<f->ch;c++){ int side=ca==9?c==0:ca>=8&&c==1; if(side&&f->bps==32) w=f->w; if(!subframe(&b,s+(size_t)c*bs,side?w:0,bs,f->bps+side)) return 0; }
    size_t e=b.o-b.k/8; if(e+2>n) return 0;
    if(CRC&&crc16(p,e)!=(unsigned)(p[e]<<8|p[e+1])) return 0;
    if(w) for(int i=0;i<bs;i++){
        uint64_t x=(uint64_t)w[i],a=(uint64_t)(int64_t)(ca==9?r[i]:s[i]);
        if(ca==8) r[i]=(int32_t)(uint32_t)(a-x); else if(ca==9) s[i]=(int32_t)(uint32_t)(a+x); else { a=a<<1|(x&1); s[i]=(int32_t)(uint32_t)((a+x)>>1); r[i]=(int32_t)(uint32_t)((a-x)>>1); } }
    else if(ca==8) for(int i=0;i<bs;i++) r[i]=(int32_t)((uint32_t)s[i]-(uint32_t)r[i]);
    else if(ca==9) for(int i=0;i<bs;i++) s[i]=(int32_t)((uint32_t)s[i]+(uint32_t)r[i]);
    else if(ca==10) for(int i=0;i<bs;i++){ uint32_t x=(uint32_t)r[i],m=(uint32_t)s[i]<<1|(x&1); s[i]=(int32_t)(m+x)>>1; r[i]=(int32_t)(m-x)>>1; }
    float g=1.f/(float)(1u<<(f->bps-1)),*o=f->out;
    if(f->ch==1) for(int i=0;i<bs;i++) o[2*i]=o[2*i+1]=s[i]*g;
    else if(f->ch==2) for(int i=0;i<bs;i++){ o[2*i]=s[i]*g; o[2*i+1]=r[i]*g; }
    else { memset(o,0,(size_t)bs*8); for(int c=0;c<f->ch;c++,s+=bs){ float x=f->mix[c][0]*g,y=f->mix[c][1]*g; for(int i=0;i<bs;i++){ o[2*i]+=s[i]*x; o[2*i+1]+=s[i]*y; } } }
    return e+2;
}
/* first intact frame starting in [p,lim); it is decoded and *sz is its size */
static size_t find(F *f,size_t p,size_t lim,size_t *sz){
    for(;p<lim;p++){ const uint8_t *q=memchr(f->d+p,0xFF,lim-p); if(!q) break; p=q-f->d; if((*sz=frame(f,q,f->n-p))) return p; }
    return SIZE_MAX;
}
static int next(F *f){
    size_t s=0,n; const uint8_t *p;
    if(f->og){ while(!s){ if(!ogg_packet(&f->o,&p,&n)) return 0; s=frame(f,p,n); if(!s) f->sync=1; } }
    else {
        if(f->pos>=f->n) return 0;
        s=frame(f,f->d+f->pos,f->n-f->pos);
        if(!s){ f->sync=1; f->pos=find(f,f->pos+1,f->n,&s); if(!s) return 0; }
        f->pos+=s;
    }
    if(!f->sync) f->start=f->exp;
    f->sync=0; f->exp=f->start+f->bs; f->on=f->bs; return 1;
}
static int rd(Dec *d,float *o,int n){
    F *f=d->p; int k=0;
    while(k<n&&f->want<f->end){
        if(f->oi>=f->on&&!f->gap){
            f->oi=f->on=0; if(!next(f)) break;
            int64_t g=f->want-f->start;
            if(g>=f->on){ f->oi=f->on; continue; }
            if(g>=0) f->oi=(int)g; else if(g>-(1<<20)) f->gap=-g; else f->want=f->start; /* damaged part: keep the timing */
        }
        int c=n-k; if(c>f->end-f->want) c=(int)(f->end-f->want);
        if(f->gap){ if(c>f->gap) c=(int)f->gap; memset(o+2*k,0,c*8); f->gap-=c; }
        else { if(c>f->on-f->oi) c=f->on-f->oi; memcpy(o+2*k,f->out+2*f->oi,c*8); f->oi+=c; }
        k+=c; f->want+=c;
    }
    return k;
}
static uint64_t be(const uint8_t *p,int n){ uint64_t v=0; while(n--) v=v<<8|*p++; return v; }
static COLD void sk(Dec *d,int64_t t){
    F *f=d->p; if(t>d->frames&&d->frames) t=d->frames; if(t<0) t=0;
    t+=f->base; f->want=t; f->oi=f->on=0; f->gap=0; f->sync=1;
    if(f->og){ ogg_find(&f->o,t); return; }
    size_t lo=f->first,hi=f->n,s;
    for(int i=0;i<f->ns;i++){                                                  /* narrow the range, trust only what decodes */
        uint64_t a=be(f->st+18*i,8),o=be(f->st+18*i+8,8); if(a==~(uint64_t)0||o>=f->n-f->first) continue;
        size_t p=f->first+(size_t)o; if(a<=(uint64_t)t?p<=lo:p>=hi) continue;
        if(a>(uint64_t)t){ if(p>lo&&frame(f,f->d+p,f->n-p)&&f->start>t) hi=p; break; }
        if(i+1<f->ns&&be(f->st+18*i+18,8)<=(uint64_t)t) continue;
        if(frame(f,f->d+p,f->n-p)&&f->start<=t) lo=p;
    }
    while(hi>lo&&hi-lo>32768){
        size_t m=lo+(hi-lo)/2,p=find(f,m,hi,&s);
        if(p==SIZE_MAX||f->start>t) hi=m; else { lo=p; if(t<f->start+f->bs) break; }
    }
    f->pos=lo;
}
static void cl(Dec *d){ F *f=d->p; free(f->s); free(f->w); free(f->out); free(f->o.buf); free(f); free(d); }
static COLD void meta(F *f,Dec *D,int t,const uint8_t *p,size_t n){
    if(t==0&&n>=34&&!f->bps){ uint64_t v=be(p+10,8); f->rate=(int)(v>>44); f->ch=(v>>41&7)+1; f->bps=(v>>36&31)+1; f->end=(int64_t)(v&0xFFFFFFFFFull); }
    else if(t==3){ f->st=p; f->ns=(int)(n/18); } else if(t==4) tag_title(D,p,n);
}
COLD Dec *flac_open(const uint8_t *d,size_t n){
    static const char *const LAY[9]={"","LR","LR","LRC","LRlr","LRClr","LRC-lr","LRC-mlr","LRC-lrlr"};
    size_t p=0,s=0; while(p+14<n&&!memcmp(d+p,"ID3",3)) p+=10+((size_t)(d[p+6]&127)<<21|(d[p+7]&127)<<14|(d[p+8]&127)<<7|(d[p+9]&127));
    if(p>=n||n-p<42) return 0;
    int og=!memcmp(d+p,"OggS",4); if(!og&&memcmp(d+p,"fLaC",4)) return 0;
    F *f=calloc(1,sizeof *f); Dec *D=calloc(1,sizeof *D); if(!f||!D){ free(f); free(D); return 0; }
    init(); D->p=f; f->d=d; f->n=n; f->og=og;
    if(og){
        const uint8_t *q; size_t l; f->o.d=d; f->o.n=n; f->o.any=1;
        if(!ogg_page(&f->o,p,p+1)) goto bad;
        f->o.serial=f->o.any=0; f->o.serial=(uint32_t)(d[p+14]|d[p+15]<<8|d[p+16]<<16)|(uint32_t)d[p+17]<<24; ogg_goto(&f->o,p);
        if(!ogg_packet(&f->o,&q,&l)||l<51||memcmp(q,"\x7F" "FLAC",5)||memcmp(q+9,"fLaC",4)) goto bad;
        meta(f,D,q[13]&127,q+17,l-17);
        for(int last=q[13]&128;!last;){ if(!ogg_packet(&f->o,&q,&l)||l<4) goto bad; if(q[0]==0xFF) goto bad; last=q[0]&128; if((q[0]&127)==4) meta(f,D,4,q+4,l-4); }
        f->first=f->o.first=f->o.seg<f->o.nseg?f->o.page:f->o.next;
    } else {
        for(int last=0;!last;){ if(!(p+=s?s:4)||n-p<4) goto bad; s=(size_t)be(d+p+1,3); last=d[p]&128; if(s>n-p-4) goto bad; meta(f,D,d[p]&127,d+p+4,s); s+=4; }
        f->first=p+s;
    }
    if(f->bps<4||f->rate<1000) goto bad;
    mix_set(LAY[f->ch],f->ch,f->mix);
    if(og){ f->sync=1; if(!next(f)) goto bad; int64_t e=ogg_end(&f->o); if(e>0&&!f->end) f->end=e; f->n=f->o.n; }
    else { if((p=find(f,f->first,n-f->first>(1<<20)?f->first+(1<<20):n,&s))==SIZE_MAX) goto bad; if(p!=f->first) f->ns=0; f->first=p; }
    f->fbs=f->bs; f->base=f->start;
    if(!f->end&&!og) for(size_t w=65536;;w*=8){                               /* length not stored: look at the last frame */
        size_t q=n-f->first>w?n-w:f->first; while((q=find(f,q,n,&s))!=SIZE_MAX){ f->end=f->start+f->bs-f->base; q+=s; }
        if(f->end||n-f->first<=w||w>(4<<20)) break; }
    else if(og&&f->end>f->base&&f->base) f->end-=f->base;
    D->frames=f->end; f->end=f->end?f->base+f->end:INT64_MAX;
    D->rate=f->rate; D->channels=f->ch>1?2:1; if(D->frames) D->kbps=(int)((double)(f->n-f->first)*8*f->rate/D->frames/1000);
    strcpy(D->fmt,"FLAC"); D->read=rd; D->seek=sk; D->close=cl; sk(D,0); return D;
bad: cl(D); return 0;
}
