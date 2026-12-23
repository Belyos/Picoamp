/* Minimal inflate + zip reader. MIT. */
#include "ui.h"
#include <stdlib.h>
#include <string.h>
typedef struct { const uint8_t*p,*e; uint32_t b; int n,err; uint8_t*o; size_t k,cap; } I;
static int bit(I*s,int n){ while(s->n<n){ if(s->p<s->e) s->b|=(uint32_t)*s->p++<<s->n; else if(++s->err>8) return 0; s->n+=8; } int v=s->b&((1u<<n)-1); s->b>>=n; s->n-=n; return v; }
typedef struct { uint16_t c[16],s[288]; } H;
static void mk(H*h,const uint8_t*l,int n){ uint16_t o[16]; memset(h->c,0,sizeof h->c); for(int i=0;i<n;i++)h->c[l[i]]++; h->c[0]=0; o[1]=0; for(int i=1;i<15;i++)o[i+1]=o[i]+h->c[i]; for(int i=0;i<n;i++)if(l[i])h->s[o[l[i]]++]=i; }
static int sym(I*s,const H*h){ int c=0,f=0,x=0; for(int l=1;l<16;l++){ c|=bit(s,1); int k=h->c[l]; if(c-k<f) return h->s[x+c-f]; x+=k; f+=k; f<<=1; c<<=1; } s->err=99; return -1; }
static int inflate_(I*s){
    static const uint16_t LB[29]={3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258},DB[30]={1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
    static const uint8_t LX[29]={0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0},OR[19]={16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
    int last; do{ last=bit(s,1); int t=bit(s,2);
        if(t==0){ s->b=0;s->n=0; if(s->e-s->p<4) return 0; int l=s->p[0]|s->p[1]<<8; s->p+=4; if(l>s->e-s->p||s->k+l>s->cap) return 0; memcpy(s->o+s->k,s->p,l); s->p+=l; s->k+=l; }
        else if(t==3) return 0; else { H L,D; uint8_t a[320]; memset(a,0,sizeof a);
            if(t==1){ int i=0; for(;i<144;i++)a[i]=8; for(;i<256;i++)a[i]=9; for(;i<280;i++)a[i]=7; for(;i<288;i++)a[i]=8; mk(&L,a,288); memset(a,5,30); mk(&D,a,30); }
            else { int nl=bit(s,5)+257,nd=bit(s,5)+1,nc=bit(s,4)+4; if(nl>286||nd>30) return 0; for(int i=0;i<nc;i++)a[OR[i]]=bit(s,3); mk(&L,a,19); memset(a,0,sizeof a); for(int i=0;i<nl+nd;){ int c=sym(s,&L); if(c<0) return 0; if(c<16)a[i++]=c; else { int v=0,r; if(c==16){ if(!i) return 0; v=a[i-1]; r=3+bit(s,2);} else r=c==17?3+bit(s,3):11+bit(s,7); if(i+r>nl+nd) return 0; while(r--)a[i++]=v; } } uint8_t q[320]; memcpy(q,a,320); mk(&D,q+nl,nd); mk(&L,q,nl); }
            for(;;){ int c=sym(s,&L); if(c<0||s->err>8) return 0; if(c<256){ if(s->k>=s->cap) return 0; s->o[s->k++]=c; } else if(c==256) break; else { c-=257; if(c>28) return 0; int l=LB[c]+bit(s,LX[c]),d=sym(s,&D); if(d<0||d>29) return 0; size_t w=DB[d]+bit(s,d<4?0:d/2-1); if(w>s->k||s->k+l>s->cap) return 0; for(;l--;s->k++) s->o[s->k]=s->o[s->k-w]; } } }
    }while(!last&&s->err<9); return s->err<9; }
static uint32_t u4(const uint8_t*p){return p[0]|p[1]<<8|p[2]<<16|(uint32_t)p[3]<<24;} static int u2(const uint8_t*p){return p[0]|p[1]<<8;}
int zip_each(const uint8_t*d,size_t n,int(*cb)(void*,const char*,uint8_t*,size_t),void*u){
    if(n<22) return 0; size_t e=n-22; while(e>0&&u4(d+e)!=0x06054b50&&n-e<66000) e--; if(u4(d+e)!=0x06054b50) return 0;
    int c=u2(d+e+10); size_t p=u4(d+e+16),tot=0;
    for(int i=0;i<c&&p+46<=n&&u4(d+p)==0x02014b50;i++){
        int m=u2(d+p+10),nl=u2(d+p+28); size_t cs=u4(d+p+20),us=u4(d+p+24),lo=u4(d+p+42); if(p+46+nl>n) break; char nm[256]; int k=nl>255?255:nl; memcpy(nm,d+p+46,k); nm[k]=0; p+=46+nl+u2(d+p+30)+u2(d+p+32);
        if(!us||us>64u<<20||(tot+=us)>200u<<20||lo+30>n||u4(d+lo)!=0x04034b50) continue; size_t q=lo+30+u2(d+lo+26)+u2(d+lo+28); if(q>n||cs>n-q) continue;
        uint8_t*o=malloc(us+8); if(!o) continue; memset(o+us,0,8); int ok=0; if(m==0){ if(cs==us){memcpy(o,d+q,us);ok=1;} } else if(m==8){ I s={d+q,d+q+cs,0,0,0,o,0,us}; ok=inflate_(&s)||s.k==us; if(s.k<us) memset(o+s.k,0,us-s.k); }
        if(ok){ int r=cb(u,nm,o,us); if(r==2) return 1; if(r) continue; } free(o); }
    return 1;
}
