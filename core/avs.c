/* Plays Winamp AVS presets. Original implementation for Picoamp, written from knowledge of the preset file layout and of
   what the effects look like; no code from other players. MIT.
   Layouts marked (?) are from memory and were never checked against a real file. */
#include "avs.h"
#include "expr.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define PI 3.14159265358979
#define NP 64
#ifdef __clang__
#define SMALL __attribute__((minsize))      /* not worth unrolling */
#else
#define SMALL
#endif
typedef struct E E; typedef struct Def Def;
struct E { const Def*d; int p[NP],nc,nk,gen,st[8]; int met; uint32_t sum; uint32_t*col; Ex*x; void*b; E**k; uint32_t*own; double f[8]; };
struct Def { int id; const char*name,*fmt,*vars; void(*fn)(Avs*,E*); };
struct Avs { E*root; int w,h,n,gen,beat,lm,la,lw,cnt,depth; uint32_t*fb,*tmp,*sav[8]; const ScopeIn*in; double dt; float osc[3][576],sp[3][576]; char*rep; int cap,want; E*wat; char*err; int ecap,epos; };
enum { B_REPL,B_ADD,B_MAX,B_AVG,B_SUB,B_BUS,B_MUL,B_ADJ,B_XOR,B_MIN,B_LINE,B_PIX,B_BUF,B_IGN };   /* 0-9: numbering of "set render mode" */

/* ---------------- pixels: 0x00RRGGBB, top byte always 0 ---------------- */
static inline int c8(int v){ return v<0?0:v>255?255:v; }
static inline uint32_t rgb(int r,int g,int b){ return (uint32_t)(r<<16|g<<8|b); }
static inline uint32_t mixp(uint32_t a,uint32_t b,uint32_t f){ uint32_t m=0xFF00FF; return (((a&m)*(256-f)+(b&m)*f)>>8&m)|(((a>>8&m)*(256-f)+(b>>8&m)*f)&~m&0xFFFFFF); }   /* f 0..256 */
static inline uint32_t scl(uint32_t a,uint32_t f){ return ((a&0xFF00FF)*f>>8&0xFF00FF)|((a&0xFF00)*f>>8&0xFF00); }
static inline uint32_t avgp(uint32_t a,uint32_t b){ return (a>>1&0x7F7F7F)+(b>>1&0x7F7F7F); }
static inline uint32_t addp(uint32_t a,uint32_t b){ uint32_t s=((a&0x7F7F7F)+(b&0x7F7F7F))^((a^b)&0x808080),c=((a&b)|((a|b)&~s))&0x808080; return (s|((c<<1)-(c>>7)))&0xFFFFFF; }   /* saturating */
static uint32_t bl(int m,uint32_t d,uint32_t s,int a){
    switch(m){ case B_REPL: return s; case B_ADD: return addp(d,s); case B_AVG: return avgp(d,s); case B_XOR: return d^s; case B_ADJ: return mixp(d,s,(uint32_t)(a+(a>>7))); case B_IGN: return d; }
    uint32_t o=0; for(int k=0;k<24;k+=8){ int x=d>>k&255,y=s>>k&255; x=m==B_MAX?(x>y?x:y):m==B_SUB?x-y:m==B_BUS?y-x:m==B_MUL?(x*y+255)>>8:x<y?x:y; o|=(uint32_t)c8(x)<<k; } return o; }
static void blit(uint32_t*restrict dst,const uint32_t*restrict src,int w,int h,int m,int a){
    size_t n=(size_t)w*h; uint8_t*restrict D=(uint8_t*)dst; const uint8_t*restrict S=(const uint8_t*)src; int A=a+(a>>7),I=256-A;
    #define BL(e) for(size_t i=0;i<n*4;i++){ int x=D[i],y=S[i]; D[i]=(uint8_t)(e); } break;
    switch(m){ case B_REPL: memcpy(dst,src,n*4); break; case B_ADD: BL(x+y>255?255:x+y) case B_MAX: BL(x>y?x:y) case B_MIN: BL(x<y?x:y) case B_AVG: BL((x>>1)+(y>>1)) case B_SUB: BL(x>y?x-y:0) case B_BUS: BL(y>x?y-x:0) case B_MUL: BL((x*y+255)>>8) case B_XOR: BL(x^y) case B_ADJ: BL((x*I+y*A)>>8)
    case B_LINE: for(int y=0;y<h;y+=2) memcpy(dst+(size_t)y*w,src+(size_t)y*w,(size_t)w*4); break;
    case B_PIX: for(int y=0;y<h;y++) for(int x=y&1;x<w;x+=2) dst[(size_t)y*w+x]=src[(size_t)y*w+x]; break; } }
static void fill(Avs*a,uint32_t c,int m){ for(int i=0;i<a->n;i++) a->fb[i]=bl(m,a->fb[i],c,a->la); }
static void lut(Avs*a,const uint8_t t[3][256]){ uint32_t*p=a->fb; for(int i=0;i<a->n;i++){ uint32_t q=p[i]; p[i]=(uint32_t)t[0][q>>16&255]<<16|(uint32_t)t[1][q>>8&255]<<8|t[2][q&255]; } }
static void swp(Avs*a){ uint32_t*t=a->fb; a->fb=a->tmp; a->tmp=t; }
static int bm(int add,int avg){ return add?B_ADD:avg?B_AVG:B_REPL; }
static uint32_t*sav(Avs*a,int i){ if(!a->sav[i]) a->sav[i]=calloc((size_t)a->n,4); return a->sav[i]; }
static void*pbuf(Avs*a,E*e,size_t n,int*fresh){ *fresh=e->gen!=a->gen||!e->b; if(*fresh){ free(e->b); e->b=calloc(n,1); e->gen=a->gen; } return e->b; }
static inline void pset(Avs*a,int x,int y,uint32_t c){ if((unsigned)x<(unsigned)a->w&&(unsigned)y<(unsigned)a->h){ uint32_t*p=a->fb+(size_t)y*a->w+x; *p=a->lm==B_REPL?c:a->lm==B_ADD?addp(*p,c):bl(a->lm,*p,c,a->la); } }
static int ic(double v){ return v>-30000?v<30000?(int)floor(v):30000:-30000; }
static void line(Avs*a,int x0,int y0,int x1,int y1,uint32_t c,int lw){
    int dx=x1-x0,dy=y1-y0,st=abs(dy)>abs(dx),t; if(st){ t=x0;x0=y0;y0=t; t=x1;x1=y1;y1=t; } if(x0>x1){ t=x0;x0=x1;x1=t; t=y0;y0=y1;y1=t; }
    int L=st?a->h:a->w,g=x1>x0?(int)((int64_t)(y1-y0)*65536/(x1-x0)):0; int64_t y=(int64_t)y0*65536+32768; if(x1<0||x0>=L) return; if(x0<0){ y-=(int64_t)g*x0; x0=0; } if(x1>=L) x1=L-1; if(lw<1) lw=1;
    int M=st?a->w:a->h,m=a->lm,sx=st?1:a->w,sy=st?a->w:1; for(int x=x0;x<=x1;x++,y+=g){ int v=(int)(y>>16)-lw/2,e=v+lw; if(v<0)v=0; if(e>M)e=M; if(v>=e) continue; uint32_t*p=a->fb+(size_t)x*sy+(size_t)v*sx; if(m==B_REPL) for(;v<e;v++,p+=sx) *p=c; else if(m==B_ADD) for(;v<e;v++,p+=sx) *p=addp(*p,c); else for(;v<e;v++,p+=sx) *p=bl(m,*p,c,a->la); } }
SMALL static void disc(Avs*a,int cx,int cy,int d,uint32_t c,int m){ int r2=d*d; if(d<2){ int s=a->lm; a->lm=m; pset(a,cx,cy,c); a->lm=s; return; } for(int y=0;y<d;y++){ int v=2*y-d+1,Y=cy-d/2+y; if(Y<0||Y>=a->h) continue; int r=(int)sqrt((double)(r2-v*v)),x0=cx-r/2,x1=cx+(r+1)/2; if(x0<0)x0=0; if(x1>a->w)x1=a->w; uint32_t*p=a->fb+(size_t)Y*a->w; for(int x=x0;x<x1;x++) p[x]=bl(m,p[x],c,a->la); } }
static uint32_t cyc(E*e){ if(!e->nc) return 0xFFFFFF; int i=e->st[0]>>6; if(i>=e->nc) i=e->st[0]=0; uint32_t c=mixp(e->col[i],e->col[(i+1)%e->nc],(uint32_t)(e->st[0]&63)*4); e->st[0]++; return c; }
static float smp(const float*t,double i){ i*=575; if(!(i>0)) return t[0]; if(i>=575) return t[575]; int k=(int)i; float f=(float)(i-k); return t[k]+(t[k+1]-t[k])*f; }

/* Every code driven effect has w,h,b as its first variables. Runs init once, then frame and beat code. */
static double*pre(Avs*a,E*e){ double*v=e->x->V; v[0]=a->w; v[1]=a->h; v[2]=a->beat; if(!e->st[7]){ e->st[7]=1; ex_run(e->x,0); v[2]=a->beat; } ex_run(e->x,1); if(a->beat) ex_run(e->x,2); return v; }

/* ---------------- texture mapping: a coarse grid of source positions (16.16) stretched over the picture ---------------- */
typedef struct { int x,y,a; } Vtx;
enum { EDGE,WRAP,KEEP,BLACK };
static inline uint32_t bil(const uint32_t*q,int w,int X,int Y){ uint32_t fx=(uint32_t)X>>8&255,fy=(uint32_t)Y>>8&255; return mixp(mixp(q[0],q[1],fx),mixp(q[w],q[w+1],fx),fy); }
static void grid(const uint32_t*src,const uint32_t*un,uint32_t*out,int w,int h,const Vtx*v,int nx,int ny,int sub,int edge,int alpha){
    const int XM=(w-1)<<16,YM=(h-1)<<16; if(sub>1) sub=1; int rnd=sub?128:32768; static Vtx L[260];
    for(int gy=0;gy<ny;gy++){ int y0=gy*h/ny,y1=(gy+1)*h/ny; const Vtx*p=v+gy*(nx+1),*q=p+nx+1;
        for(int y=y0;y<y1;y++){ int64_t f=((int64_t)(y-y0)<<16)/(y1-y0); for(int i=0;i<=nx;i++){ L[i].x=p[i].x+(int)((q[i].x-p[i].x)*f>>16)+rnd; L[i].y=p[i].y+(int)((q[i].y-p[i].y)*f>>16)+rnd; L[i].a=p[i].a+(int)((q[i].a-p[i].a)*f>>16); }
            uint32_t*o=out+(size_t)y*w; const uint32_t*u=un+(size_t)y*w;
            for(int gx=0;gx<nx;gx++){ int x0=gx*w/nx,x1=(gx+1)*w/nx,n=x1-x0; if(!n) continue; int X=L[gx].x,Y=L[gx].y,A=L[gx].a,dX=(L[gx+1].x-X)/n,dY=(L[gx+1].y-Y)/n,dA=(L[gx+1].a-A)/n; int EX=X+dX*(n-1),EY=Y+dY*(n-1);
                int in=(X|EX|Y|EY)>=0&&X<XM&&EX<XM&&Y<YM&&EY<YM; uint32_t*t=o+x0;
                if(in&&sub) for(int i=0;i<n;i++,X+=dX,Y+=dY) t[i]=bil(src+(size_t)(Y>>16)*w+(X>>16),w,X,Y);
                else if(in) for(int i=0;i<n;i++,X+=dX,Y+=dY) t[i]=src[(size_t)(Y>>16)*w+(X>>16)];
                else for(int i=0;i<n;i++,X+=dX,Y+=dY){ int x=X,z=Y;
                    if((unsigned)x>=(unsigned)XM||(unsigned)z>=(unsigned)YM){
                        if(edge==WRAP){ x%=XM; if(x<0)x+=XM; z%=YM; if(z<0)z+=YM; X=x; Y=z; }
                        else if(edge==EDGE||(x>=-65536&&z>=-65536&&x<XM+65536&&z<YM+65536)){ x=x<0?0:x>=XM?XM-1:x; z=z<0?0:z>=YM?YM-1:z; if(!sub){ if(X>=XM)x+=65536; if(Y>=YM)z+=65536; x=x>XM?XM:x; z=z>YM?YM:z; } }
                        else { t[i]=edge==KEEP?u[x0+i]:0; continue; } }
                    const uint32_t*s=src+(size_t)(z>>16)*w+(x>>16); t[i]=sub?bil(s,w,x,z):*s; }
                if(alpha){ const uint32_t*r=u+x0; for(int i=0;i<n;i++,A+=dA) t[i]=mixp(r[i],t[i],(uint32_t)A>>8); } } } } }
static int fix(double v){ return v>-7000?v<7000?(int)(v*65536):7000*65536:-7000*65536; }                /* small enough that differences and one step never overflow */
static double pmod(double v,double m){ return v>-1e9&&v<1e9?v-floor(v/m)*m:0; }
/* affine map: source = origin + x*(ax,ay) + y*(bx,by) */
SMALL static void affine(Avs*a,double ox,double oy,double ax,double ay,double bx,double by,int sub,int edge,int m){
    int w=a->w,h=a->h; if(edge==WRAP){ ox=pmod(ox,w-1); oy=pmod(oy,h-1); } Vtx v[4]; for(int i=0;i<4;i++){ int x=i&1?w:0,y=i&2?h:0; v[i].x=fix(ox+x*ax+y*bx); v[i].y=fix(oy+x*ay+y*by); v[i].a=128<<8; }
    grid(a->fb,a->fb,a->tmp,w,h,v,1,1,sub,edge,m==B_AVG); swp(a); }

/* ---------------- Trans ---------------- */
static void f_dm(Avs*a,E*e){ enum{ W_,H_,B_,X,Y,D,R,AL }; double*v=e->x->V; v[AL]=.5; pre(a,e); const int*p=e->p; int w=a->w,h=a->h,rect=p[1],nx=p[2]<1?16:p[2]>256?256:p[2],ny=p[3]<1?16:p[3]>256?256:p[3]; if(nx>w)nx=w; if(ny>h)ny=h;
    static Vtx g[257*257]; double cx=w*.5,cy=h*.5,md=sqrt(cx*cx+cy*cy),ox=0,oy=0; int wrap=p[5]!=0; const uint32_t*src=p[6]>0&&p[6]<9?sav(a,p[6]-1):a->fb; if(!src) return;
    static double fx[257*257],fy[257*257]; int n=0,mid=(ny/2)*(nx+1)+nx/2;
    for(int j=0;j<=ny;j++) for(int i=0;i<=nx;i++,n++){ double x=(double)(i*w/nx)-cx,y=(double)(j*h/ny)-cy; v[X]=x/cx; v[Y]=y/cy; v[D]=sqrt(x*x+y*y)/md; v[R]=atan2(y,x)+PI/2; ex_run(e->x,3);
        if(rect){ fx[n]=(v[X]+1)*cx; fy[n]=(v[Y]+1)*cy; } else { double q=v[R]-PI/2,d=v[D]*md; fx[n]=cx+cos(q)*d; fy[n]=cy+sin(q)*d; } double q=v[AL]; g[n].a=q>0?q<1?(int)(q*65536):65536:0; }
    if(wrap){ ox=fx[mid]-pmod(fx[mid],w-1); oy=fy[mid]-pmod(fy[mid],h-1); } for(int i=0;i<n;i++){ g[i].x=fix(fx[i]-ox); g[i].y=fix(fy[i]-oy); }
    if(p[7]){ if(src!=a->fb) for(int j=0;j<=ny;j++) for(int i=0;i<=nx;i++){ g[j*(nx+1)+i].x=(i*w/nx)<<16; g[j*(nx+1)+i].y=(j*h/ny)<<16; } else return; }                      /* alpha only always blends, presets rely on it */
    grid(src,a->fb,a->tmp,w,h,g,nx,ny,p[0],p[7]?EDGE:wrap?WRAP:EDGE,p[4]||p[7]); swp(a); }

/* built-in Movement choices, expressed in our own expression language; '*' first = x/y mode, '~' = wraps */
static const char*const MV[24]={0,0,"*~x=x+1/16","r=r+.1-.2*d;d=.96*d","d=d*.99*(1+cos(r)/32);r=r+.03*sin(4*$PI*d)","d=d*(.94+.06*cos(32*r))","d=d*(1.01+.04*cos(4*r));r=r+.03*sin(4*$PI*d)",0,"r=r+.1*sin(5*$PI*d)",
    "t=sin($PI*d);d=d-16*t^5/sqrt(w*w+h*h)","t=sin($PI*d);d=d-16*t^5/sqrt(w*w+h*h);t=cos($PI/2*d);r=r+.1*t^3","d=d*(.95+.03*cos(5*r-.4*$PI))","r=r+.04;d=d*(.96+.05*cos($PI*d))","t=cos($PI*d);r=r+.07*t;d=d*(.98+.1*t)",
    "*q=r+.1-.2*d;z=.96*d*sqrt(w*w+h*h);x=sin(q)*z/w+.125;y=-cos(q)*z/h","d=.15","r=cos(3*r)","d=d*(1.175-.5*d);r=r+.1","d=d*(1-.03*sin(7*r));r=r+.03*cos(12*d)","d=d*(1-.05*sin(12*r));r=r+.05*cos(18*d);z=d-.4;d=d*(1-.03*z);r=r+.13*z",
    "*x=x+.04*cos(9*y+9);y=y+.06*sin(7*x+7)","*x=.95*(x+.04*cos(4*abs(y)))-.05;y=.95*(y+.1*sin(4*abs(x)))-.05","*y=y*(1+.3*cos(r-$PI/2));x=x*(1-.3*sin(r-$PI/2));x=.995*x;y=.995*y","*~y=r*12/$PI-1;x=2*d-1"};
/* p: 0 effect 1 blend 2 source map 3 x/y mode 4 subpixel 5 wrap */
static void f_move(Avs*a,E*e){ enum{ W_,H_,B_,X,Y,D,R }; int*p=e->p,w=a->w,h=a->h,fresh,k=p[0]; if(!k) return; uint32_t*t=pbuf(a,e,(size_t)a->n*4,&fresh); if(!t) return; int sub=p[4]&&k!=1&&k!=7;
    if(fresh){ double cx=w*.5,cy=h*.5,md=sqrt(cx*cx+cy*cy),*v=e->x->V; int rect=p[3],wrap=p[5],bs=ex_budget; v[0]=w; v[1]=h; ex_budget=60000000;
        for(int y=0,i=0;y<h;y++) for(int x=0;x<w;x++,i++){ double u=x,z=y;
            if(k==1){ u+=ex_rand()%3; u--; z+=ex_rand()%3; z--; } else if(k==7){ if(!((x|y)&2)){ u=cx+floor(((x&~1)-cx)*.875); z=cy+floor(((y&~1)-cy)*.875); } }
            else { double X_=x-cx,Y_=y-cy; v[X]=X_/cx; v[Y]=Y_/cy; v[D]=sqrt(X_*X_+Y_*Y_)/md; v[R]=atan2(Y_,X_)+PI/2; ex_run(e->x,3); if(rect){ u=(v[X]+1)*cx; z=(v[Y]+1)*cy; } else { double r=v[R]-PI/2,d=v[D]*md; u=cx+cos(r)*d; z=cy+sin(r)*d; } }
            u+=sub?1/64.:.5; z+=sub?1/64.:.5; if(wrap){ u=pmod(u,w); z=pmod(z,h); } int U=fix(u),Z=fix(z),fu=sub?U>>11&31:0,fz=sub?Z>>11&31:0; U>>=16; Z>>=16; if(U<0) U=fu=0; if(Z<0) Z=fz=0; if(U>=w-1){ U=w-1; fu=0; } if(Z>=h-1){ Z=h-1; fz=0; }
            t[i]=(uint32_t)(Z*w+U)<<10|(uint32_t)fz<<5|(uint32_t)fu; }
        ex_budget=bs; }
    const uint32_t*s=a->fb; uint32_t*o=a->tmp; int n=a->n; if(p[2]&2&&a->beat) p[2]^=1;
    if(p[2]&1){ memset(o,0,(size_t)n*4); for(int i=0;i<n;i++){ uint32_t*q=o+(t[i]>>10); *q=bl(B_MAX,*q,s[i],0); } if(p[1]) blit(o,s,w,h,B_AVG,0); }
    else if(sub){ for(int i=0;i<n;i++){ uint32_t c=t[i],fx=(c&31)<<3,fy=(c>>5&31)<<3; const uint32_t*q=s+(c>>10); int r=fx!=0,d=fy?w:0; o[i]=mixp(mixp(q[0],q[r],fx),mixp(q[d],q[d+r],fx),fy); } if(p[1]) blit(o,s,w,h,B_AVG,0); }
    else if(p[1]) for(int i=0;i<n;i++) o[i]=avgp(s[t[i]>>10],s[i]); else for(int i=0;i<n;i++) o[i]=s[t[i]>>10];
    swp(a); }
static void f_ddm(Avs*a,E*e){ enum{ W_,H_,B_,D }; double*v=pre(a,e); int w=a->w,h=a->h,fresh,sub=e->p[1]!=0,m=e->p[0]; uint16_t*t=pbuf(a,e,(size_t)a->n*2,&fresh); if(!t) return; double cx=w*.5,cy=h*.5,md=sqrt(cx*cx+cy*cy); static int s[6000]; int N=(int)md+2; if(N>6000) return;
    if(fresh) for(int y=0,i=0;y<h;y++) for(int x=0;x<w;x++) t[i++]=(uint16_t)(sqrt((x-cx)*(x-cx)+(y-cy)*(y-cy))+.5);
    for(int i=0;i<N;i++){ double d=(i?i:1)/md; v[D]=d; ex_run(e->x,3); double q=v[D]/d,l=7000/md; if(!(q>-l))q=-l; if(q>l)q=l; s[i]=(int)(q*65536); }
    const uint32_t*f=a->fb; uint32_t*o=a->tmp; int XM=(w-1)<<16,YM=(h-1)<<16,rn=sub?128:32768,ox=(int)(cx*65536)+rn,oy=(int)(cy*65536)+rn,hx=w/2,hy=h/2;
    for(int y=0,i=0;y<h;y++) for(int x=0;x<w;x++,i++){ int q=s[t[i]],X=ox+(x-hx)*q,Y=oy+(y-hy)*q; X=X<0?0:X>=XM?XM-1:X; Y=Y<0?0:Y>=YM?YM-1:Y; const uint32_t*z=f+(size_t)(Y>>16)*w+(X>>16); uint32_t c=sub?bil(z,w,X,Y):*z; o[i]=m?avgp(c,f[i]):c; }
    swp(a); }
static void f_dshift(Avs*a,E*e){ enum{ W_,H_,B_,X,Y,AL }; e->x->V[AL]=.5; double*v=pre(a,e); int w=a->w,h=a->h; double q=v[AL]; Vtx g[4]; for(int i=0;i<4;i++){ g[i].x=fix((i&1?w:0)-v[X]); g[i].y=fix((i&2?h:0)-v[Y]); g[i].a=q>0?q<1?(int)(q*65536):65536:0; } grid(a->fb,a->fb,a->tmp,w,h,g,1,1,e->p[1],e->p[0]?KEEP:BLACK,e->p[0]); swp(a); }
/* p: 0 zoom 1 zoom on beat 2 blend 3 on beat 4 subpixel; 32 = no zoom */
SMALL static void f_blitter(Avs*a,E*e){ int*p=e->p; double*z=e->f; if(!e->st[7]){ e->st[7]=1; *z=p[0]; } if(p[3]&&a->beat) *z=p[1]; double s=*z<=32?(*z+32)/64:(*z+96)/128,cx=a->w*.5,cy=a->h*.5; if(s!=1||p[2]) affine(a,cx-cx*s,cy-cy*s,s,0,0,s,p[4],KEEP,p[2]?B_AVG:B_REPL); if(*z<p[0]){ *z+=3; if(*z>p[0])*z=p[0]; } else if(*z>p[0]){ *z-=3; if(*z<p[0])*z=p[0]; } }
/* p: 0 zoom 1 angle 2 blend 3 reverse on beat 4 reversal speed 5 zoom on beat 6 use it 7 subpixel; 31 = no zoom, 32 = no turn */
SMALL static void f_roto(Avs*a,E*e){ int*p=e->p; double*f=e->f; if(!e->st[7]){ e->st[7]=1; f[0]=p[0]; f[1]=f[2]=1; } if(a->beat){ if(p[3]) f[1]=-f[1]; if(p[6]) f[0]=p[5]; } if(!p[3]) f[1]=f[2]=1; f[2]+=(f[1]-f[2])/(1+p[4]*4.);
    double t=(p[1]-32.)*f[2]*PI/180,z=1+(f[0]-31)/31,c=cos(t)*z,s=sin(t)*z,cx=a->w*.5,cy=a->h*.5; if(f[0]>p[0]){ f[0]-=3; if(f[0]<p[0])f[0]=p[0]; } else if(f[0]<p[0]){ f[0]+=3; if(f[0]>p[0])f[0]=p[0]; }
    affine(a,cx-cx*c+cy*s,cy-cx*s-cy*c,c,s,-s,c,p[7],WRAP,p[2]?B_AVG:B_REPL); }
static void f_blur(Avs*a,E*e){ int m=e->p[0],r=e->p[1]?1:0,w=a->w,h=a->h; if(!m) return; const uint32_t*f=a->fb; int C=m==1?4:m==2?12:0,S=m==1?3:m==2?4:2,k=C?1:1,R=r<<(S-1);
    for(int y=0;y<h;y++){ const uint8_t*c=(const uint8_t*)(f+(size_t)y*w),*u=(const uint8_t*)(f+(size_t)(y?y-1:y)*w),*d=(const uint8_t*)(f+(size_t)(y<h-1?y+1:y)*w); uint8_t*restrict o=(uint8_t*)(a->tmp+(size_t)y*w); int q=R;
        for(int i=4;i<w*4-4;i++) o[i]=(uint8_t)((c[i]*C+(c[i-4]+c[i+4]+u[i]+d[i])*k+q)>>S);
        for(int i=0;i<8;i++){ int j=i<4?i:w*4-8+i; o[j]=(uint8_t)((c[j]*C+(c[i<4?j:j-4]+c[i<4?j+4:j]+u[j]+d[j])*k+q)>>S); } }
    swp(a); }
static void f_water(Avs*a,E*e){ int w=a->w,h=a->h,fresh; if(!e->p[0]) return; uint32_t*L=pbuf(a,e,(size_t)a->n*4,&fresh); if(!L) return; const uint32_t*f=a->fb;
    for(int y=0;y<h;y++){ const uint8_t*c=(const uint8_t*)(f+(size_t)y*w),*u=(const uint8_t*)(f+(size_t)(y?y-1:1)*w),*d=(const uint8_t*)(f+(size_t)(y<h-1?y+1:y-1)*w),*l=(const uint8_t*)(L+(size_t)y*w); uint8_t*restrict o=(uint8_t*)(a->tmp+(size_t)y*w);
        for(int i=4;i<w*4-4;i++){ int v=((c[i-4]+c[i+4]+u[i]+d[i])>>1)-l[i]; o[i]=(uint8_t)(v<0?0:v>255?255:v); }
        for(int i=0;i<4;i++){ int j=w*4-4+i,v=((2*c[i+4]+u[i]+d[i])>>1)-l[i]; o[i]=(uint8_t)c8(v); v=((2*c[j-4]+u[j]+d[j])>>1)-l[j]; o[j]=(uint8_t)c8(v); } }
    memcpy(L,f,(size_t)a->n*4); swp(a); }
/* p: 0 on 1 density 2 depth 3 random place 4 x 5 y 6 radius 7 method */
SMALL static void f_wbump(Avs*a,E*e){ int*p=e->p,w=a->w,h=a->h,fresh; if(!p[0]) return; int*b=pbuf(a,e,(size_t)a->n*8,&fresh); if(!b) return; int*c=b+(e->st[1]?a->n:0),*l=b+(e->st[1]?0:a->n),den=p[1]<2?2:p[1]>10?10:p[1];
    if(a->beat){ int r=(p[6]<1?40:p[6]>100?100:p[6])*(w>h?w:h)/100/2,X=p[3]?(int)(ex_rand()%(unsigned)w):w*(1+(p[4]&3))/4,Y=p[3]?(int)(ex_rand()%(unsigned)h):h*(1+(p[5]&3))/4; int D=abs(p[2]%4000); if(r<2)r=2; for(int y=-r;y<=r;y++) for(int x=-r;x<=r;x++){ int d=x*x+y*y,i=X+x,j=Y+y; if(d<r*r&&i>0&&j>0&&i<w-1&&j<h-1) c[j*w+i]-=(int)(D*(cos(sqrt(d)*PI/r)+1)/2); } }
    const uint32_t*f=a->fb; for(int y=0,i=0;y<h;y++) for(int x=0;x<w;x++,i++){ if(!x||!y||x==w-1||y==h-1){ a->tmp[i]=f[i]; continue; } int X=x+((c[i]-c[i+1])>>3),Y=y+((c[i]-c[i+w])>>3); X=X<0?0:X>=w?w-1:X; Y=Y<0?0:Y>=h?h-1:Y; a->tmp[i]=f[(size_t)Y*w+X]; }
    for(int y=1;y<h-1;y++) for(int i=y*w+1,z=i+w-2;i<z;i++){ int v=((c[i-1]+c[i+1]+c[i-w]+c[i+w]+c[i-w-1]+c[i-w+1]+c[i+w-1]+c[i+w+1])>>2)-l[i]; l[i]=v-(v>>den); }
    e->st[1]^=1; swp(a); }
/* p: 0 on 1 on beat 2 frames 3 depth 4 depth on beat 5 add 6 avg 7 show light 8 invert 9 old style 10 buffer */
static void f_bump(Avs*a,E*e){ enum{ W_,H_,IB,X,Y,LB,BI }; int*p=e->p,w=a->w,h=a->h; if(!p[0]) return; double*v=e->x->V; v[0]=w; v[1]=h; if(!e->st[7]){ e->st[7]=1; v[BI]=1; ex_run(e->x,0); } if(a->beat&&p[1]) e->st[1]=p[2]; v[IB]=a->beat?-1:1; v[LB]=e->st[1]?-1:1; ex_run(e->x,1); if(a->beat) ex_run(e->x,2);
    const uint32_t*D=p[10]>0&&p[10]<9?sav(a,p[10]-1):a->fb,*f=a->fb; uint32_t*o=a->tmp; if(!D) return; double bi=v[BI]<0?0:v[BI]>1?1:v[BI]; int dep=(int)((e->st[1]?p[4]:p[3])*bi),m=bm(p[5],p[6]),inv=p[8]?-1:1; dep=dep<0?0:dep>100?100:dep; double s=p[9]?.01:1; int lx=ic(v[X]*s*w),ly=ic(v[Y]*s*h); if(e->st[1]) e->st[1]--;
    #define LU(q) ((int)((q)>>16&255)>(int)((q)>>8&255)?((q)>>16&255)>((q)&255)?(int)((q)>>16&255):(int)((q)&255):((q)>>8&255)>((q)&255)?(int)((q)>>8&255):(int)((q)&255))
    int sc=dep*256/100; for(int y=0,i=0;y<h;y++) for(int x=0;x<w;x++,i++){ if(!x||!y||x==w-1||y==h-1){ o[i]=f[i]; continue; } int dx=(LU(D[i+1])-LU(D[i-1]))*inv,dy=(LU(D[i+w])-LU(D[i-w]))*inv,q=abs(x-lx+dx),r=abs(y-ly+dy); q=127-q; r=127-r; int l=q<=0||r<=0?0:q*r/64; l=l*sc>>8; uint32_t c=f[i],z=l>=255?0xFFFFFF:rgb(c8((c>>16&255)+l),c8((c>>8&255)+l),c8((c&255)+l)); if(!l) z=c; o[i]=m?bl(m,c,z,0):z; }
    swp(a); if(p[7]) disc(a,lx,ly,5,0xFFFFFF,B_REPL); }
static void f_scatter(Avs*a,E*e){ if(!e->p[0]) return; int w=a->w,h=a->h; const uint32_t*f=a->fb; for(int y=0,i=0;y<h;y++) for(int x=0;x<w;x++,i++){ if(y<4||y>=h-4){ a->tmp[i]=f[i]; continue; } uint32_t r=ex_rand(); int j=i+(int)(r>>8&7)-4+((int)(r>>16&7)-4)*w; a->tmp[i]=f[j<0?0:j>=a->n?a->n-1:j]; } swp(a); }
static void f_mosaic(Avs*a,E*e){ int*p=e->p; if(!p[0]) return; if(!e->st[7]){ e->st[7]=1; e->f[0]=p[1]; } if(p[5]&&a->beat) e->f[0]=p[2]; int q=(int)e->f[0],w=a->w,h=a->h,m=bm(p[3],p[4]); if(p[5]&&p[6]>0){ double s=((double)p[1]-p[2])/p[6]; if(fabs(e->f[0]-p[1])>fabs(s)) e->f[0]+=s; else e->f[0]=p[1]; } else e->f[0]=p[1]; if(q<1)q=1; if(q>=100) return;
    int sx=(w<<16)/(q<w?q:w),sy=(h<<16)/(q<h?q:h); const uint32_t*f=a->fb; for(int y=0,i=0;y<h;y++){ int Y=(int)(((((int64_t)y<<16)+65535)/sy*sy+sy/2)>>16); if(Y>=h)Y=h-1; const uint32_t*s=f+(size_t)Y*w; int nx=0,X=sx/2; uint32_t c=0; for(int x=0;x<w;x++,i++){ if((x<<16)>=nx){ int z=X>>16; c=s[z>=w?w-1:z]; X+=sx; nx+=sx; } a->tmp[i]=m?bl(m,f[i],c,0):c; } } swp(a); }
SMALL static void f_mirror(Avs*a,E*e){ int*p=e->p,w=a->w,h=a->h,m=p[1]; if(!p[0]) return; if(p[2]){ if(a->beat) e->st[1]=(int)(ex_rand()>>9&15)&m; m=e->st[1]; } int smo=p[3]&&p[2]; double*f=e->f; static const int O[4]={2,3,0,1}; uint32_t*b=a->fb;
    for(int k=0;k<4;k++){ int bit=1<<k,on=(m&bit)!=0; if(on&&m&(1<<(k^1))&&k&1) on=0; double sp=1/(2.+(p[4]>0?p[4]:0)*2.); f[k]=smo?f[k]+(on-f[k]<-sp?-sp:on-f[k]>sp?sp:on-f[k]):on; uint32_t A=(uint32_t)(f[k]*256); if(!A) continue; (void)O;
        if(k<2) for(int y=0;y<h/2;y++){ uint32_t*s=b+(size_t)(k?h-1-y:y)*w,*d=b+(size_t)(k?y:h-1-y)*w; for(int x=0;x<w;x++) d[x]=mixp(d[x],s[x],A); }
        else for(int y=0;y<h;y++){ uint32_t*r=b+(size_t)y*w; for(int x=0;x<w/2;x++){ int s=k==3?w-1-x:x,d=w-1-s; r[d]=mixp(r[d],r[s],A); } } } }
SMALL static void f_interf(Avs*a,E*e){ /* 0 on 1 n 2 rot 3 dist 4 alpha 5 rotinc 6 add 7 avg 8 dist2 9 alpha2 10 rotinc2 11 rgb 12 on beat 13 speed(float) */
    int*p=e->p,w=a->w,h=a->h; if(!p[0]||p[1]<1) return; float spd; memcpy(&spd,p+13,4); double*f=e->f; if(!e->st[7]){ e->st[7]=1; f[0]=p[2]; f[1]=PI; } if(p[12]&&a->beat&&f[1]>=PI) f[1]=0; double s=p[12]?sin(f[1]):0; if(f[1]<PI) f[1]+=spd>.001f&&spd<9?spd:.2;
    int n=p[1]>8?8:p[1],m=bm(p[6],p[7]),al=c8((int)(p[4]+((double)p[9]-p[4])*s)); double dist=p[3]+((double)p[8]-p[3])*s,rot=f[0]*PI/128; f[0]=fmod(f[0]+p[5]+((double)p[10]-p[5])*s,256); uint32_t*o=a->tmp; memset(o,0,(size_t)a->n*4);
    for(int i=0;i<n;i++){ int dx=ic(cos(rot+i*2*PI/n)*dist),dy=ic(sin(rot+i*2*PI/n)*dist); uint32_t mk=p[11]&&n%3==0?0xFFu<<(16-8*(i%3)):0xFFFFFF; for(int y=0;y<h;y++){ int Y=y-dy; if(Y<0||Y>=h) continue; const uint32_t*q=a->fb+(size_t)Y*w; uint32_t*d=o+(size_t)y*w; for(int x=dx>0?dx:0;x<w&&x-dx<w;x++) d[x]=bl(B_ADD,d[x],scl(q[x-dx],(uint32_t)(al+(al>>7)))&mk,0); } }
    if(m) blit(o,a->fb,w,h,m,0); swp(a); }

/* ---------------- colours ---------------- */
static void f_fade(Avs*a,E*e){ int l=e->p[0]; if(!l) return; l=c8(l); uint8_t t[3][256]; for(int k=0;k<3;k++){ int c=e->p[1]>>(16-8*k)&255; for(int i=0;i<256;i++) t[k][i]=(uint8_t)(i<c-l?i+l:i>c+l?i-l:c); } lut(a,t); }
static void f_bright(Avs*a,E*e){ /* 0 on 1 add 2 avg 3-5 r g b 6 separate 7 colour 8 exclude 9 distance */
    int*p=e->p,m=bm(p[1],p[2]); if(!p[0]) return; uint8_t t[3][256]; for(int k=0;k<3;k++){ int v=p[3+k]; double s=1+(v<0?1:16)*(v<-4096?-4096:v>4096?4096:v)/4096.; for(int i=0;i<256;i++){ int o=c8((int)(i*s)); t[k][i]=(uint8_t)(m==B_ADD?c8(i+o):m==B_AVG?(i+o)/2:o); } } if(!p[8]){ lut(a,t); return; }
    int R=p[7]>>16&255,G=p[7]>>8&255,B=p[7]&255,d=p[9]; for(int i=0;i<a->n;i++){ uint32_t c=a->fb[i]; int r=c>>16&255,g=c>>8&255,b=c&255; if(abs(r-R)>d||abs(g-G)>d||abs(b-B)>d) a->fb[i]=rgb(t[0][r],t[1][g],t[2][b]); } }
static void curve(Avs*a,int num,int den){ uint8_t t[3][256]; for(int i=0;i<256;i++) t[0][i]=t[1][i]=t[2][i]=(uint8_t)c8(i*num/den); lut(a,t); }
static void f_fbright(Avs*a,E*e){ if(e->p[0]==0) curve(a,2,1); else if(e->p[0]==1) curve(a,1,2); }
SMALL static void f_mult(Avs*a,E*e){ static const uint8_t N[8]={0,8,4,2,1,1,1,0},D[8]={0,1,1,1,2,4,8,0}; int k=e->p[0]&7; if(N[k]) curve(a,N[k],D[k]); else for(int i=0;i<a->n;i++) a->fb[i]=k?a->fb[i]==0xFFFFFF?0xFFFFFF:0:a->fb[i]?0xFFFFFF:0; }
static void f_invert(Avs*a,E*e){ if(e->p[0]) for(int i=0;i<a->n;i++) a->fb[i]^=0xFFFFFF; }
static void f_cmod(Avs*a,E*e){ enum{ W_,H_,B_,R }; double*v=pre(a,e); int fresh; uint8_t(*t)[256]=pbuf(a,e,768,&fresh); if(!t) return; if(e->p[0]||fresh) for(int i=0;i<256;i++){ v[R]=v[R+1]=v[R+2]=i/255.; ex_run(e->x,3); for(int k=0;k<3;k++){ double q=v[R+k]*255+.5; t[k][i]=(uint8_t)(q>0?q<255?(int)q:255:0); } } lut(a,(const uint8_t(*)[256])t); }
SMALL static void f_cfade(Avs*a,E*e){ /* 0 flags 1-3 faders 4-6 beat faders; the strongest channel gets fader 2, weakest order by hue (?) */
    int*p=e->p,*c=e->st; if(!(p[0]&1)) return; for(int k=1;k<7;k++) p[k]=p[k]<-255?-255:p[k]>255?255:p[k]; if(!c[7]){ c[7]=1; for(int k=0;k<3;k++) c[k]=p[1+k]; } if(p[0]&4){ if(a->beat) for(int k=0;k<3;k++) c[k]=p[0]&2?(int)(ex_rand()%(k==1?96:32))-(k==1?64:0)+(k==1?0:-6):p[4+k]; else for(int k=0;k<3;k++) c[k]+=c[k]<p[1+k]?1:c[k]>p[1+k]?-1:0; } else for(int k=0;k<3;k++) c[k]=p[1+k];
    for(int i=0;i<a->n;i++){ uint32_t q=a->fb[i]; int r=q>>16&255,g=q>>8&255,b=q&255; if(r==g&&g==b){ r+=c[2];g+=c[2];b+=c[2]; } else if(g>=r&&g>=b){ r+=c[2];g+=c[1];b+=c[0]; } else if(r>=b){ r+=c[1];g+=c[0];b+=c[2]; } else { r+=c[0];g+=c[2];b+=c[1]; } a->fb[i]=rgb(c8(r),c8(g),c8(b)); } }
SMALL static void f_cclip(Avs*a,E*e){ int*p=e->p,R=p[1]>>16&255,G=p[1]>>8&255,B=p[1]&255,d=p[3]<0||p[3]>500?1001:p[3]*2,m=p[0]&3; uint32_t o=(uint32_t)p[2]&0xFFFFFF; if(!m) return; d=d>1000||d<0?1000000:d*d; for(int i=0;i<a->n;i++){ uint32_t c=a->fb[i]; int r=(int)(c>>16&255)-R,g=(int)(c>>8&255)-G,b=(int)(c&255)-B; if(m==1?r<=0&&g<=0&&b<=0:m==2?r>=0&&g>=0&&b>=0:r*r+g*g+b*b<=d) a->fb[i]=o; } }
static void f_tone(Avs*a,E*e){ int*p=e->p,m=bm(p[2],p[3]); if(!p[0]) return; uint32_t t[256]; for(int i=0;i<256;i++) t[i]=scl((uint32_t)p[1]&0xFFFFFF,(uint32_t)((p[4]?255-i:i)*257>>8)); for(int i=0;i<a->n;i++){ uint32_t c=a->fb[i]; int l=LU(c); a->fb[i]=m?bl(m,c,t[l],0):t[l]; } }
static void f_grain(Avs*a,E*e){ int*p=e->p,m=bm(p[1],p[2]),fresh=0,s=p[3]<0?0:p[3]>100?255:p[3]*255/100; if(!p[0]) return; uint16_t*t=0; if(p[4]){ t=pbuf(a,e,(size_t)a->n*2,&fresh); if(!t) return; if(fresh) for(int i=0;i<a->n;i++) t[i]=(uint16_t)(ex_rand()>>7); } for(int i=0;i<a->n;i++){ uint32_t c=a->fb[i],r; if(!c) continue; r=t?t[i]:ex_rand()>>8; uint32_t g=(int)(r&255)<s?scl(c,r>>8&255):m==B_ADD?0:c; a->fb[i]=m?bl(m,c,g,0):(int)(r&255)<s?g:c; } }
SMALL static void f_chshift(Avs*a,E*e){ /* 0 order (dialog ids 1018-1022, 1183 (?)) 1 random on beat */
    if(e->p[1]&&a->beat){ static const short o[6]={1183,1020,1018,1022,1019,1021}; e->p[0]=o[ex_rand()%6]; } int k=e->p[0]; if(k<1018||k>1022) return; for(int i=0;i<a->n;i++){ uint32_t c=a->fb[i],r=c>>16&255,g=c>>8&255,b=c&255; a->fb[i]=k==1020?r<<16|b<<8|g:k==1018?b<<16|r<<8|g:k==1022?b<<16|g<<8|r:k==1019?g<<16|b<<8|r:g<<16|r<<8|b; } }
SMALL static void f_creduce(Avs*a,E*e){ int l=e->p[0]; if(l<1||l>7) return; uint32_t m=(0xFFu<<(8-l)&0xFF)*0x10101; for(int i=0;i<a->n;i++) a->fb[i]&=m; }
SMALL static void f_norm(Avs*a,E*e){ if(!e->p[0]) return; int lo=255,hi=0; const uint8_t*q=(const uint8_t*)a->fb; for(int i=0;i<a->n*4;i++) if((i&3)<3){ if(q[i]<lo)lo=q[i]; if(q[i]>hi)hi=q[i]; } if(hi<=lo) return; uint8_t t[3][256]; for(int i=0;i<256;i++) t[0][i]=t[1][i]=t[2][i]=(uint8_t)c8((i-lo)*255/(hi-lo)); lut(a,t); }
/* p: 0 key 1 blend 2 cycling 3 alpha|x|x|speed; col = maps of 256 colours, nc = their number */
static void f_cmap(Avs*a,E*e){ static const uint8_t M[10]={B_REPL,B_ADD,B_MAX,B_MIN,B_AVG,B_SUB,B_BUS,B_MUL,B_XOR,B_ADJ}; int*p=e->p,*s=e->st,n=e->nc,m=M[(unsigned)p[1]<10?p[1]:0],k=p[0],al=p[3]&255,sp=p[3]>>24&255; if(!n) return;
    if(p[2]&&a->beat&&n>1&&(s[2]>=256||!(p[3]>>16&255))){ s[0]=s[1]; s[1]=p[2]==1?(int)(ex_rand()%(unsigned)n):(s[1]+1)%n; s[2]=0; } s[2]+=sp?sp*2:256; if(s[2]>256) s[2]=256;
    uint32_t t[256]; for(int i=0;i<256;i++) t[i]=mixp(e->col[s[0]*256+i],e->col[s[1]*256+i],(uint32_t)s[2]);
    for(int i=0;i<a->n;i++){ uint32_t c=a->fb[i]; int r=c>>16&255,g=c>>8&255,b=c&255,v=k==0?r:k==1?g:k==2?b:k==3?(r+g+b)/2:k==4?LU(c):(r+g+b)/3; uint32_t q=t[v>255?255:v]; a->fb[i]=m?bl(m,c,q,al):q; } }
static void f_conv(Avs*a,E*e){ /* 0 on 1 wrap 2 absolute 3 two passes 4-52 kernel 53 bias 54 scale */
    int*p=e->p,w=a->w,h=a->h,o[49],k[49],ox[49],oy[49]; if(!p[0]||w<8||h<8) return; int n=0; for(int i=0;i<49;i++) if(p[4+i]){ int v=p[4+i]; k[n]=v<-9999?-9999:v>9999?9999:v; ox[n]=i%7-3; oy[n]=i/7-3; o[n]=oy[n]*w+ox[n]; n++; } int sc=p[54]?p[54]:1,bi=p[53]<-99999?-99999:p[53]>99999?99999:p[53]; double inv=65536./sc; int64_t q=(int64_t)inv;
    for(int ps=0;ps<(p[3]?2:1);ps++){ const uint32_t*f=a->fb; for(int y=0,i=0;y<h;y++) for(int x=0;x<w;x++,i++){ int r=0,g=0,b=0,in=x>2&&y>2&&x<w-3&&y<h-3; for(int j=0;j<n;j++){ uint32_t c; if(in) c=f[i+o[j]]; else { int X=x+(ps?-oy[j]:ox[j]),Y=y+(ps?ox[j]:oy[j]); if(p[1]){ X=(X+w)%w; Y=(Y+h)%h; } else { X=X<0?0:X>=w?w-1:X; Y=Y<0?0:Y>=h?h-1:Y; } c=f[(size_t)Y*w+X]; } r+=(int)(c>>16&255)*k[j]; g+=(int)(c>>8&255)*k[j]; b+=(int)(c&255)*k[j]; }
            #define CV(v) v=(int)((v)*q>>16)+bi; if(p[2]) v=abs(v); v=c8(v);
            CV(r) CV(g) CV(b) a->tmp[i]=rgb(r,g,b); } swp(a); for(int j=0;j<n;j++) o[j]=ox[j]*w-oy[j]; } }

/* ---------------- Misc ---------------- */
SMALL static void f_clear(Avs*a,E*e){ int*p=e->p; if(!p[0]||(p[4]&&e->st[0])) return; e->st[0]=1; fill(a,(uint32_t)p[1]&0xFFFFFF,p[2]==2?a->lm:bm(p[2],p[3])); }
SMALL static void f_obclear(Avs*a,E*e){ int*p=e->p; if(p[2]&&a->beat&&++e->st[0]>=p[2]){ e->st[0]=0; fill(a,(uint32_t)p[0]&0xFFFFFF,p[1]?B_AVG:B_REPL); } }
SMALL static void f_save(Avs*a,E*e){ static const uint8_t M[12]={B_REPL,B_AVG,B_ADD,B_PIX,B_SUB,B_LINE,B_XOR,B_MAX,B_MIN,B_BUS,B_MUL,B_ADJ}; int*p=e->p,d=p[0]; uint32_t*s=sav(a,p[1]&7); if(!s) return; if(d>1){ d=(d&1)^(e->st[0]&1); e->st[0]++; } int m=M[(unsigned)p[2]<12?p[2]:0]; if(d) blit(a->fb,s,a->w,a->h,m,c8(p[3])); else blit(s,a->fb,a->w,a->h,m,c8(p[3])); }
SMALL static void f_bufblend(Avs*a,E*e){ /* 0 on 1 target 2 source 3 mode (?) ; 0 = current picture */
    int*p=e->p; if(!p[0]) return; uint32_t*d=p[1]>0&&p[1]<9?sav(a,p[1]-1):a->fb,*s=p[2]>0&&p[2]<9?sav(a,p[2]-1):a->fb; if(d&&s&&d!=s) blit(d,s,a->w,a->h,(unsigned)p[3]<10?p[3]:0,128); }
SMALL static void f_mode(Avs*a,E*e){ unsigned v=(unsigned)e->p[0]; if(v>>31){ a->lm=(v&255)<10?(int)(v&255):0; a->la=v>>8&255; a->lw=v>>16&127; if(!a->lw) a->lw=1; } }
static void f_none(Avs*a,E*e){ (void)a; (void)e; }
static void f_global(Avs*a,E*e){ pre(a,e); }
SMALL static void f_bpm(Avs*a,E*e){ /* 0 on 1 fixed 2 skip 3 invert 4 ms 5 skip n 6 skip first n */
    int*p=e->p,*s=e->st; if(!p[0]) return; if(a->beat) s[1]++; if(p[6]>0&&s[1]<=p[6]) { a->beat=0; return; } if(p[1]){ e->f[0]+=a->dt*1000; a->beat=0; if(e->f[0]>=(p[4]<50?50:p[4])){ e->f[0]=0; a->beat=1; } } else if(p[2]){ if(a->beat&&++s[2]<=p[5]) a->beat=0; else if(a->beat) s[2]=0; } else if(p[3]) a->beat=!a->beat; }
static void f_inter(Avs*a,E*e){ /* 0 on 1 x 2 y 3 colour 4 add 5 avg 6 on beat 7 x2 8 y2 9 frames */
    int*p=e->p,w=a->w,h=a->h; double*f=e->f; if(!p[0]) return; if(!e->st[7]){ e->st[7]=1; f[0]=p[1]; f[1]=p[2]; } if(p[6]){ double k=1/(1+(p[9]>0&&p[9]<999?p[9]:0)*.25); f[0]+=(p[1]-f[0])*k; f[1]+=(p[2]-f[1])*k; if(a->beat){ f[0]=p[7]; f[1]=p[8]; } } else { f[0]=p[1]; f[1]=p[2]; }
    int tx=ic(f[0]+.5),ty=ic(f[1]+.5),m=bm(p[4],p[5]); uint32_t c=(uint32_t)p[3]&0xFFFFFF; for(int y=0;y<h;y++){ uint32_t*q=a->fb+(size_t)y*w; if(ty>0&&!(y/ty&1)){ for(int x=0;x<w;x++) q[x]=bl(m,q[x],c,0); } else if(tx>0) for(int x=0;x<w;x+=2*tx) for(int i=x;i<x+tx&&i<w;i++) q[i]=bl(m,q[i],c,0); } }

/* ---------------- Render ---------------- */
static int CH(int c){ return c==0?1:c==1?2:0; }                       /* file: 0 left 1 right 2 middle */
static void f_scope(Avs*a,E*e){ enum{ W_,H_,B_,N,I,V_,X,Y,R,G,B,LW,SK,DM }; double*v=e->x->V; uint32_t c0=cyc(e); if(!e->st[7]) v[N]=100; v[R]=(c0>>16&255)/255.; v[G]=(c0>>8&255)/255.; v[B]=(c0&255)/255.; v[LW]=a->lw; v[DM]=e->p[1]?1:0; pre(a,e); const float*s=e->p[0]&4?a->sp[CH(e->p[0]&3)]:a->osc[CH(e->p[0]&3)]; int spc=e->p[0]&4,n=v[N]>131072?131072:v[N]>0?(int)v[N]:0,ox=0,oy=0,have=0; double r=v[R],g=v[G],b=v[B]; (void)r;(void)g;(void)b;
    for(int i=0;i<n&&ex_budget>0;i++){ double q=n>1?i/(double)(n-1):0; v[I]=q; q=smp(s,q); v[V_]=spc?q*2-1:q; v[SK]=0; ex_run(e->x,3); int x=ic((v[X]+1)*a->w*.5),y=ic((v[Y]+1)*a->h*.5);
        if(v[SK]<1e-5){ int k[3]; for(int j=0;j<3;j++){ double z=v[R+j]*255; k[j]=z>0?z<255?(int)z:255:0; } uint32_t c=rgb(k[0],k[1],k[2]); int l=v[LW]>1?v[LW]<255?(int)(v[LW]+.5):255:1; if(c||a->lm!=B_ADD){ if(v[DM]>1e-5){ if(have) line(a,ox,oy,x,y,c,l); } else if(l<2) pset(a,x,y,c); else for(int j=0;j<l;j++) for(int z=0;z<l;z++) pset(a,x-l/2+z,y-l/2+j,c); } }
        ox=x;oy=y;have=1; } }
SMALL static void f_simple(Avs*a,E*e){ int m=e->p[0],w=a->w,h=a->h,ps=m>>4&3; uint32_t c=cyc(e); const float*o=a->osc[CH(m>>2&3)],*s=a->sp[CH(m>>2&3)]; int dot=m&64,k=m&3,osc=dot?(k&2):k>=2; double q=h*.5; int lx=0,ly=0;
    int mid=osc?(ps==0?h/4:ps==1?h*3/4:h/2):(ps==2?h*3/4:h/2);
    for(int x=0;x<w;x++){ double t=x/(double)w; int y; if(osc) y=mid+(int)(smp(o,t)*q*.5); else { double z=smp(s,t*200/576)*q; y=ps==1?mid+(int)z:mid-(int)z; }
        if(dot) pset(a,x,y,c); else if(k==0||k==3) line(a,x,mid,x,y,c,1); else if(x) line(a,lx,ly,x,y,c,a->lw); lx=x; ly=y; } }
static double rad(Avs*a,int size){ double r=a->h*.5,q=a->w*.375; return (r<q?r:q)*(size<0?0:size>64?64:size)/32; }
static int cxp(Avs*a,int m){ m=m>>4&3; return m==0?a->w/4:m==1?a->w*3/4:a->w/2; }
SMALL static void f_ring(Avs*a,E*e){ int m=e->p[0],cx=cxp(a,m),cy=a->h/2,lx=0,ly=0; uint32_t c=cyc(e); const float*s=(e->p[2]?a->sp:a->osc)[CH(m>>2&3)]; double R=rad(a,e->p[1]); for(int i=0;i<=80;i++){ int q=i>40?80-i:i; double v=e->p[2]?(s[q*4]+s[q*4+1])*.5:s[q*8]*.5+.5,r=R*(.1+.9*v),t=i*PI/40; int x=cx+(int)(cos(t)*r),y=cy+(int)(sin(t)*r); if(i) line(a,lx,ly,x,y,c,a->lw); lx=x;ly=y; } }
SMALL static void f_ostar(Avs*a,E*e){ int m=e->p[0],cx=cxp(a,m),cy=a->h/2; uint32_t c=cyc(e); const float*s=a->osc[CH(m>>2&3)]; double R=rad(a,e->p[1]); for(int j=0,k=0;j<5;j++){ double t=e->f[0]+j*PI*.4,ct=cos(t),st=sin(t); int lx=cx,ly=cy; for(int i=1;i<=64;i++,k++){ double u=R*i/64,z=s[k%576]*R*.5*(1-i/72.); int x=cx+(int)(ct*u-st*z),y=cy+(int)(st*u+ct*z); line(a,lx,ly,x,y,c,a->lw); lx=x;ly=y; } } e->f[0]=fmod(e->f[0]+.01*(e->p[2]>99?99:e->p[2]<-99?-99:e->p[2]),2*PI); }
SMALL static void f_rstar(Avs*a,E*e){ uint32_t c=cyc(e); for(int k=0;k<2;k++){ float m=0; for(int i=3;i<14;i++) if(a->sp[k+1][i]>m) m=a->sp[k+1][i]; double r=e->f[0]*(k?-1:1),R=(a->h<a->w?a->h:a->w)*.25*(.12+.88*m); int cx=a->w/2+(int)(cos(r)*a->w*.25*(k?-1:1)),cy=a->h/2+(int)(sin(r)*a->h*.25*(k?-1:1)),lx=0,ly=0; for(int i=0;i<6;i++){ double t=i*PI*.8-e->f[0]; int x=cx+(int)(cos(t)*R),y=cy+(int)(sin(t)*R); if(i) line(a,lx,ly,x,y,c,a->lw); lx=x;ly=y; } } e->f[0]=fmod(e->f[0]+.1,2*PI*10); }
SMALL static void tri(Avs*a,int x0,int y0,int x1,int y1,int x2,int y2,uint32_t c){ int t;
    #define SW(p,q) if(y##p>y##q){ t=y##p;y##p=y##q;y##q=t; t=x##p;x##p=x##q;x##q=t; }
    SW(0,1) SW(1,2) SW(0,1) if(y2==y0) return; int b=y0<0?0:y0,z=y2>=a->h?a->h-1:y2; for(int y=b;y<=z;y++){ int l=x0+(int)((int64_t)(x2-x0)*(y-y0)/(y2-y0)),r=y<y1?x0+(int)((int64_t)(x1-x0)*(y-y0)/(y1-y0)):y2==y1?x1:x1+(int)((int64_t)(x2-x1)*(y-y1)/(y2-y1)); if(l>r){ t=l;l=r;r=t; } if(l<0)l=0; if(r>=a->w)r=a->w-1; for(int x=l;x<=r;x++) pset(a,x,y,c); } }
SMALL static void f_bspin(Avs*a,E*e){ /* 0 left|right 1-2 colours 3 filled; f: angle, speed, last level per side; st: last tips */
    for(int k=0;k<2;k++) if(e->p[0]>>k&1){ double*f=e->f+k*3; float s=0; for(int i=0;i<44;i++) s+=a->sp[k+1][i]/44; f[1]+=((s>f[2]*1.05?s*1.4:s*.5)-f[1])*.3; f[2]+=(s-f[2])*.2; f[0]=fmod(f[0]+(k?1:-1)*PI/6*f[1],2*PI); double R=(a->h<a->w?a->h:a->w)*.25*(s>.8?1:s*1.25); int cx=k?a->w*3/4:a->w/4,cy=a->h/2,x=(int)(cos(f[0])*R),y=(int)(sin(f[0])*R),*l=e->st+k*2; uint32_t c=(uint32_t)e->p[1+k]&0xFFFFFF;
        if(e->p[3]){ tri(a,cx,cy,cx+x,cy+y,cx+l[0],cy+l[1],c); tri(a,cx,cy,cx-x,cy-y,cx-l[0],cy-l[1],c); } else { line(a,cx-x,cy-y,cx+x,cy+y,c,a->lw); line(a,cx+l[0],cy+l[1],cx+x,cy+y,c,a->lw); line(a,cx-l[0],cy-l[1],cx-x,cy-y,c,a->lw); } l[0]=x; l[1]=y; } }
SMALL static void f_part(Avs*a,E*e){ /* 0 on|size on beat 1 colour 2 distance 3 size 4 beat size 5 blend; f: target, position, speed, size */
    int*p=e->p; double*f=e->f; if(!(p[0]&1)) return; if(!e->st[7]){ e->st[7]=1; f[2]=-.6; f[3]=.3; f[4]=-.01551; f[6]=p[3]; } if(a->beat){ f[0]=(ex_rand()%33-16.)/48; f[1]=(ex_rand()%33-16.)/48; if(p[0]&2) f[6]=p[4]; } for(int k=0;k<2;k++){ f[4+k]=(f[4+k]-.004*(f[2+k]-f[k]))*.991; f[2+k]+=f[4+k]; } double R=(a->h*.5<a->w*.375?a->h*.5:a->w*.375)*c8(p[2])/32.; int s=(int)f[6]; f[6]=(f[6]+p[3])/2; s=s<1?1:s>256?256:s; disc(a,a->w/2+(int)(f[2]*R),a->h/2+(int)(f[3]*R),s,(uint32_t)p[1]&0xFFFFFF,p[5]==3?a->lm:p[5]==1?B_ADD:p[5]==2?B_AVG:B_REPL); }
SMALL static void f_stars(Avs*a,E*e){ /* 0 on 1 colour 2 add 3 avg 4 speed(float) 5 stars 6 on beat 7 beat speed(float) 8 frames */
    int*p=e->p,fresh,n=p[5]<1?1:p[5]>4095?4095:p[5],w=a->w,h=a->h,m=bm(p[2],p[3]),s_=a->lm; if(!p[0]) return; float s0,s1; memcpy(&s0,p+4,4); memcpy(&s1,p+7,4); if(!(s0>=0&&s0<999)) s0=6; if(!(s1>=0&&s1<999)) s1=4; typedef struct{ float x,y,z,s; } S; S*t=pbuf(a,e,(size_t)n*sizeof*t,&fresh); if(!t) return; double*f=e->f; if(!e->st[7]){ e->st[7]=1; f[0]=s0; } if(p[6]&&a->beat){ f[0]=s1; e->st[1]=p[8]<1?1:p[8]; } double cs=f[0]; if(e->st[1]>0) f[0]+=(s0-f[0])/e->st[1]--; else f[0]=s0; a->lm=m;
    for(int i=0;i<n;i++){ S*q=t+i; if(fresh||q->z<=1){ q->x=(float)((int)(ex_rand()%(unsigned)w)-w/2); q->y=(float)((int)(ex_rand()%(unsigned)h)-h/2); q->z=fresh?(float)(ex_rand()%255+1):255; q->s=(ex_rand()%9+1)/10.f; } int x=w/2+(int)(q->x*128/q->z),y=h/2+(int)(q->y*128/q->z); if(x<0||y<0||x>=w||y>=h){ q->z=0; continue; } uint32_t c=(uint32_t)c8((int)((255-q->z)*q->s)); pset(a,x,y,scl((uint32_t)p[1]&0xFFFFFF,c+(c>>7))); q->z-=(float)(q->s*cs); } a->lm=s_; }
SMALL static void f_dgrid(Avs*a,E*e){ int*p=e->p,sp=p[0]<2?2:p[0]>9999?9999:p[0],s=a->lm; uint32_t c=cyc(e); a->lm=p[3]==3?s:p[3]==1?B_ADD:p[3]==2?B_AVG:B_REPL; double*f=e->f; f[0]=pmod(f[0]+p[1]/256.,sp); f[1]=pmod(f[1]+p[2]/256.,sp); for(int y=(int)f[1];y<a->h;y+=sp) for(int x=(int)f[0];x<a->w;x+=sp) pset(a,x,y,c); a->lm=s; }
/* 3D dots: p = 0 turn speed 1-5 colours bottom..top 6 tilt 7 start angle*32 */
static uint32_t grad(const int*c,double t){ t=t<0?0:t>.999?3.996:t*4; int i=(int)t; return mixp((uint32_t)c[i]&0xFFFFFF,(uint32_t)c[i+1]&0xFFFFFF,(uint32_t)((t-i)*256)); }
SMALL static void dot3(Avs*a,const double*r,double x,double y,double z,uint32_t c){ double X=x*r[0]-z*r[1],Z=x*r[1]+z*r[0],Y=y*r[2]-Z*r[3]; Z=y*r[3]+Z*r[2]+400; if(Z<20) return; double s=(a->w*440/640.<a->h*440/480.?a->w*440/640.:a->h*440/480.)/Z; pset(a,a->w/2+ic(X*s),a->h/2-ic(Y*s),c); }
SMALL static void turn(E*e,double*r){ if(!e->st[7]){ e->st[7]=1; e->f[0]=e->p[7]/32.; } double t=e->f[0]*PI/180,u=e->p[6]*-PI/180; r[0]=cos(t); r[1]=sin(t); r[2]=cos(u); r[3]=sin(u); e->f[0]=fmod(e->f[0]+e->p[0]/5.,360); }
SMALL static void f_dplane(Avs*a,E*e){ int fresh; float*t=pbuf(a,e,64*64*8,&fresh),*v=t+4096; if(!t) return; double r[4]; turn(e,r); memmove(t+64,t,63*64*4); memmove(v+64,v,63*64*4); for(int i=0;i<64;i++){ float m=0; for(int k=0;k<3;k++) if(a->sp[0][i*3+k]>m) m=a->sp[0][i*3+k]; t[i]=m; v[i]=(m-t[i+64])*.35f; } for(int i=64;i<4096;i++){ t[i]+=v[i]; if(t[i]<0) t[i]=0; if(t[i]>1.3f) t[i]=1.3f; v[i]-=.0013f+t[i]*.01f; } for(int j=0;j<64;j++) for(int i=0;i<64;i++){ float h=t[j*64+i]; dot3(a,r,(i-31.5)*5.5,h*128-64,(j-31.5)*5.5,grad(e->p+1,h)); } }
SMALL static void f_dfount(Avs*a,E*e){ enum{ R=30,H=128 }; typedef struct{ float r,h,dr,dh; uint32_t c; } P; int fresh; P*t=pbuf(a,e,sizeof(P)*R*H,&fresh); if(!t) return; double r[4]; turn(e,r); int k=e->st[1]=(e->st[1]+1)%H; for(int i=0;i<R;i++){ int q=i>R/2?R-i:i; float s=(a->sp[1][q*6]+a->sp[2][q*6+1])*.5f,o=(float)fabs(a->osc[0][q*8]),m=s*.75f+o*.5f; if(a->beat) m*=1.25f; t[k*R+i]=(P){1,-110,.35f+m*.5f,2.2f+m*3.4f,grad(e->p+1,m>1?1:m)}; }
    for(int j=0;j<R*H;j++){ P*q=t+j; if(!(q->r>0)) continue; q->r+=q->dr; q->h+=q->dh; q->dh-=.05f; q->dr+=.007f; if(q->h<-160){ q->r=0; continue; } double z=(j%R)*2*PI/R; dot3(a,r,cos(z)*q->r,q->h,sin(z)*q->r,q->c); } }
SMALL static void f_tscope(Avs*a,E*e){ /* 0 on 1 colour 2 blend 3 avg 4 channel 5 bands */
    int*p=e->p,x,n=p[5]<1?576:p[5]>576?576:p[5],s=a->lm; if(!p[0]) return; e->st[1]=(e->st[1]+1)%a->w; x=e->st[1]; a->lm=p[2]==2?s:bm(p[2],p[3]); for(int y=0;y<a->h;y++){ int v=c8((int)(a->sp[CH(p[4])][(int)((int64_t)(a->h-1-y)*n/a->h)]*256)); pset(a,x,y,scl((uint32_t)p[1]&0xFFFFFF,(uint32_t)v+(v>>7))); } a->lm=s; }
/* Texer II: images are external files, so every particle is drawn as a soft ball. p: 0 version 1 resize 2 wrap 3 colour filter */
static void f_texer(Avs*a,E*e){ enum{ W_,H_,B_,N,I,V_,X,Y,IW,IH,SX,SY,R,G,B,SK }; double*v=e->x->V; v[IW]=v[IH]=32; pre(a,e); static uint8_t t[257]; if(!t[0]) for(int i=0;i<256;i++) t[i]=(uint8_t)(255*pow(1-i/256.,2)); int n=v[N]>0?v[N]<4096?(int)v[N]:4096:0; int64_t px=(int64_t)a->n*12;
    for(int i=0;i<n&&px>0&&ex_budget>0;i++){ double q=n>1?i/(double)(n-1):0; v[I]=q; v[V_]=smp(a->osc[0],q); v[SK]=0; v[SX]=v[SY]=1; v[R]=v[G]=v[B]=1; ex_run(e->x,3); if(v[SK]>1e-5) continue; double zx=16,zy=16; if(e->p[1]){ zx*=fabs(v[SX]); zy*=fabs(v[SY]); } if(!(zx>.5&&zy>.5)) continue; if(zx>2000)zx=2000; if(zy>2000)zy=2000; int k[3]; for(int j=0;j<3;j++){ double z=e->p[3]?v[R+j]*255:255; k[j]=z>0?z<255?(int)z:255:0; } uint32_t c=rgb(k[0],k[1],k[2]); double cx=(v[X]+1)*a->w*.5,cy=(v[Y]+1)*a->h*.5; if(!(fabs(cx)<1e4&&fabs(cy)<1e4)) continue;
        for(int wy=e->p[2]?-1:0;wy<=(e->p[2]?1:0);wy++) for(int wx=e->p[2]?-1:0;wx<=(e->p[2]?1:0);wx++){ double ox=cx+wx*a->w,oy=cy+wy*a->h; int x0=ic(ox-zx),x1=ic(ox+zx)+1,y0=ic(oy-zy),y1=ic(oy+zy)+1; if(x0<0)x0=0; if(y0<0)y0=0; if(x1>a->w)x1=a->w; if(y1>a->h)y1=a->h; float ix=(float)(1/zx),iy=(float)(1/zy); for(int y=y0;y<y1;y++){ float dy=(float)(y+.5-oy)*iy,dx=(float)(x0+.5-ox)*ix; dy*=dy; px-=x1>x0?x1-x0:0; for(int x=x0;x<x1;x++,dx+=ix){ float d=dx*dx+dy; if(d<1) pset(a,x,y,scl(c,(uint32_t)t[(int)(d*256)]+1)); } } } } }

/* ---------------- effect table ----------------
   fmt: i int, c colour list, 55 ints as K, F 260 byte file name, v version byte + code sections (old files: 256 bytes each), s section with length; digits = code slot (0 init 1 frame 2 beat 3 point) */
SMALL static void f_list(Avs*,E*);
#define LISTV "enabled clear beat alphain alphaout w h"
static const Def DL={-2,"Effect list",0,LISTV,f_list};
static const Def DF[]={
    {0,"Simple","ici",0,f_simple},{1,"Dot Plane","iiiiiiii",0,f_dplane},{2,"Oscilloscope Star","icii",0,f_ostar},{3,"Fadeout","ii",0,f_fade},{4,"Blitter Feedback","iiiii",0,f_blitter},{5,"OnBeat Clear","iii",0,f_obclear},{6,"Blur","ii",0,f_blur},{7,"Bass Spin","iiii",0,f_bspin},{8,"Moving Particle","iiiiii",0,f_part},{9,"Roto Blitter","iiiiiiii",0,f_roto},
    {10,"SVP",0,0,0},{11,"Colorfade","iiiiiii",0,f_cfade},{12,"Color Clip","iiii",0,f_cclip},{13,"Rotating Stars","c",0,f_rstar},{14,"Ring","icii",0,f_ring},{15,"Movement","M","w h b x y d r",f_move},{16,"Scatter","i",0,f_scatter},{17,"Dot Grid","ciiii",0,f_dgrid},{18,"Buffer Save","iiii",0,f_save},{19,"Dot Fountain","iiiiiiii",0,f_dfount},
    {20,"Water","i",0,f_water},{21,"Comment","",0,f_none},{22,"Brightness","iiiiiiiiii",0,f_bright},{23,"Interleave","iiiiiiiiii",0,f_inter},{24,"Grain","iiiii",0,f_grain},{25,"Clear Screen","iiiii",0,f_clear},{26,"Mirror","iiiii",0,f_mirror},{27,"Starfield","iiiiiiiii",0,f_stars},{28,"Text",0,0,0},{29,"Bump","iiiiiiis1s2s0iiii","w h isbeat x y islbeat bi",f_bump},
    {30,"Mosaic","iiiiiii",0,f_mosaic},{31,"Water Bump","iiiiiiii",0,f_wbump},{32,"AVI",0,0,0},{33,"Custom BPM","iiiiiii",0,f_bpm},{34,"Picture",0,0,0},{35,"Dynamic Distance Modifier","v3120.ii","w h b d",f_ddm},{36,"Superscope","v3120.ici","w h b n i v x y red green blue linesize skip drawmode",f_scope},{37,"Invert","i",0,f_invert},{38,"Unique Tone","iiiii",0,f_tone},{39,"Timescope","iiiiii",0,f_tscope},
    {40,"Set Render Mode","i",0,f_mode},{41,"Interferences","iiiiiiiiiiiiii",0,f_interf},{42,"Dynamic Shift","v012.ii","w h b x y alpha",f_dshift},{43,"Dynamic Movement","v3120.iiiiiiii","w h b x y d r alpha",f_dm},{44,"Fast Brightness","i",0,f_fbright},{45,"Color Modifier","v3120.i","w h beat red green blue",f_cmod},
    {99,"Channel Shift","ii",0,f_chshift},{99,"Color Reduction","Fi",0,f_creduce},{99,"Multiplier","i",0,f_mult},{99,"Convolution Filter","K",0,f_conv},{99,"Color Map","P",0,f_cmap},{99,"Normalise","i",0,f_norm},{99,"Buffer Blend","iiii",0,f_bufblend},{99,"Texer II","iFiiii-s0s1s2s3","w h b n i v x y iw ih sizex sizey red green blue skip",f_texer},{99,"Global","G","w h b",f_global} };
#define ND (int)(sizeof DF/sizeof*DF)
/* APE names of effects that were separate plugins in old versions */
static const struct { const char*n; int id; } OLD[]={{"Winamp Brightness",22},{"Winamp Interleave",23},{"Winamp Grain",24},{"Winamp ClearScreen",25},{"Winamp Mirror",26},{"Winamp Starfield",27},{"Winamp Text",28},{"Winamp Bump",29},{"Winamp Mosaic",30},{"Winamp AVI",32},{"Nullsoft Picture",34},{"Winamp Interf",41}};

/* ---------------- lists ---------------- */
static const uint8_t LM[14]={B_IGN,B_REPL,B_AVG,B_MAX,B_ADD,B_SUB,B_BUS,B_LINE,B_PIX,B_XOR,B_ADJ,B_MUL,B_BUF,B_MIN};
SMALL static void lblend(Avs*a,uint32_t*d,const uint32_t*s,int m,int al,int buf,int inv){ m=LM[m<14?m:0]; if(m!=B_BUF){ blit(d,s,a->w,a->h,m,al); return; } const uint32_t*b=sav(a,buf&7); if(b) for(int i=0;i<a->n;i++){ int l=LU(b[i]); if(inv) l=255-l; d[i]=mixp(d[i],s[i],(uint32_t)(l+(l>>7))); } }
/* p: 0 mode 1 alpha in 2 alpha out 3 buffer in 4 buffer out 5 invert in 6 invert out 7 on beat only 8 frames 9 use code */
SMALL static void f_list(Avs*a,E*e){ int*p=e->p,m=p[0],on=!(m&2),clr=m&1,ai=c8(p[1]),ao=c8(p[2]),bi=m>>8&31,bo=(m>>16&31)^1; if(!a->fb||!a->tmp) return;
    if(e==a->root){ if(clr) memset(a->fb,0,(size_t)a->n*4); for(int i=0;i<e->nk;i++) e->k[i]->d->fn(a,e->k[i]); return; }
    if(p[7]){ if(a->beat) e->st[1]=p[8]; if(e->st[1]>0){ e->st[1]--; on=1; } else on=a->beat; }
    if(p[9]&&e->x){ double*v=e->x->V; v[0]=on; v[1]=clr; v[2]=a->beat; v[3]=ai/255.; v[4]=ao/255.; v[5]=a->w; v[6]=a->h; if(!e->st[7]){ e->st[7]=1; ex_run(e->x,0); } ex_run(e->x,1); on=fabs(v[0])>1e-5; clr=fabs(v[1])>1e-5; a->beat=fabs(v[2])>1e-5; ai=v[3]>0?v[3]<1?(int)(v[3]*255):255:0; ao=v[4]>0?v[4]<1?(int)(v[4]*255):255:0; }
    if(!on) return; int s0=a->lm,s1=a->la,s2=a->lw,direct=bi==1&&bo==1; uint32_t*par=a->fb; a->lm=B_REPL; a->la=128; a->lw=1;
    if(!direct){ if(!e->own||e->gen!=a->gen){ free(e->own); e->own=calloc((size_t)a->n,4); e->gen=a->gen; if(!e->own) return; } a->fb=e->own; } if(clr) memset(a->fb,0,(size_t)a->n*4);
    if(!direct) lblend(a,a->fb,par,bi,ai,p[3],p[5]); for(int i=0;i<e->nk;i++) e->k[i]->d->fn(a,e->k[i]);
    if(!direct){ e->own=a->fb; a->fb=par; lblend(a,par,e->own,bo,ao,p[4],p[6]); } a->lm=s0; a->la=s1; a->lw=s2; }

/* ---------------- file ---------------- */
static uint32_t hash(uint32_t h,const uint8_t*p,size_t n){ while(n--) h=(h^*p++)*16777619u; return h; }
typedef struct { const uint8_t*p,*e; } Rd;
static int gi(Rd*r){ if(r->e-r->p<4){ r->p=r->e; return 0; } const uint8_t*p=r->p; r->p+=4; return (int)(p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24); }
SMALL static void rep(Avs*a,const char*f,const char*n,const char*m){ char b[300]; int l=snprintf(b,sizeof b,"%s: %s%s%s\n",f,n,*m?": ":"",m); for(char*q=b;*q;q++) if((uint8_t)*q>126||((uint8_t)*q<32&&q[1])) *q='?'; if(!a->rep||strstr(a->rep,b)) return; int k=(int)strlen(a->rep); if(l<(int)sizeof b&&k+l<a->cap) memcpy(a->rep+k,b,(size_t)l+1); }
SMALL static void code(Avs*a,E*e,int slot,const uint8_t*p,size_t n){ char*s,err[160]; if(!e->x) return; const uint8_t*z=memchr(p,0,n); if(z) n=(size_t)(z-p); if(!(s=malloc(n+1))) return; memcpy(s,p,n); s[n]=0; if(!ex_comp(e->x,slot,s,err,sizeof err)){ rep(a,"code",e->d->name,err); if(a->err&&a->cnt==a->want&&!*a->err){ snprintf(a->err,(size_t)a->ecap,"%s",err); a->epos=ex_errpos; } } free(s); }
SMALL static void gstr(Avs*a,E*e,int slot,Rd*r){ uint32_t n=(uint32_t)gi(r); if(n>(size_t)(r->e-r->p)) n=(uint32_t)(r->e-r->p); code(a,e,slot,r->p,n); r->p+=n; }
SMALL static void zstr(Avs*a,E*e,int slot,Rd*r){ const uint8_t*z=memchr(r->p,0,(size_t)(r->e-r->p)); size_t n=(size_t)((z?z:r->e)-r->p); code(a,e,slot,r->p,n); r->p+=n+(z!=0); }
SMALL static void efree(E*e){ if(!e) return; for(int i=0;i<e->nk;i++) efree(e->k[i]); free(e->k); free(e->col); free(e->b); free(e->own); ex_free(e->x); free(e); }
SMALL static E*enew(const Def*d){ E*e=calloc(1,sizeof*e); if(e){ e->d=d; if(d->vars&&!(e->x=ex_new(d->vars))){ free(e); return 0; } if(e->x) e->x->avs=1; } return e; }
SMALL static void colmap(E*e,Rd*r){ for(int i=0;i<4;i++) e->p[i]=gi(r); int cnt[8],n=0; for(int i=0;i<8;i++){ int on=gi(r),c=gi(r); r->p=r->e-r->p<52?r->e:r->p+52; cnt[i]=c<0||c>256?0:c; if(!on) cnt[i]=-cnt[i]-1; } if(!(e->col=calloc(8*256,4))) return;   /* header: on, colours, id, name[48] (?) */
    for(int i=0;i<8;i++){ int on=cnt[i]>=0,c=on?cnt[i]:-cnt[i]-1; int ps[256]; uint32_t q[256]; int k=0; for(int j=0;j<c;j++){ int P=c8(gi(r)); uint32_t C=(uint32_t)gi(r)&0xFFFFFF; gi(r); int z=k++; for(;z&&ps[z-1]>P;z--){ ps[z]=ps[z-1]; q[z]=q[z-1]; } ps[z]=P; q[z]=C; } if(!on||!k) continue; uint32_t*t=e->col+256*n++; for(int v=0,j=0;v<256;v++){ while(j<k&&ps[j]<v) j++; t[v]=j==0?q[0]:j==k?q[k-1]:mixp(q[j-1],q[j],(uint32_t)((v-ps[j-1])*256/(ps[j]-ps[j-1]))); } } e->nc=n; }
SMALL static void movement(Avs*a,E*e,Rd*r){ int*p=e->p; p[0]=gi(r); const char*s=0; if(p[0]==32767){ if(r->p<r->e&&*r->p==1){ r->p++; gstr(a,e,3,r); } else { size_t n=(size_t)(r->e-r->p); if(n>256) n=256; code(a,e,3,r->p,n); r->p+=n; } } for(int i=1;i<6;i++) p[i]=gi(r); if(!p[0]&&r->p<r->e) p[0]=gi(r); if(p[0]!=32767){ if((unsigned)p[0]>23) p[0]=0; s=MV[p[0]]; p[3]=p[5]=0; } if(s){ if(*s=='*'){ p[3]=1; s++; } if(*s=='~'){ p[5]=1; s++; } code(a,e,3,(const uint8_t*)s,strlen(s)); } }
SMALL static E*effect(Avs*a,const Def*d,Rd r){ E*e=enew(d); if(!e) return 0; int n=0;
    for(const char*f=d->fmt;*f;f++) switch(*f){ case 'i': e->p[n++]=gi(&r); break; case 'K': while(n<55) e->p[n++]=gi(&r); break; case 'F': r.p=r.e-r.p<260?r.e:r.p+260; break; case '-': r.p=r.e-r.p<4&&0?r.e:r.p; break;
        case 'c': { int c=gi(&r); if(c<0||c>16) c=0; if(c&&!(e->col=malloc((size_t)c*4))) c=0; e->nc=c; for(int i=0;i<c;i++) e->col[i]=(uint32_t)gi(&r)&0xFFFFFF; break; }
        case 's': f++; gstr(a,e,*f-'0',&r); break;
        case 'v': { int nw=r.p<r.e&&*r.p==1; if(nw) r.p++; for(f++;*f!='.';f++) if(nw) gstr(a,e,*f-'0',&r); else { size_t l=(size_t)(r.e-r.p); if(l>256) l=256; code(a,e,*f-'0',r.p,l); r.p+=l; } break; }
        case 'M': movement(a,e,&r); break; case 'P': colmap(e,&r); break;
        case 'G': gi(&r); r.p=r.e-r.p<24?r.e:r.p+24; for(int i=0;i<3;i++) zstr(a,e,i,&r); break; }           /* load time, 24 unknown bytes, init, frame, beat (?) */
    return e; }
SMALL static int chain(const uint8_t*p,const uint8_t*e){ while(p<e){ if(e-p<8) return 0; Rd r={p,e}; int id=gi(&r); if(id>=16384){ if(e-r.p<36) return 0; r.p+=32; } else if(id<-2||id>60) return 0; uint32_t n=(uint32_t)gi(&r); if(n>(size_t)(e-r.p)) return 0; p=r.p+n; } return 1; }
SMALL static int has(const char*s,const char*t){ size_t n=strlen(t); for(;*s;s++){ size_t i=0; while(i<n&&s[i]&&tolower((uint8_t)s[i])==tolower((uint8_t)t[i])) i++; if(i==n) return 1; } return 0; }
SMALL static E*list(Avs*a,const uint8_t*p,size_t n){ E*e=enew(&DL); if(!e) return 0; Rd r={p,p+n}; if(n) e->p[0]=*r.p++;
    if(e->p[0]&128){ e->p[0]=gi(&r); unsigned x=(unsigned)e->p[0]>>24; const uint8_t*b=r.p-4,*o[3]={b+x,b+x+4,b+36}; if(r.e-b>=4) for(int i=1;i<9&&(size_t)(i*4)<x;i++) e->p[i]=gi(&r); else x=0; for(int i=0;i<3;i++) if(x&&(size_t)(o[i]-b)<=(size_t)(r.e-b)&&chain(o[i],r.e)){ r.p=o[i]; break; } } e->sum=hash(2166136261u,p,(size_t)(r.p-p));     /* length byte: the block may or may not count its first dword, so take what parses */
    if(++a->depth<16) while(r.e-r.p>=8&&a->cnt<2000){ int id=gi(&r); char nm[33]={0}; if(id>=16384){ if(r.e-r.p<36) break; memcpy(nm,r.p,32); r.p+=32; } uint32_t l=(uint32_t)gi(&r); if(l>(size_t)(r.e-r.p)) l=(uint32_t)(r.e-r.p); Rd q={r.p,r.p+l}; r.p+=l; const Def*d=0; E*k=0; a->cnt++;
        if(id>=16384&&has(nm,"Effect List Config")){ e->sum=hash(e->sum,q.p,l); if(a->cnt==a->want) a->wat=e; e->p[9]=gi(&q); gstr(a,e,0,&q); gstr(a,e,1,&q); continue; }
        if(id==-2) k=list(a,q.p,l); else { if(id>=16384) for(size_t i=0;i<sizeof OLD/sizeof*OLD;i++) if(has(nm,OLD[i].n)) id=OLD[i].id; for(int i=0;i<ND&&!d;i++) if(id<16384?DF[i].id==id&&id!=99:DF[i].id==99&&has(nm,DF[i].name)) d=DF+i; if(!d||!d->fn){ if(!d&&id<16384) snprintf(nm,sizeof nm,"effect %d",id); rep(a,"unsupported",d?d->name:nm,""); continue; } if((k=effect(a,d,q))){ k->sum=hash(2166136261u,q.p,l); if(a->cnt==a->want) a->wat=k; } }
        if(k){ E**t=realloc(e->k,(size_t)(e->nk+1)*sizeof*t); if(!t){ efree(k); break; } e->k=t; t[e->nk++]=k; } }
    a->depth--; return e; }
SMALL static void drop(Avs*a){ free(a->fb); free(a->tmp); a->fb=a->tmp=0; for(int i=0;i<8;i++){ free(a->sav[i]); a->sav[i]=0; } }
void avs_free(Avs*a){ if(a){ drop(a); efree(a->root); free(a); } }
/* Hands what an effect has built up while running to its successor in the edited preset. Unchanged effects get everything, changed ones their variables. */
SMALL static void carry(E*o,E*n,int keep,const E*wat,int bad){
    int same=o->sum==n->sum; if(o->x&&n->x&&(same||keep||n!=wat)){ Ex*p=o->x,*q=n->x; for(int i=0;i<q->nv;i++) for(int j=0;j<p->nv;j++) if(!strcmp(q->nm[i],p->nm[j])){ q->V[i]=p->V[j]; break; } float*t=q->mem; q->mem=p->mem; p->mem=t; n->st[7]=o->st[7]; }
    if(n==wat&&bad&&o->x&&n->x){ Ex*t=n->x; n->x=o->x; o->x=t; n->st[7]=o->st[7]; }     /* a typing error: the last good code goes on */
    if(same){ memcpy(n->st,o->st,sizeof n->st); memcpy(n->f,o->f,sizeof n->f); n->b=o->b; o->b=0; } n->own=o->own; o->own=0; n->gen=o->gen;
    for(int pass=0;pass<2;pass++) for(int i=0;i<n->nk;i++){ E*k=n->k[i]; for(int j=0;j<o->nk&&!k->met;j++){ E*q=o->k[j]; if(!q||q->d!=k->d||(!pass&&(q->sum!=k->sum||k->d==&DL))) continue; k->met=1; carry(q,k,keep,wat,bad); efree(q); o->k[j]=0; } } }
Avs*avs_edit(Avs*o,const uint8_t*d,size_t n,int want,int keep,char*err,int cap){
    if(cap>0) *err=0; if(n<25||memcmp(d,"Nullsoft AVS Preset 0.",22)) return o; Avs*a=calloc(1,sizeof*a); if(!a) return o; a->want=want; a->err=err; a->ecap=cap; a->root=list(a,d+24,n-24); if(!a->root){ free(a); return o; } a->err=0; ex_errpos=a->epos; if(!o) return a;
    a->w=o->w; a->h=o->h; a->n=o->n; a->gen=o->gen; a->fb=o->fb; a->tmp=o->tmp; o->fb=o->tmp=0; memcpy(a->sav,o->sav,sizeof a->sav); memset(o->sav,0,sizeof o->sav); carry(o->root,a->root,keep,a->wat,*err!=0); avs_free(o); return a; }
double avs_var(Avs*a,const char*n){ if(a&&a->wat&&a->wat->x) for(int i=0;i<a->wat->x->nv;i++) if(!strcmp(a->wat->x->nm[i],n)) return a->wat->x->V[i]; return 0; }
Avs*avs_load(const uint8_t*d,size_t n,char*report,int cap){
    if(report&&cap>0) *report=0; else report=0; if(n<24||memcmp(d,"Nullsoft AVS Preset 0.",22)||(d[22]!='1'&&d[22]!='2')||d[23]!=26) return 0; Avs*a=calloc(1,sizeof*a); if(!a) return 0; ex_reset(); a->rep=report; a->cap=cap; a->root=list(a,d+24,n-24); a->rep=0; if(!a->root){ free(a); return 0; } return a; }
void avs_frame(Avs*a,uint32_t*px,int w,int h,const ScopeIn*in){
    if(!a||w<8||h<8||w>4096||h>4096||w*h>1<<22) return; if(w!=a->w||h!=a->h){ drop(a); a->w=w; a->h=h; a->n=w*h; a->gen++; a->fb=calloc((size_t)a->n,4); a->tmp=calloc((size_t)a->n,4); } if(!a->fb||!a->tmp){ a->w=0; return; }
    a->in=in; a->beat=snd_frame(in,&a->dt); for(int k=0;k<3;k++) for(int i=0;i<288;i++){ float q=1-snd_spec[k][i]; snd_spec[k][i]=1-q*q; }   /* presets expect a livelier spectrum */
    for(int i=0;i<576;i++){ float l=in->wave[i][0],r=in->wave[i][1]; l=l>1?1:l>-1?l:-1; r=r>1?1:r>-1?r:-1; a->osc[0][i]=(l+r)*.5f; a->osc[1][i]=l; a->osc[2][i]=r; for(int k=0;k<3;k++) a->sp[k][i]=i&1&&i<575?(snd_spec[k][i/2]+snd_spec[k][i/2+1])*.5f:snd_spec[k][i/2]; }
    a->lm=B_REPL; a->la=128; a->lw=1; ex_budget=10000000; f_list(a,a->root); const uint32_t*restrict f=a->fb; uint32_t*restrict o=px; for(int i=0,n=a->n;i<n;i++){ uint32_t c=f[i]; o[i]=0xFF000000u|c<<16|(c&0xFF00)|c>>16; } }
