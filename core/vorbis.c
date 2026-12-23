/* Vorbis I decoder, written for Picoamp after the Vorbis I format for Picoamp. MIT. */
#include "ogg.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#define PI 3.14159265358979323846
#define MIN(a,b) ((a)<(b)?(a):(b))
static uint32_t le(const uint8_t *p,int n){ uint32_t v=0; while(n--) v=v<<8|p[n]; return v; }

/* ---- bit reader, LSB first; reading past the end sets eop ---- */
typedef struct { const uint8_t *d; size_t n,o; uint64_t c; int k,eop; } B;
static NOIN void fill(B *b){
    if(b->n-b->o>=8){
        const uint8_t *q=b->d+b->o; int k=(63-b->k)>>3;
        uint32_t l=q[0]|q[1]<<8|q[2]<<16|(uint32_t)q[3]<<24,h=q[4]|q[5]<<8|q[6]<<16|(uint32_t)q[7]<<24;
        b->c|=((uint64_t)h<<32|l)<<b->k; b->o+=k; b->k+=k*8;
    } else while(b->k<=56&&b->o<b->n){ b->c|=(uint64_t)b->d[b->o++]<<b->k; b->k+=8; }
}
static NOIN uint32_t get(B *b,int n){
    if(b->k<n){ fill(b); if(b->k<n){ b->eop=1; b->k=0; b->c=0; b->n=b->o; return 0; } }
    uint32_t v=(uint32_t)(b->c&(((uint64_t)1<<n)-1)); b->c>>=n; b->k-=n; return v;
}
static int ilog(uint32_t v){ int n=0; while(v){ n++; v>>=1; } return n; }
static uint32_t rev(uint32_t v){ v=v>>16|v<<16; v=(v>>8&0xFF00FF)|(v&0xFF00FF)<<8; v=(v>>4&0xF0F0F0F)|(v&0xF0F0F0F)<<4; v=(v>>2&0x33333333)|(v&0x33333333)<<2; return (v>>1&0x55555555)|(v&0x55555555)<<1; }

/* ---- setup data ---- */
#define FB 10
typedef struct { uint32_t code,e; } Long;                         /* e: entry<<6|length */
typedef struct { int dim,n,nl,mask; uint32_t *fast; Long *lng; float *vq; } Book;
typedef struct { int type,np,nx,mult; uint8_t cls[31],cdim[16],csub[16],cbook[16]; int16_t sub[16][8]; uint16_t x[65]; uint8_t ord[65],lo[65],hi[65];
    int order,rate,bark,ab,ao,nb; uint8_t bk[16]; } Floor;
typedef struct { int type,nc,book,pass; uint32_t beg,end,ps; int16_t b[64][8]; } Res;
typedef struct { int nsub,ncp; uint8_t mag[256],ang[256],mux[32],fl[16],rs[16]; } Map;
typedef struct Blk { struct Blk *next; } Blk;
typedef struct {
    Ogg o; Blk *mem; int ch,rate,bs[2],nb,nf,nr,nm,nmode; Book *bk; Floor *fl; Res *rs; Map *map; uint8_t mode[64],mbig[64];
    float *win[2],*tw[2],*x[32],*prev[32],*out,*tmp,*lsp,mix[32][2]; uint8_t *cls; int pm;    /* pm: half size of the previous block, 0 = none */
    int on,oi; int64_t base,skip,left;
} V;
static float DB[256];
static void *al(V *v,size_t n){ Blk *b=calloc(1,n+16); if(!b) return 0; b->next=v->mem; v->mem=b; return (char*)b+16; }
static int cmp(const void *a,const void *b){ uint32_t x=((const Long*)a)->code,y=((const Long*)b)->code; return x<y?-1:x>y; }

static COLD int book(V *v,B *b,Book *k,size_t *room){
    if(get(b,24)!=0x564342) return 0;
    k->dim=get(b,16); k->n=get(b,24); size_t n=k->n; if(!n||!k->dim||n>*room) return 0;
    *room-=n; uint8_t *len=calloc(1,n); if(!len) return 0;
    int used=0,mx=0,ok=0,one=0;
    if(get(b,1)){ int l=get(b,5)+1; for(size_t i=0;i<n;l++){ size_t c=get(b,ilog((uint32_t)(n-i))); if(c>n-i||l>32||b->eop) goto out; memset(len+i,l,c); i+=c; if(c){ used+=(int)c; mx=l; one=(int)i-1; } } }
    else { int sp=get(b,1); for(size_t i=0;i<n;i++) if(!sp||get(b,1)){ len[i]=get(b,5)+1; if(len[i]>mx) mx=len[i]; used++; one=(int)i; } }
    if(b->eop) goto out;
    int fb=mx<FB?mx:FB; k->mask=(1<<fb)-1; k->fast=al(v,((size_t)4)<<fb); if(!k->fast) goto out;
    for(size_t i=0;i<n;i++) k->nl+=len[i]>fb;
    if(k->nl&&!(k->lng=al(v,k->nl*sizeof(Long)))) goto out;
    if(used==1){ k->nl=0; for(int i=0;i<=k->mask;i++) k->fast[i]=(uint32_t)one<<6|len[one]; }
    else { uint32_t av[33]={0},has=1; int q=0; uint64_t hs=has;             /* av[l]: the one free node at depth l */
        for(size_t i=0;i<n;i++) if(len[i]){
            int l=len[i],j=l; while(j>=0&&!(hs>>j&1)) j--; if(j<0) goto out;
            uint32_t c=av[j],e=(uint32_t)i<<6|l; hs&=~((uint64_t)1<<j); while(++j<=l){ av[j]=c|1u<<(32-j); hs|=(uint64_t)1<<j; }
            if(l>fb){ k->lng[q].code=c; k->lng[q++].e=e; } else for(uint32_t r=rev(c);r<=(uint32_t)k->mask;r+=1u<<l) k->fast[r]=e; }
        if(q) qsort(k->lng,q,sizeof(Long),cmp); }
    int t=get(b,4); if(t>2) goto out;
    if(t){
        uint32_t f[2]; float mn[2]; for(int i=0;i<2;i++){ f[i]=get(b,16); f[i]|=get(b,16)<<16; mn[i]=(float)ldexp((f[i]>>31?-1.:1.)*(f[i]&0x1FFFFF),(int)(f[i]>>21&0x3FF)-788); }
        int vb=get(b,4)+1,sq=get(b,1); size_t nv=n*k->dim,d=k->dim;
        if(nv>*room) goto out;
        *room-=nv;
        if(t==1) for(nv=1;;nv++){ uint64_t p=1; for(size_t i=0;i<d&&p<=n;i++) p*=nv+1; if(p>n) break; }
        uint16_t *m=malloc(nv*2); if(!m) goto out;
        for(size_t i=0;i<nv;i++) m[i]=(uint16_t)get(b,vb);
        if(!b->eop&&(k->vq=al(v,n*d*4))) for(size_t i=0;i<n;i++){ float last=0; size_t div=1;
            for(size_t j=0;j<d;j++){ size_t q=t==1?i/div%nv:i*d+j; float z=m[q]*mn[1]+mn[0]+last; if(sq) last=z; k->vq[i*d+j]=z; if(t==1&&div<=n) div*=nv; } }
        free(m); if(!k->vq) goto out;
    }
    ok=!b->eop;
out: free(len); return ok;
}
static NOIN uint32_t slow(B *b,const Book *k){                    /* codes longer than FB bits: binary search */
    uint32_t r=rev((uint32_t)b->c); int lo=-1,hi=k->nl; while(hi-lo>1){ int m=(lo+hi)>>1; if(k->lng[m].code<=r) lo=m; else hi=m; }
    return lo<0||(uint64_t)(r^k->lng[lo].code)>>(32-(k->lng[lo].e&63))?63:k->lng[lo].e;
}
static inline int huff(B *b,const Book *k){
    if(b->k<32) fill(b);
    uint32_t e=k->fast[b->c&k->mask]; if(!e) e=slow(b,k);
    int l=e&63; if(l>b->k||l==63){ b->eop=1; return -1; }
    b->c>>=l; b->k-=l; return (int)(e>>6);
}
static COLD int floor_setup(V *v,B *b,Floor *f){
    f->type=get(b,16);
    if(f->type==0){
        f->order=get(b,8); f->rate=get(b,16); f->bark=get(b,16); f->ab=get(b,6); f->ao=get(b,8); f->nb=get(b,4)+1;
        for(int i=0;i<f->nb;i++){ f->bk[i]=get(b,8); if(f->bk[i]>=v->nb||!v->bk[f->bk[i]].vq) return 0; }
        return f->order&&f->rate&&f->bark&&!b->eop;
    }
    if(f->type!=1) return 0;
    int mx=-1; f->np=get(b,5); for(int i=0;i<f->np;i++){ f->cls[i]=get(b,4); if(f->cls[i]>mx) mx=f->cls[i]; }
    for(int c=0;c<=mx;c++){
        f->cdim[c]=get(b,3)+1; f->csub[c]=get(b,2); if(f->csub[c]&&(f->cbook[c]=get(b,8))>=v->nb) return 0;
        for(int i=0;i<1<<f->csub[c];i++) if((f->sub[c][i]=(int16_t)(get(b,8)-1))>=v->nb) return 0; }
    f->mult=get(b,2)+1; int rb=get(b,4),n=2; f->x[1]=1<<rb;
    for(int i=0;i<f->np;i++) for(int j=f->cdim[f->cls[i]];j--;){ if(n==65) return 0; f->x[n++]=get(b,rb); }
    f->nx=n;
    for(int i=0;i<n;i++){
        int j=i,l=0,h=1; for(;j&&f->x[f->ord[j-1]]>f->x[i];j--) f->ord[j]=f->ord[j-1]; f->ord[j]=i;
        if(j&&f->x[f->ord[j-1]]==f->x[i]) return 0;
        for(int q=2;q<i;q++){ if(f->x[q]<f->x[i]&&f->x[q]>f->x[l]) l=q; if(f->x[q]>f->x[i]&&f->x[q]<f->x[h]) h=q; }
        f->lo[i]=l; f->hi[i]=h; }
    return !b->eop;
}
static COLD int setup(V *v,const uint8_t *p,size_t n){
    B q={p,n,7,0,0,0},*b=&q; size_t room=1<<22; int c=v->ch;
    v->nb=get(b,8)+1; if(!(v->bk=al(v,v->nb*sizeof(Book)))) return 0;
    for(int i=0;i<v->nb;i++) if(!book(v,b,&v->bk[i],&room)) return 0;
    for(int i=get(b,6)+1;i--;) if(get(b,16)) return 0;
    v->nf=get(b,6)+1; if(!(v->fl=al(v,v->nf*sizeof(Floor)))) return 0;
    for(int i=0;i<v->nf;i++) if(!floor_setup(v,b,&v->fl[i])) return 0;
    v->nr=get(b,6)+1; if(!(v->rs=al(v,v->nr*sizeof(Res)))) return 0;
    for(int i=0;i<v->nr;i++){
        Res *r=&v->rs[i]; int cas[64]; r->type=get(b,16); r->beg=get(b,24); r->end=get(b,24); r->ps=get(b,24)+1; r->nc=get(b,6)+1; r->book=get(b,8);
        if(r->type>2||r->book>=v->nb||r->end<r->beg) return 0;
        for(int j=0;j<r->nc;j++){ cas[j]=get(b,3); if(get(b,1)) cas[j]|=get(b,5)<<3; }
        for(int j=0;j<r->nc;j++) for(int k=0;k<8;k++){ r->b[j][k]=-1; if(cas[j]>>k&1){ int z=get(b,8); if(z>=v->nb||!v->bk[z].vq) return 0; r->b[j][k]=z; if(k>=r->pass) r->pass=k+1; } }
    }
    v->nm=get(b,6)+1; if(!(v->map=al(v,v->nm*sizeof(Map)))) return 0;
    for(int i=0;i<v->nm;i++){
        Map *m=&v->map[i]; if(get(b,16)) return 0;
        m->nsub=get(b,1)?get(b,4)+1:1;
        if(get(b,1)){ m->ncp=get(b,8)+1; int l=ilog(c-1); for(int j=0;j<m->ncp;j++){ m->mag[j]=get(b,l); m->ang[j]=get(b,l); if(m->mag[j]==m->ang[j]||m->mag[j]>=c||m->ang[j]>=c) return 0; } }
        if(get(b,2)) return 0;
        if(m->nsub>1) for(int j=0;j<c;j++) if((m->mux[j]=get(b,4))>=m->nsub) return 0;
        for(int j=0;j<m->nsub;j++){ get(b,8); m->fl[j]=get(b,8); m->rs[j]=get(b,8); if(m->fl[j]>=v->nf||m->rs[j]>=v->nr) return 0; }
    }
    v->nmode=get(b,6)+1;
    for(int i=0;i<v->nmode;i++){ v->mbig[i]=get(b,1); if(get(b,16)||get(b,16)||(v->mode[i]=get(b,8))>=v->nm) return 0; }
    return get(b,1)&&!b->eop;
}

/* ---- IMDCT: DCT-IV of size m through a complex FFT of size m/2 (radix 4 Stockham, split re/im) ---- */
static COLD void mkwin(V *v,int i){
    int m=v->bs[i]/2,h=m/2; float *w=v->win[i],*t=v->tw[i];
    for(int j=0;j<m;j++){ double s=sin(PI/2/m*(j+.5)); w[j]=(float)sin(PI/2*s*s); }
    for(int j=0;j<h;j++){ double a=PI*(j+.125)/m,c=2*PI*j/h; t[j]=(float)cos(a); t[h+j]=(float)sin(a); t[2*h+j]=(float)cos(c); t[3*h+j]=(float)sin(c); }
}
static void fft(float *restrict xr,float *restrict xi,float *restrict yr,float *restrict yi,int n,const float *wr,const float *wi){
    int s=1,l=n; float *ar=xr,*ai=xi,*br=yr,*bi=yi;
    for(;l>=4;l/=4,s*=4){
        int q=l/4;
        for(int p=0;p<q;p++){
            float c1=wr[p*s],s1=wi[p*s],c2=wr[2*p*s],s2=wi[2*p*s],c3=c1*c2-s1*s2,s3=c1*s2+s1*c2;
            const float *restrict r=ar+s*p,*restrict i=ai+s*p; float *restrict u=br+4*s*p,*restrict v=bi+4*s*p; int d=s*q;
            for(int k=0;k<s;k++){
                float a=r[k]+r[k+2*d],b=i[k]+i[k+2*d],e=r[k]-r[k+2*d],f=i[k]-i[k+2*d],g=r[k+d]+r[k+3*d],h=i[k+d]+i[k+3*d],x=i[k+d]-i[k+3*d],y=r[k+3*d]-r[k+d];
                u[k]=a+g; v[k]=b+h;
                float z=e+x,w=f+y; u[k+s]=z*c1+w*s1; v[k+s]=w*c1-z*s1;
                z=a-g; w=b-h; u[k+2*s]=z*c2+w*s2; v[k+2*s]=w*c2-z*s2;
                z=e-x; w=f-y; u[k+3*s]=z*c3+w*s3; v[k+3*s]=w*c3-z*s3; }
        }
        float *t=ar; ar=br; br=t; t=ai; ai=bi; bi=t;
    }
    if(l==2){ for(int k=0;k<s;k++){ float a=ar[k],b=ar[k+s],c=ai[k],d=ai[k+s]; br[k]=a+b; br[k+s]=a-b; bi[k]=c+d; bi[k+s]=c-d; } ar=br; ai=bi; }
    if(ar!=xr){ memcpy(xr,ar,n*sizeof*xr); memcpy(xi,ai,n*sizeof*xi); }
}
static void dct4(float *x,float *tmp,int m,const float *t){
    int h=m/2; float *restrict r=tmp,*restrict i=tmp+h; const float *c=t,*s=t+h;
    for(int j=0;j<h;j++){ float a=x[2*j],b=x[m-1-2*j]; r[j]=a*c[j]+b*s[j]; i[j]=b*c[j]-a*s[j]; }
    fft(r,i,tmp+m,tmp+m+h,h,t+2*h,t+3*h);
    for(int j=0;j<h;j++){ x[2*j]=r[j]*c[j]+i[j]*s[j]; x[m-1-2*j]=r[j]*s[j]-i[j]*c[j]; }
}

/* ---- packet decoding ---- */
static COLD int floor0(V *v,B *b,const Floor *f,float *c,float *amp){           /* returns 0 if the channel is silent */
    uint32_t a=get(b,f->ab>31?31:f->ab); if(!a) return 0;
    uint32_t bn=get(b,ilog(f->nb)); if(b->eop||(int)bn>=f->nb) return 0;
    const Book *k=&v->bk[f->bk[bn]]; float last=0;
    for(int i=0;i<f->order;){ int e=huff(b,k); if(e<0) return 0; const float *q=k->vq+(size_t)e*k->dim; for(int j=0;j<k->dim&&i<f->order;j++) c[i++]=q[j]+last; last=c[i-1]; }
    *amp=(float)(a*(double)f->ao/(double)(((uint64_t)1<<f->ab)-1)); return 1;
}
static double bark(double x){ return 13.1*atan(.00074*x)+2.24*atan(.0000000185*x*x)+.0001*x; }
static COLD void curve0(const Floor *f,const float *c,float amp,float *x,int n){
    double top=f->bark/bark(.5*f->rate); float cc[256],g=0; int last=-1; for(int i=0;i<f->order;i++) cc[i]=2*cosf(c[i]);
    for(int i=0;i<n;i++){
        int m=(int)(bark((double)f->rate*i/(2.*n))*top); if(m>=f->bark) m=f->bark-1;
        if(m!=last){ last=m; double w=2*cos(PI*m/f->bark),p=.5,q=.5; int j=0;
            for(;j+1<f->order;j+=2){ q*=cc[j]-w; p*=cc[j+1]-w; }
            if(j<f->order){ q*=cc[j]-w; p=p*p*(4-w*w); q=q*q; } else { p=p*p*(2-w); q=q*q*(2+w); }
            g=(float)exp(.11512925*(amp/sqrt(p+q)-f->ao)); }
        x[i]*=g; }
}
static const uint16_t RNG[4]={256,128,86,64};
static int floor1(V *v,B *b,const Floor *f,int16_t *y){                      /* y: final value, negative = unused point */
    int rg=RNG[f->mult-1],l=ilog(rg-1),n=2; if(!get(b,1)) return 0;
    y[0]=get(b,l); y[1]=get(b,l);
    for(int i=0;i<f->np;i++){
        int c=f->cls[i],s=f->csub[c],e=0; if(s&&(e=huff(b,&v->bk[f->cbook[c]]))<0) return 0;
        for(int j=f->cdim[c];j--;e>>=s){ int k=f->sub[c][e&((1<<s)-1)],z=0; if(k>=0&&(z=huff(b,&v->bk[k]))<0) return 0; y[n++]=z>1023?1023:z; } }
    if(b->eop) return 0;
    uint8_t on[65]={1,1};
    for(int i=2;i<n;i++){
        int a=f->lo[i],h=f->hi[i],dy=y[h]-y[a],o=abs(dy)*(f->x[i]-f->x[a])/(f->x[h]-f->x[a]),p=dy<0?y[a]-o:y[a]+o,r=y[i],up=rg-p,m=up<p?up:p;
        if(r){ on[a]=on[h]=on[i]=1; p=r>=2*m?(up>p?r:rg-1-r):r&1?p-(r+1)/2:p+r/2; if(p<0) p=0; if(p>=rg) p=rg-1; }
        y[i]=p; }
    for(int i=0;i<n;i++) if(!on[i]) y[i]=-1;
    return 1;
}
static void curve1(const Floor *f,const int16_t *Y,float *x,int n){
    int lx=0,ly=MIN(Y[0]*f->mult,255);
    for(int i=1;i<f->nx&&lx<n;i++){
        int k=f->ord[i]; if(Y[k]<0) continue;
        int hx=f->x[k],hy=MIN(Y[k]*f->mult,255),dx=hx-lx,dy=hy-ly,s=dy/dx,e=abs(dy)-abs(s)*dx,u=dy<0?-1:1,r=0,y=ly,to=hx<n?hx:n;
        for(int j=lx;j<to;j++){ x[j]*=DB[y]; y+=s; if((r+=e)>=dx){ r-=dx; y+=u; } }
        lx=hx; ly=hy; }
    for(;lx<n;lx++) x[lx]*=DB[ly];
}
static void residue(V *v,B *b,const Res *r,float **x,const uint8_t *off,int ch,int n){
    int C=ch; if(r->type==2){ int any=0; for(int i=0;i<ch;i++) any|=!off[i]; if(!any) return; n*=ch; C=1; }
    int beg=r->beg<(uint32_t)n?(int)r->beg:n,end=r->end<(uint32_t)n?(int)r->end:n,ps=(int)r->ps,np=(end-beg)/ps; if(!np) return;
    const Book *cb=&v->bk[r->book]; uint8_t *cls=v->cls;
    for(int s=0;s<r->pass;s++) for(int p=0;p<np;){
        if(!s) for(int j=0;j<C;j++) if(r->type==2||!off[j]){ int e=huff(b,cb); if(e<0) return; for(int i=cb->dim;i--;e/=r->nc) if(i<np-p) cls[j*np+p+i]=e%r->nc; }
        for(int i=0;i<cb->dim&&p<np;i++,p++) for(int j=0;j<C;j++){
            if(r->type<2&&off[j]) continue;
            int z=r->b[cls[j*np+p]][s],o=beg+p*ps,d; if(z<0) continue;
            const Book *k=&v->bk[z]; const float *q; d=k->dim; int e;
            if(r->type==0){ int st=ps/d; for(int a=0;a<st;a++){ if((e=huff(b,k))<0) return; q=k->vq+(size_t)e*d; for(int c=0;c<d;c++) x[j][o+a+c*st]+=q[c]; } }
            else if(r->type==1){ float *w=x[j]+o; for(int a=0;a<ps;){ if((e=huff(b,k))<0) return; q=k->vq+(size_t)e*d; for(int c=0;c<d&&a<ps;c++) w[a++]+=q[c]; } }
            else if(ch==2&&!((d|o|ps)&1)){ float *l=x[0]+o/2,*w=x[1]+o/2; for(int a=0;a<ps/2;){ if((e=huff(b,k))<0) return; q=k->vq+(size_t)e*d; for(int c=0;c<d&&a<ps/2;c+=2,a++){ l[a]+=q[c]; w[a]+=q[c+1]; } } }
            else { int c=o%ch,t=o/ch; for(int a=0;a<ps;){ if((e=huff(b,k))<0) return; q=k->vq+(size_t)e*d; for(int g=0;g<d&&a<ps;g++,a++){ x[c][t]+=q[g]; if(++c==ch){ c=0; t++; } } } }
        }
    }
}
static int mode(const V *v,const uint8_t *p,size_t n){ if(!n||(p[0]&1)) return -1; int m=p[0]>>1&((1<<ilog(v->nmode-1))-1); return m<v->nmode?m:-1; }
/* decode a packet into v->out, returns the number of frames or -1 if it is no audio packet */
static int packet(V *v,const uint8_t *p,size_t n){
    int md=mode(v,p,n),ch=v->ch,big,M; if(md<0) return -1;
    B q={p,n,0,0,0,0},*b=&q; get(b,1+ilog(v->nmode-1)); big=v->mbig[md]; if(big) get(b,2);
    if(b->eop) return -1;
    M=v->bs[big]/2; const Map *m=&v->map[v->mode[md]]; int16_t Y[32][65]; float amp[32]; uint8_t off[32],off2[32];
    for(int c=0;c<ch;c++){ const Floor *f=&v->fl[m->fl[m->mux[c]]]; off2[c]=off[c]=!(f->type?floor1(v,b,f,Y[c]):floor0(v,b,f,v->lsp+256*c,&amp[c])); memset(v->x[c],0,M*sizeof(float)); }
    for(int i=0;i<m->ncp;i++) if(!off[m->mag[i]]||!off[m->ang[i]]) off[m->mag[i]]=off[m->ang[i]]=0;
    for(int s=0;s<m->nsub;s++){ float *x[32]; uint8_t o[32]; int k=0; for(int c=0;c<ch;c++) if(m->mux[c]==s){ x[k]=v->x[c]; o[k++]=off[c]; } if(k&&!b->eop) residue(v,b,&v->rs[m->rs[s]],x,o,k,M); }
    for(int i=m->ncp;i--;){ float *restrict a=v->x[m->mag[i]],*restrict e=v->x[m->ang[i]];
        for(int j=0;j<M;j++){ float g=a[j],h=e[j],s=g>0?h:-h; a[j]=h>0?g:g+s; e[j]=h>0?g-s:g; } }
    int P=v->pm,S=P<M?P:M,on=P?(P+M)/2:0; const float *w=v->win[S*2==v->bs[1]];
    if(ch!=2) memset(v->out,0,on*8);
    for(int c=0;c<ch;c++){
        float *x=v->x[c],*pr=v->prev[c],*o=ch==2?v->out+c:v->tmp+4096*2; int st=ch==2?2:1;
        if(off2[c]) memset(x,0,M*sizeof(float));
        else { const Floor *f=&v->fl[m->fl[m->mux[c]]]; if(f->type) curve1(f,Y[c],x,M); else curve0(f,v->lsp+256*c,amp[c],x,M); dct4(x,v->tmp,M,v->tw[big]); }
        if(P){
            int f=(P-S)/2,h=S/2; for(int j=0;j<f;j++) o[j*st]=-pr[P/2-1-j];
            const float *a=pr+h-1,*e=x+M-h; float *y=o+f*st;
            for(int j=0;j<h;j++){ float g=a[-j],k=e[j],u=w[j],t=w[S-1-j]; y[j*st]=k*u-g*t; y[(S-1-j)*st]=-(g*u+k*t); }
            y+=S*st; for(int j=0;j<(M-S)/2;j++) y[j*st]=-x[M-1-h-j];
            if(ch==1) for(int j=0;j<on;j++) v->out[2*j]=v->out[2*j+1]=o[j];
            else if(ch>2) for(int j=0;j<on;j++){ v->out[2*j]+=o[j]*v->mix[c][0]; v->out[2*j+1]+=o[j]*v->mix[c][1]; }
        }
        memcpy(pr,x,M/2*sizeof(float));
    }
    for(int i=0;i<2*on;i++){ float z=v->out[i]; if(!(z<64&&z>-64)) v->out[i]=0; }
    v->pm=M; return on;
}
static int rd(Dec *d,float *o,int n){
    V *v=d->p; int k=0;
    while(k<n&&v->left>0){
        if(v->oi>=v->on){
            const uint8_t *p; size_t l; v->oi=v->on=0; if(!ogg_packet(&v->o,&p,&l)) break;
            int g=packet(v,p,l); if(g<0) continue;
            if(v->skip>=g){ v->skip-=g; continue; }
            v->on=g; v->oi=(int)v->skip; v->skip=0; }
        int c=v->on-v->oi; if(c>n-k) c=n-k; if(c>v->left) c=(int)v->left;
        memcpy(o+2*k,v->out+2*v->oi,c*8); v->oi+=c; k+=c; v->left-=c;
    }
    return k;
}
/* granule position at which output starts when decoding from the current place; -1 = unknown */
static COLD int64_t origin(V *v,int64_t *sum,int *eos){
    const uint8_t *p; size_t l; int last=0; *sum=0;
    for(int i=0;i<100000&&ogg_packet(&v->o,&p,&l);i++){
        int m=mode(v,p,l); if(m>=0){ int b=v->bs[v->mbig[m]]; if(last) *sum+=(last+b)/4; last=b; }
        if(last&&v->o.pgran>=0){ *eos=v->o.peos; return v->o.pgran-*sum; } }
    return -1;
}
static COLD void sk(Dec *d,int64_t t){
    V *v=d->p; int64_t e=d->frames?d->frames:INT64_MAX,want,s; int eos; if(t<0) t=0; if(t>e) t=e;
    v->left=e-t; v->on=v->oi=0; v->pm=0; want=t+(v->base>0?v->base:0);
    for(int64_t w=want,step=1;;step*=4){
        int64_t g=ogg_find(&v->o,w); size_t at=v->o.next;
        if(g<0||at<=v->o.first){ ogg_goto(&v->o,v->o.first); v->skip=t+(v->base<0?-v->base:0); return; }
        int64_t q=origin(v,&s,&eos); ogg_goto(&v->o,at);
        if(q>=0&&!eos&&q<=want){ v->skip=want-q; return; }
        w=g-step; }
}
static void cl(Dec *d){ V *v=d->p; while(v->mem){ Blk *b=v->mem->next; free(v->mem); v->mem=b; } free(v->o.buf); free(v); free(d); }
COLD Dec *vorbis_open(const uint8_t *d,size_t n){
    static const char *const LAY[9]={"","L","LR","LCR","LRlr","LCRlr","LCRlr-","LCRlrm-","LCRlrlr-"};
    if(n<58||memcmp(d,"OggS",5)) return 0;
    V *v=calloc(1,sizeof *v); Dec *D=calloc(1,sizeof *D); if(!v||!D){ free(v); free(D); return 0; }
    const uint8_t *p; size_t l,at=0; int eos=0; int64_t s,e; D->p=v; v->o.d=d; v->o.n=n;
    for(v->o.any=1;;at=v->o.next){                                             /* first Vorbis stream among the leading BOS pages */
        if(!ogg_page(&v->o,at,at+65536)||!(v->o.flags&2)) goto bad;
        p=d+v->o.body; l=v->o.next-v->o.body; if(l>=30&&!memcmp(p,"\1vorbis",7)) break; }
    v->ch=p[11]; v->rate=(int)le(p+12,4); v->bs[0]=1<<(p[28]&15); v->bs[1]=1<<(p[28]>>4);
    if(le(p+7,4)||!v->ch||v->ch>32||v->rate<1000||v->rate>768000||v->bs[0]<64||v->bs[1]>8192||v->bs[0]>v->bs[1]) goto bad;
    v->o.any=0; v->o.serial=le(d+v->o.page+14,4); v->o.seg=v->o.nseg; v->o.synced=1;
    do if(!ogg_packet(&v->o,&p,&l)) goto bad; while(l<7||memcmp(p,"\3vorbis",7));
    tag_title(D,p+7,l-7);
    do if(!ogg_packet(&v->o,&p,&l)) goto bad; while(l<7||memcmp(p,"\5vorbis",7));
    if(!setup(v,p,l)) goto bad;
    v->o.first=v->o.seg<v->o.nseg?v->o.page:v->o.next;
    int c=v->ch,M=v->bs[1]/2; float *f=al(v,((size_t)c*(M+M/2)+2*M)*4);
    v->out=f; v->cls=al(v,(size_t)c*M); v->lsp=al(v,(size_t)c*1024); v->tmp=al(v,4096*3*4); if(!f||!v->cls||!v->lsp||!v->tmp) goto bad;
    f+=2*M; for(int i=0;i<c;i++){ v->x[i]=f; f+=M; v->prev[i]=f; f+=M/2; }
    for(int i=0;i<2;i++){ v->win[i]=al(v,v->bs[i]*6); if(!v->win[i]) goto bad; v->tw[i]=v->win[i]+v->bs[i]/2; mkwin(v,i); }
    for(int i=0;i<256;i++) DB[i]=(float)pow(10,(i-255)*.02734375);
    mix_set(LAY[c>8?0:c],c,v->mix);
    v->base=origin(v,&s,&eos); if(v->base<0&&eos) v->base=0;
    if(v->base==-1&&!s) goto bad;
    e=ogg_end(&v->o); if(v->base>0) e-=v->base;
    D->frames=e>0?e:0; D->rate=v->rate; D->channels=c>1?2:1;
    if(D->frames) D->kbps=(int)((double)(v->o.n-v->o.first)*8*v->rate/D->frames/1000);
    strcpy(D->fmt,"Vorbis"); D->read=rd; D->seek=sk; D->close=cl; sk(D,0); return D;
bad: cl(D); return 0;
}
