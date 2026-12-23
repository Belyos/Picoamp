/* RIFF WAVE: PCM 8/16/24/32, float 32/64. MIT. */
#include "pa.h"
#include <stdlib.h>
#include <string.h>
typedef struct { const uint8_t*d; int bs,ch,bits,fl; int64_t pos,n; } W;
static uint32_t r4(const uint8_t*p){return p[0]|p[1]<<8|p[2]<<16|(uint32_t)p[3]<<24;}
static float s1(const W*w,const uint8_t*p){
    if(w->fl){ if(w->bits==64){double v;memcpy(&v,p,8);return v==v?(float)v:0;} float v;memcpy(&v,p,4);return v==v?v:0; }
    switch(w->bits){case 8:return (p[0]-128)/128.f;case 16:return (int16_t)(p[0]|p[1]<<8)/32768.f;case 24:return (int32_t)((uint32_t)p[0]<<8|p[1]<<16|(uint32_t)p[2]<<24)/2147483648.f;default:return (int32_t)r4(p)/2147483648.f;}
}
static int rd(Dec*d,float*o,int n){ W*w=d->p; int k=0; for(;k<n&&w->pos<w->n;k++,w->pos++){ const uint8_t*p=w->d+w->pos*w->bs; o[2*k]=s1(w,p); o[2*k+1]=w->ch>1?s1(w,p+w->bits/8):o[2*k]; } return k; }
static void sk(Dec*d,int64_t f){ W*w=d->p; w->pos=f<0?0:f>w->n?w->n:f; }
static void cl(Dec*d){ free(d->p); free(d); }
Dec*wav_open(const uint8_t*d,size_t n){
    if(n<44||memcmp(d,"RIFF",4)||memcmp(d+8,"WAVE",4)) return 0;
    W w={0}; int rate=0; size_t p=12,len=0;
    while(p+8<=n){ size_t s=r4(d+p+4); if(!memcmp(d+p,"data",4)){ w.d=d+p+8; len=s<n-p-8?s:n-p-8; break; }
        if(s>n-p-8) break;
        if(!memcmp(d+p,"fmt ",4)&&s>=16){ int t=d[p+8]|d[p+9]<<8; if(t==0xFFFE&&s>=26) t=d[p+32]; w.fl=t==3; if(t!=1&&t!=3) return 0; w.ch=d[p+10]|d[p+11]<<8; rate=r4(d+p+12); w.bits=d[p+22]|d[p+23]<<8; }
        p+=8+s+(s&1); }
    if(!w.d||!w.ch||w.ch>32||rate<4000||rate>768000) return 0;
    if(w.fl?(w.bits!=32&&w.bits!=64):(w.bits!=8&&w.bits!=16&&w.bits!=24&&w.bits!=32)) return 0;
    w.bs=w.ch*w.bits/8; w.n=len/w.bs; Dec*D=calloc(1,sizeof*D); W*q=malloc(sizeof*q); if(!D||!q){free(D);free(q);return 0;} *q=w;
    D->p=q; D->rate=rate; D->channels=w.ch>1?2:1; D->frames=w.n; D->kbps=(int)((int64_t)rate*w.bs*8/1000); strcpy(D->fmt,"WAV"); D->read=rd; D->seek=sk; D->close=cl; return D;
}
