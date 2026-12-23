/* MPEG-1/2/2.5 Layer III decoder, written from the ISO spec for Picoamp. MIT. */
#include "pa.h"
#include "mp3tab.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#define PI 3.14159265358979323846

typedef struct { const uint8_t *p; int pos, end; } Bits;          /* positions in bits */
static inline uint32_t peek32(const Bits *b){
    const uint8_t *q=b->p+(b->pos>>3);                            /* buffers are padded by 8 bytes */
    uint64_t v=((uint64_t)q[0]<<32)|((uint32_t)q[1]<<24)|(q[2]<<16)|(q[3]<<8)|q[4];
    return (uint32_t)(v>>(8-(b->pos&7)));
}
static inline uint32_t get(Bits *b,int n){ if(!n) return 0; if(b->pos+n>b->end){b->pos=b->end;return 0;} uint32_t v=peek32(b)>>(32-n); b->pos+=n; return v; }

/* ---- shared tables, built once ---- */
typedef struct { uint16_t base; uint8_t bits; } Sub;
static struct { const uint32_t *t; int n; } SRC[16]={{0},{H1,2},{H2,3},{H3,3},{0},{H5,4},{H6,4},{H7,6},{H8,6},{H9,6},{H10,8},{H11,8},{H12,8},{H13,16},{0},{H15,16}};
static uint16_t lut[17][256], sub[9000];   /* entry: len<<8|x<<4|y ; len==0 -> link (0x8000|base index into subs) */
static Sub subs[17][256];
static float p43[8210], g2[400], win36[4][36], cos36[18][18], cos12[6][6], ca[8], cs[8], D[512], lee[5][16], ist[8][2];
static int ready;
static const uint8_t LINB[32]={0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,2,3,4,6,8,10,13,4,5,6,7,8,9,11,13};
static const uint8_t PRE[22]={0,0,0,0,0,0,0,0,0,0,0,1,1,1,1,2,2,3,3,3,2,0};
static const uint8_t C1L[16]={1,4,4,5,4,6,5,6,4,5,5,6,5,6,6,6}, C1C[16]={1,5,4,5,6,5,4,4,7,3,6,0,7,2,3,1};
static uint8_t c1[64];
static int tix(int sel){ return sel<16?sel:sel<24?14:16; }        /* 14 <- table 16, 16 <- table 24 */

static void init(void){
    if(ready) return;
    SRC[14].t=H16; SRC[14].n=16;
    int used=0;
    for(int k=0;k<17;k++){
        const uint32_t *t=k==16?H24:SRC[k].t; int n=k==16?16:SRC[k].n; if(!t) continue;
        int mx[256]={0};
        for(int i=0;i<n*n;i++){ int l=t[i]&255,c=t[i]>>8; if(l>8){int pre=c>>(l-8); if(l-8>mx[pre]) mx[pre]=l-8;} }
        for(int i=0;i<256;i++) if(mx[i]){ subs[k][i].base=used; subs[k][i].bits=mx[i]; used+=1<<mx[i]; }
        for(int i=0;i<n*n;i++){
            int l=t[i]&255,c=t[i]>>8,s=(l<<8)|((i/n)<<4)|(i%n);
            if(l<=8) for(int j=0;j<1<<(8-l);j++) lut[k][(c<<(8-l))|j]=s;
            else { int pre=c>>(l-8),b=subs[k][pre].bits,r=(c&((1<<(l-8))-1))<<(b-(l-8));
                   for(int j=0;j<1<<(b-(l-8));j++) sub[subs[k][pre].base+r+j]=s; }
        }
    }
    for(int i=0;i<16;i++) for(int j=0;j<1<<(6-C1L[i]);j++) c1[(C1C[i]<<(6-C1L[i]))|j]=(C1L[i]<<4)|i;
    for(int i=0;i<8210;i++) p43[i]=(float)pow(i,4./3);
    for(int i=0;i<400;i++) g2[i]=(float)pow(2,(i-326)/4.);
    for(int i=0;i<36;i++){
        win36[0][i]=(float)sin(PI/36*(i+.5));
        win36[1][i]=(float)(i<18?sin(PI/36*(i+.5)):i<24?1:i<30?sin(PI/12*(i-18+.5)):0);
        win36[3][i]=(float)(i<6?0:i<12?sin(PI/12*(i-6+.5)):i<18?1:sin(PI/36*(i+.5)));
    }
    for(int i=0;i<12;i++) win36[2][i]=(float)sin(PI/12*(i+.5));
    /* only the independent half of each IMDCT output is computed */
    for(int i=0;i<18;i++) for(int k=0;k<18;k++){ int o=i<9?i:i+9; cos36[i][k]=(float)cos(PI/72*(2*o+19)*(2*k+1)); }
    for(int i=0;i<6;i++) for(int k=0;k<6;k++){ int o=i<3?i:i+3; cos12[i][k]=(float)cos(PI/24*(2*o+7)*(2*k+1)); }
    static const double c[8]={-.6,-.535,-.33,-.185,-.095,-.041,-.0142,-.0037};
    for(int i=0;i<8;i++){ cs[i]=(float)(1/sqrt(1+c[i]*c[i])); ca[i]=(float)(c[i]/sqrt(1+c[i]*c[i])); }
    for(int i=0;i<512;i++) D[i]=(float)(WIN[i<=256?i:512-i]*((i>>6)&1?-1:1)/65536.);
    for(int s=0,n=32;s<5;s++,n>>=1) for(int i=0;i<n/2;i++) lee[s][i]=(float)(.5/cos(PI*(2*i+1)/(2*n)));
    for(int i=0;i<7;i++){ double t=tan(i*PI/12); ist[i][0]=(float)(i==6?1:t/(1+t)); ist[i][1]=(float)(i==6?0:1/(1+t)); }
    ready=1;
}

/* ---- header ---- */
typedef struct { int lsf, v25, sr, rate, br, pad, mode, ext, crc, ch, size, spf, sfi; } Hdr;
static int header(const uint8_t *h,Hdr *o){
    static const uint16_t B1[16]={0,32,40,48,56,64,80,96,112,128,160,192,224,256,320,0},B2[16]={0,8,16,24,32,40,48,56,64,80,96,112,128,144,160,0};
    static const uint16_t R[3]={44100,48000,32000};
    if(h[0]!=0xFF||(h[1]&0xE0)!=0xE0) return 0;
    int v=(h[1]>>3)&3,l=(h[1]>>1)&3,b=h[2]>>4,s=(h[2]>>2)&3;
    if(v==1||l!=1||b==0||b==15||s==3) return 0;
    o->lsf=v!=3; o->v25=v==0; o->crc=!(h[1]&1); o->sr=s; o->rate=R[s]>>(o->lsf+o->v25);
    o->br=o->lsf?B2[b]:B1[b]; o->pad=(h[2]>>1)&1; o->mode=h[3]>>6; o->ext=(h[3]>>4)&3; o->ch=o->mode==3?1:2;
    o->spf=o->lsf?576:1152; o->size=(o->lsf?72000:144000)*o->br/o->rate+o->pad;
    static const uint8_t F[9]={0,0,1,2,3,4,5,6,7}; o->sfi=F[(v==3?6:v==2?3:0)+s];
    return 1;
}

typedef struct {
    int p23,big,gg,sfc,ws,bt,mixed,tab[3],sbg[3],r0,r1,pre,sfs,c1t,nz;
} Gr;
typedef struct {
    const uint8_t *d; size_t n; uint32_t *off; int nf, cur; Hdr h;
    uint8_t res[4096+16]; int nres;
    uint8_t sf[2][40]; uint8_t ismax[40];
    float xr[2][580], ov[2][576], V[2][1024]; int vp;
    float out[2304]; int on, oi;         /* pending output */
    int64_t skip, left; int delay; int64_t total;
} M3;

static void scalefac1(Bits *b,Gr *g,uint8_t *sf,int gr,int scfsi){
    static const uint8_t S1[16]={0,0,0,0,3,1,1,1,2,2,2,3,3,3,4,4},S2[16]={0,1,2,3,0,1,2,3,1,2,3,1,2,3,2,3};
    int a=S1[g->sfc],c=S2[g->sfc];
    if(g->bt==2){ int n=0,first=g->mixed?17:18; for(;n<first;n++) sf[n]=get(b,a); for(int i=0;i<18;i++) sf[n++]=get(b,c); for(int i=0;i<4;i++) sf[n++]=0; }
    else { static const uint8_t e[5]={0,6,11,16,21};
        for(int k=0;k<4;k++) if(!gr||!((scfsi>>(3-k))&1)) for(int i=e[k];i<e[k+1];i++) sf[i]=get(b,k<2?a:c);
        sf[21]=0; }
}
static void scalefac2(Bits *b,Gr *g,uint8_t *sf,int is,uint8_t *ismax){
    static const uint8_t N[6][3][4]={{{6,5,5,5},{9,9,9,9},{6,9,9,9}},{{6,5,7,3},{9,9,12,6},{6,9,12,6}},{{11,10,0,0},{18,18,0,0},{15,18,0,0}},
        {{7,7,7,0},{12,12,12,0},{6,15,12,0}},{{6,6,6,3},{12,9,9,6},{6,12,9,6}},{{8,8,5,0},{15,12,9,0},{6,18,9,0}}};
    int c=g->sfc,s[4]={0},t;
    if(!is){ if(c<400){s[0]=(c>>4)/5;s[1]=(c>>4)%5;s[2]=(c>>2)&3;s[3]=c&3;t=0;}
        else if(c<500){c-=400;s[0]=(c>>2)/5;s[1]=(c>>2)%5;s[2]=c&3;t=1;} else {c-=500;s[0]=c/3;s[1]=c%3;t=2;g->pre=1;} }
    else { c>>=1; if(c<180){s[0]=c/36;s[1]=c%36/6;s[2]=c%6;t=3;} else if(c<244){c-=180;s[0]=(c&63)>>4;s[1]=(c&15)>>2;s[2]=c&3;t=4;}
        else {c-=244;s[0]=c/3;s[1]=c%3;t=5;} }
    int w=g->bt==2?(g->mixed?2:1):0,n=0;
    for(int k=0;k<4;k++) for(int i=0;i<N[t][w][k];i++){ ismax[n]=(1<<s[k])-1; sf[n++]=get(b,s[k]); }
    while(n<40){ ismax[n]=0; sf[n++]=0; }
}
static float gain(int e){ e+=326; return e<0?0:g2[e>399?399:e]; }

static void huff(Bits *b,Gr *g,const Hdr *h,const uint8_t *sf,int end,int ms,float *xr){
    /* expand per-line gains band by band while decoding */
    const uint16_t *L=SFBL[h->sfi]; const uint8_t *S=SFBS[h->sfi];
    float bg[40]; uint16_t be[40]; int nb=0;
    int base=g->gg-210-(ms?2:0),m=g->sfs?4:2;                      /* quarter-power-of-two units */
    if(g->bt==2){
        int k=0,s0=0,si=0;
        if(g->mixed){ int nl=h->lsf?6:8; for(;k<nl;k++){ bg[nb]=gain(base-m*(sf[k]+(g->pre?PRE[k]:0))); be[nb++]=L[k+1]; } s0=3; si=nl; }
        for(int s=s0;s<13;s++) for(int w=0;w<3;w++,si++){ bg[nb]=gain(base-8*g->sbg[w]-m*(s<12?sf[si]:0)); be[nb]=(nb?be[nb-1]:0)+S[s+1]-S[s]; nb++; }
    } else for(int k=0;k<22;k++){ bg[nb]=gain(base-m*(sf[k]+(g->pre?PRE[k]:0))); be[nb++]=L[k+1]; }
    int i=0,bi=0,big=g->big*2; if(big>576) big=576;
    int r1=g->r0<big?g->r0:big,r2=g->r1<big?g->r1:big;
    for(int r=0;r<3;r++){
        int lim=r==0?r1:r==1?r2:big,t=g->tab[r];
        if(!t||t==4||t==14){ for(;i<lim;i++) xr[i]=0; continue; }
        int k=tix(t),lb=LINB[t];
        while(i<lim){
            if(b->pos>=end){ goto done; }
            while(i>=be[bi]) bi++;
            float gn=bg[bi]; uint32_t v=peek32(b); int e=lut[k][v>>24];
            if(!e){ Sub q=subs[k][v>>24]; e=sub[q.base+((v<<8)>>(32-q.bits))]; }
            b->pos+=e>>8; int x=(e>>4)&15,y=e&15;
            if(x){ if(x==15&&lb) x+=get(b,lb); xr[i]=get(b,1)?-p43[x]*gn:p43[x]*gn; } else xr[i]=0;
            if(y){ if(y==15&&lb) y+=get(b,lb); xr[i+1]=get(b,1)?-p43[y]*gn:p43[y]*gn; } else xr[i+1]=0;
            i+=2;
        }
    }
    while(i<=572&&b->pos<end){
        int v,at=b->pos,i0=i;
        if(g->c1t) v=15-get(b,4); else { int e=c1[peek32(b)>>26]; b->pos+=e>>4; v=e&15; }
        for(int j=3;j>=0;j--,i++){ if(i>=be[bi]) bi++; xr[i]=(v>>j)&1?(get(b,1)?-bg[bi]:bg[bi]):0; }
        if(b->pos>end){ (void)at; i=i0; break; }
    }
done:
    g->nz=i; for(;i<576;i++) xr[i]=0;
}

static void stereo(M3 *m,Gr *gl,Gr *gr,const Hdr *h){
    float *l=m->xr[0],*r=m->xr[1]; int ms=h->ext&2,is=h->ext&1,top=576;
    const uint16_t *L=SFBL[h->sfi]; const uint8_t *S=SFBS[h->sfi];
    uint8_t *sf=m->sf[1];
    #define ISB(from,to,p,mx) do{ int P=(p); if(P==(mx)||(!h->lsf&&P>6)){ if(ms) for(int q=from;q<to;q++){float a=l[q],c=r[q];l[q]=a+c;r[q]=a-c;} } else { float a,c; \
        if(!h->lsf){a=ist[P][0];c=ist[P][1];} else { float io=(gr->sfc&1)?.70710678f:.84089642f,e=1; for(int z=(P+1)/2;z;z--) e*=io; a=P&1?e:1; c=P&1?1:e; } \
        if(ms){a*=1.41421356f;c*=1.41421356f;} for(int q=from;q<to;q++){float x=l[q];l[q]=x*a;r[q]=x*c;} } }while(0)
    if(is){
        if(gr->bt==2){
            int s0=gr->mixed?3:0,nl=gr->mixed?(h->lsf?6:8):0,b0=gr->mixed?36:0,low=b0;
            top=b0;
            /* top = everything below is handled as MS per window */
            int lim[3]; int any=0;
            for(int w=0;w<3;w++){ int s=12; for(;s>=s0;s--){ int W=S[s+1]-S[s],o=3*S[s]+w*W,z=1; for(int q=0;q<W;q++) if(r[o+q]!=0){z=0;break;} if(!z) break; } lim[w]=s; if(s>=s0) any=1; }
            for(int s=s0;s<13;s++) for(int w=0;w<3;w++){
                int W=S[s+1]-S[s],o=3*S[s]+w*W;
                if(s>lim[w]){ int q=s<12?s:11,x=nl+(q-s0)*3+w; int own=s<12||lim[w]<11; ISB(o,o+W,own?sf[x]:h->lsf?0:3,own?(h->lsf?m->ismax[x]:7):-1); }
                else if(ms) for(int q=o;q<o+W;q++){float a=l[q],c=r[q];l[q]=a+c;r[q]=a-c;}
            }
            if(gr->mixed){ int k=nl; if(!any){ while(k>0){ int z=1; for(int q=L[k-1];q<L[k];q++) if(r[q]!=0){z=0;break;} if(!z)break; k--; }
                    for(int j=k;j<nl;j++) ISB(L[j],L[j+1],sf[j],h->lsf?m->ismax[j]:7); low=L[k]; }
                top=low; } else top=0;
        } else {
            int k=22; while(k>0&&L[k-1]>=gr->nz) k--;
            while(k>0){ int z=1; for(int q=L[k-1];q<L[k];q++) if(r[q]!=0){z=0;break;} if(!z)break; k--; }
            for(int j=k;j<22;j++){ int x=j<21?j:20,own=j<21||k<=20; ISB(L[j],L[j+1],own?sf[x]:h->lsf?0:3,own?(h->lsf?m->ismax[x]:7):-1); }
            top=L[k];
        }
    }
    if(ms) for(int q=0;q<top;q++){ float a=l[q],c=r[q]; l[q]=a+c; r[q]=a-c; }
    gl->nz=gr->nz=gl->nz>gr->nz?gl->nz:gr->nz;
}

static void imdct(Gr *g,const Hdr *h,float *x,float *ov,float out[18][32]){
    int nl=g->bt!=2?32:g->mixed?2:0;
    if(g->bt==2){                                                    /* reorder short lines to x[3*i+w] */
        const uint8_t *S=SFBS[h->sfi]; float t[576]; int s0=g->mixed?3:0,b=3*S[s0];
        for(int s=s0;s<13;s++){ int W=S[s+1]-S[s],o=3*S[s]; for(int w=0;w<3;w++) for(int i=0;i<W;i++) t[o+3*i+w]=x[o+w*W+i]; }
        memcpy(x+b,t+b,(576-b)*sizeof*x); g->nz=576;
    }
    for(int s=1;s<nl;s++){ float *p=x+18*s; if(18*s>g->nz+8) break; for(int i=0;i<8;i++){ float u=p[-1-i],d=p[i]; p[-1-i]=u*cs[i]-d*ca[i]; p[i]=d*cs[i]+u*ca[i]; } }
    int act=(g->nz+8+17)/18; if(act>32) act=32;
    for(int s=0;s<32;s++,x+=18,ov+=18){
        float o[36];
        if(s>=act){ for(int i=0;i<18;i++){ out[i][s]=(i&s&1)?-ov[i]:ov[i]; ov[i]=0; } continue; }
        if(s<nl){
            float h18[18]; const float *W=win36[g->bt==2?0:(g->mixed&&s<2)?0:g->bt];
            for(int i=0;i<18;i++){ float a=0; for(int k=0;k<18;k++) a+=cos36[i][k]*x[k]; h18[i]=a; }
            for(int i=0;i<9;i++){ o[i]=h18[i]*W[i]; o[17-i]=-h18[i]*W[17-i]; o[18+i]=h18[9+i]*W[18+i]; o[35-i]=h18[9+i]*W[35-i]; }
        } else {
            memset(o,0,sizeof o); const float *W=win36[2];
            for(int w=0;w<3;w++){ float a[6]; for(int i=0;i<6;i++){ a[i]=0; for(int k=0;k<6;k++) a[i]+=cos12[i][k]*x[3*k+w]; }
                float *q=o+6+6*w; for(int i=0;i<3;i++){ q[i]+=a[i]*W[i]; q[5-i]-=a[i]*W[5-i]; q[6+i]+=a[3+i]*W[6+i]; q[11-i]+=a[3+i]*W[11-i]; } }
        }
        for(int i=0;i<18;i++){ float v=o[i]+ov[i]; ov[i]=o[18+i]; out[i][s]=(i&s&1)?-v:v; }
    }
}

static void dct(float *x,int n,int lv){                              /* Lee DCT-II, in place, unscaled */
    if(n==1) return;
    float a[16],b[16]; int h=n/2;
    for(int i=0;i<h;i++){ a[i]=x[i]+x[n-1-i]; b[i]=(x[i]-x[n-1-i])*lee[lv][i]; }
    dct(a,h,lv+1); dct(b,h,lv+1);
    for(int i=0;i<h-1;i++){ x[2*i]=a[i]; x[2*i+1]=b[i]+b[i+1]; }
    x[n-2]=a[h-1]; x[n-1]=b[h-1];
}
static void synth(float *V,int vp,float *s,float *out){
    float *v=V+vp; dct(s,32,0);
    for(int i=0;i<16;i++) v[i]=s[16+i];
    v[16]=0; for(int i=17;i<48;i++) v[i]=-s[48-i];
    for(int i=48;i<64;i++) v[i]=-s[i-48];
    float o[32]={0};
    for(int k=0;k<8;k++){
        const float *a=V+((vp+k*128)&1023),*b=V+((vp+k*128+64)&1023)+32,*d=D+k*64,*e=d+32;
        for(int j=0;j<32;j++) o[j]+=a[j]*d[j]+b[j]*e[j];
    }
    for(int j=0;j<32;j++) out[2*j]=o[j];
}

/* decode frame f into m->out; returns frames produced */
static int frame(M3 *m,int f){
    const uint8_t *p=m->d+m->off[f]; Hdr h; if(!header(p,&h)) return 0;
    int size=h.size; if(m->off[f]+(size_t)size>m->n) size=(int)(m->n-m->off[f]);
    int ns=h.spf,sl=h.lsf?(h.ch==1?9:17):(h.ch==1?17:32),hd=4+(h.crc?2:0);
    memset(m->out,0,sizeof m->out);
    if(hd+sl>size) return ns;
    uint8_t si[48]={0}; memcpy(si,p+hd,sl); Bits b={si,0,sl*8};
    int mdb=get(&b,h.lsf?8:9),ngr=h.lsf?1:2,scfsi[2]={0}; Gr g[2][2]; memset(g,0,sizeof g);
    get(&b,h.lsf?h.ch:(h.ch==1?5:3));
    if(!h.lsf) for(int c=0;c<h.ch;c++) scfsi[c]=get(&b,4);
    for(int r=0;r<ngr;r++) for(int c=0;c<h.ch;c++){
        Gr *q=&g[r][c]; q->p23=get(&b,12); q->big=get(&b,9); q->gg=get(&b,8); q->sfc=get(&b,h.lsf?9:4); q->ws=get(&b,1);
        if(q->ws){ q->bt=get(&b,2); q->mixed=get(&b,1); q->tab[0]=get(&b,5); q->tab[1]=get(&b,5); for(int i=0;i<3;i++) q->sbg[i]=get(&b,3);
            q->r0=q->bt==2?36:SFBL[h.sfi][8]; q->r1=576; }
        else { for(int i=0;i<3;i++) q->tab[i]=get(&b,5); int a=get(&b,4),e=get(&b,3); a+=1; e+=a+1; q->r0=SFBL[h.sfi][a>22?22:a]; q->r1=SFBL[h.sfi][e>22?22:e]; }
        if(q->bt==2&&h.sfi==1) q->r0=72;
        if(!h.lsf) q->pre=get(&b,1);
        q->sfs=get(&b,1); q->c1t=get(&b,1);
    }
    /* bit reservoir */
    int body=size-hd-sl,ok=mdb<=m->nres,keep=ok?mdb:0;
    if(!ok) keep=m->nres;
    if(keep>511) keep=511;
    memmove(m->res,m->res+m->nres-keep,keep); if(body>4096-keep) body=4096-keep;
    memcpy(m->res+keep,p+hd+sl,body); memset(m->res+keep+body,0,8); m->nres=keep+body;
    if(!ok){ for(int c=0;c<2;c++) memset(m->ov[c],0,sizeof m->ov[c]); return ns; }
    Bits q={m->res,0,m->nres*8}; int at=0;
    for(int r=0;r<ngr;r++){
        int jo=h.mode==1; float sb[2][18][32];
        for(int c=0;c<h.ch;c++){
            Gr *x=&g[r][c]; q.pos=at; int end=at+x->p23; if(end>m->nres*8) end=m->nres*8;
            if(h.lsf) scalefac2(&q,x,m->sf[c],c==1&&jo&&(h.ext&1),m->ismax); else scalefac1(&q,x,m->sf[c],r,scfsi[c]);
            huff(&q,x,&h,m->sf[c],end,jo&&(h.ext&2),m->xr[c]); at+=x->p23; if(at>m->nres*8) at=m->nres*8;
        }
        if(h.ch==2&&jo&&h.ext) stereo(m,&g[r][0],&g[r][1],&h);
        for(int c=0;c<h.ch;c++) imdct(&g[r][c],&h,m->xr[c],m->ov[c],sb[c]);
        for(int t=0;t<18;t++){
            m->vp=(m->vp-64)&1023;
            for(int c=0;c<h.ch;c++) synth(m->V[c],m->vp,sb[c][t],m->out+2*(r*576+t*32)+c);
        }
    }
    if(h.ch==1) for(int i=0;i<ns;i++) m->out[2*i+1]=m->out[2*i];
    return ns;
}
static void start(M3 *m,int f){ m->cur=f; m->nres=0; m->on=m->oi=0; memset(m->ov,0,sizeof m->ov); memset(m->V,0,sizeof m->V); }
static int rd(Dec *d,float *o,int n){
    M3 *m=d->p; int k=0;
    while(k<n&&m->left>0){
        if(m->oi>=m->on){ if(m->cur>=m->nf) break; m->on=frame(m,m->cur++); m->oi=0; if(m->skip>=m->on){ m->skip-=m->on; m->on=0; continue; } m->oi=(int)m->skip; m->skip=0; }
        int c=m->on-m->oi; if(c>n-k) c=n-k; if(c>m->left) c=(int)m->left;
        memcpy(o+2*k,m->out+2*m->oi,c*8); m->oi+=c; k+=c; m->left-=c;
    }
    return k;
}
static void sk(Dec *d,int64_t t){
    M3 *m=d->p; if(t<0)t=0; if(t>d->frames)t=d->frames; m->left=d->frames-t; t+=m->delay;
    int f=(int)(t/m->h.spf),s=f-10; if(s<0)s=0; start(m,s); m->skip=t-(int64_t)s*m->h.spf;
}
static void cl(Dec *d){ M3*m=d->p; free(m->off); free(m); free(d); }

static uint32_t be32(const uint8_t*p){ return (uint32_t)p[0]<<24|p[1]<<16|p[2]<<8|p[3]; }
static void utf(char*o,size_t cap,const uint8_t*s,size_t n){          /* ID3v2 text frame */
    if(n<2) return; int enc=*s++; n--; size_t k=0;
    if(enc==3){ while(n--&&*s&&k+1<cap) o[k++]=*s++; while(k&&((uint8_t)o[k-1]&0xC0)==0x80&&k+1>=cap) k--; o[k]=0; return; }
    if(enc==0){ text_clean(o,cap,s,n); return; }
    int be=enc==2; if(n>1&&s[0]==0xFF&&s[1]==0xFE){be=0;s+=2;n-=2;} else if(n>1&&s[0]==0xFE&&s[1]==0xFF){be=1;s+=2;n-=2;}
    for(;n>1&&k+4<cap;s+=2,n-=2){ unsigned c=be?s[0]<<8|s[1]:s[1]<<8|s[0]; if(!c)break; if(c>=0xD800&&c<0xE000)c='?';
        if(c<0x80)o[k++]=c; else if(c<0x800){o[k++]=0xC0|c>>6;o[k++]=0x80|(c&63);} else {o[k++]=0xE0|c>>12;o[k++]=0x80|((c>>6)&63);o[k++]=0x80|(c&63);} }
    o[k]=0;
}
Dec *mp3_open(const uint8_t *d,size_t n){
    size_t p=0; char ti[80]="",ar[80]="";
    while(p+10<n&&!memcmp(d+p,"ID3",3)){
        size_t sz=(size_t)(d[p+6]&127)<<21|(d[p+7]&127)<<14|(d[p+8]&127)<<7|(d[p+9]&127); int v=d[p+3]; size_t q=p+10,e=q+sz; if(e>n)e=n;
        while(v>=3&&q+10<e&&d[q]){ size_t fs=v==4?((size_t)(d[q+4]&127)<<21|(d[q+5]&127)<<14|(d[q+6]&127)<<7|(d[q+7]&127)):be32(d+q+4); if(fs>e-q-10) break;
            if(!memcmp(d+q,"TIT2",4)) utf(ti,sizeof ti,d+q+10,fs); else if(!memcmp(d+q,"TPE1",4)) utf(ar,sizeof ar,d+q+10,fs); q+=10+fs; }
        p+=10+sz;
    }
    if(p>=n) return 0;
    if(n>=128&&!memcmp(d+n-128,"TAG",3)){ if(!*ti) text_clean(ti,sizeof ti,d+n-125,30); if(!*ar) text_clean(ar,sizeof ar,d+n-95,30); n-=128; }
    /* find two consecutive matching headers */
    Hdr h,g; size_t lim=p+(1<<17); int ok=0;
    for(;p+4<n&&p<lim;p++) if(header(d+p,&h)&&h.size>4){ size_t q=p+h.size; if(q+4>n){ ok=q<=n+4&&p<64; break; } if(header(d+q,&g)&&g.rate==h.rate&&g.lsf==h.lsf){ok=1;break;} }
    if(!ok) return 0;
    M3*m=calloc(1,sizeof*m); Dec*D_=calloc(1,sizeof*D_); if(!m||!D_){free(m);free(D_);return 0;}
    init(); m->d=d; m->n=n; m->h=h; size_t first=p; int cap=0; int64_t br=0;
    while(p+4<=n){
        if(header(d+p,&g)&&g.rate==h.rate&&g.lsf==h.lsf){
            if(p+g.size>n+4) break;
            if(m->nf==cap){ cap=cap?cap*2:4096; uint32_t*t=realloc(m->off,cap*4); if(!t) break; m->off=t; }
            m->off[m->nf++]=(uint32_t)p; br+=g.br; p+=g.size;
        } else p++;
    }
    if(!m->nf){ free(m->off); free(m); free(D_); return 0; }
    /* Xing/Info + LAME gapless */
    int sl=h.lsf?(h.ch==1?9:17):(h.ch==1?17:32); const uint8_t*x=d+first+4+sl; int pad=0; m->delay=0;
    if(first+4+sl+148<n&&(!memcmp(x,"Xing",4)||!memcmp(x,"Info",4))){
        memmove(m->off,m->off+1,(--m->nf)*4); int fl=x[7],o=8+(fl&1?4:0)+(fl&2?4:0)+(fl&4?100:0)+(fl&8?4:0);
        if(x[o]=='L'||!memcmp(x+o,"Lav",3)){ int a=x[o+21]<<4|x[o+22]>>4,b=(x[o+22]&15)<<8|x[o+23]; m->delay=a+529; pad=b-529; }
    }
    D_->p=m; D_->rate=h.rate; D_->channels=h.ch; D_->kbps=(int)(br/(m->nf+(m->nf==0)));
    D_->frames=(int64_t)m->nf*h.spf-m->delay-(pad>0?pad:0); if(D_->frames<0) D_->frames=0;
    strcpy(D_->fmt,"MP3"); if(*ar&&*ti){ strcpy(D_->title,ar); strncat(D_->title," - ",4); strncat(D_->title,ti,sizeof D_->title-strlen(D_->title)-1);} else strcpy(D_->title,*ti?ti:ar);
    D_->read=rd; D_->seek=sk; D_->close=cl; sk(D_,0); return D_;
}
