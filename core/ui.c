/* Classic skin renderer and hit testing. Written for Picoamp, MIT. */
#include "ui.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
UI ui={.vol=.8f,.vis=1,.plwin=1};
enum { S_MAIN,S_TITLE,S_CB,S_NUM,S_NUMX,S_TEXT,S_PP,S_MONO,S_POS,S_VOL,S_BAL,S_SHUF,S_PL,S_EQ,NS };
static const char*const FN[NS]={"main","titlebar","cbuttons","numbers","nums_ex","text","playpaus","monoster","posbar","volume","balance","shufrep","pledit","eqmain"};
typedef struct { int w,h; uint32_t*p; } Img;
static Img def[NS],cur[NS]; static uint32_t vc[24],dvc[24],plc[4],dplc[4]; static int built;
#define RGB(r,g,b) (0xFF000000u|(uint32_t)(b)<<16|(uint32_t)(g)<<8|(uint32_t)(r))
static const Img*S(int i){ return cur[i].p?cur+i:i==S_BAL&&cur[S_VOL].p?cur+S_VOL:def+i; }

/* ---------- BMP ---------- */
static uint32_t u4(const uint8_t*p){return p[0]|p[1]<<8|p[2]<<16|(uint32_t)p[3]<<24;} static int u2(const uint8_t*p){return p[0]|p[1]<<8;}
static int bmp(Img*o,const uint8_t*d,size_t n){
    if(n<54||d[0]!='B'||d[1]!='M') return 0; uint32_t off=u4(d+10),hs=u4(d+14); if(hs<12||hs>n-14) return 0; int w,h,bpp,cmp=0,pe=4; uint32_t used=0;
    if(hs==12){ w=u2(d+18);h=u2(d+20);bpp=u2(d+24);pe=3; } else { w=(int)u4(d+18);h=(int)u4(d+22);bpp=u2(d+28);cmp=u4(d+30);used=u4(d+46); }
    int td=h<0; if(td){ if(h<-4096) return 0; h=-h; } if(w<1||h<1||w>4096||h>4096) return 0; uint32_t pal[256]={0}; if(bpp<=8){ const uint8_t*q=d+14+hs; int c=used&&used<256?(int)used:1<<bpp; for(int i=0;i<c&&q+3<=d+n;i++,q+=pe) pal[i]=RGB(q[2],q[1],q[0]); }
    if(off>=n) return 0; uint32_t*p=calloc((size_t)w*h,4); if(!p) return 0; const uint8_t*q=d+off,*e=d+n; for(int i=0;i<w*h;i++)p[i]=bpp<=8?pal[0]:RGB(0,0,0);
    #define PUT(x,y,c) do{ int X=(x),Y=(y); if(X>=0&&X<w&&Y>=0&&Y<h) p[(td?Y:h-1-Y)*w+X]=(c); }while(0)
    if((cmp==1&&bpp==8)||(cmp==2&&bpp==4)){ int x=0,y=0; while(q+2<=e&&y<h){ int a=*q++,b=*q++; if(a){ for(int i=0;i<a;i++,x++) PUT(x,y,pal[bpp==8?b:(i&1?b&15:b>>4)]); } else if(b==0){x=0;y++;} else if(b==1) break; else if(b==2){ if(q+2>e)break; x+=*q++; y+=*q++; } else { int by=bpp==8?b:(b+1)/2; if(q+by>e)break; for(int i=0;i<b;i++,x++) PUT(x,y,pal[bpp==8?q[i]:(i&1?q[i/2]&15:q[i/2]>>4)]); q+=by+(by&1); } } }
    else if(cmp==0||cmp==3){ size_t st=((size_t)w*bpp+31)/32*4; uint32_t m[3]={0x7C00,0x3E0,0x1F}; if(cmp==3&&bpp==16&&14+40+12<=n) for(int i=0;i<3;i++) m[i]=u4(d+54+4*i); int sh[3],mx[3]; for(int i=0;i<3;i++){ sh[i]=0; while(m[i]&&!(m[i]>>sh[i]&1))sh[i]++; mx[i]=m[i]>>sh[i]; if(!mx[i])mx[i]=1; }
        for(int y=0;y<h;y++){ const uint8_t*r=q+st*y; if(r>=e) break; for(int x=0;x<w;x++){ uint32_t c; if(bpp==8){ if(r+x>=e)break; c=pal[r[x]]; } else if(bpp==4){ if(r+x/2>=e)break; c=pal[x&1?r[x/2]&15:r[x/2]>>4]; } else if(bpp==1){ if(r+x/8>=e)break; c=pal[r[x/8]>>(7-(x&7))&1]; } else if(bpp==16){ if(r+2*x+2>e)break; uint32_t v=u2(r+2*x); c=RGB(((v&m[0])>>sh[0])*255/mx[0],((v&m[1])>>sh[1])*255/mx[1],((v&m[2])>>sh[2])*255/mx[2]); } else if(bpp==24||bpp==32){ const uint8_t*z=r+(size_t)x*(bpp/8); if(z+3>e)break; c=RGB(z[2],z[1],z[0]); } else { free(p); return 0; } PUT(x,y,c); } } }
    else { free(p); return 0; }
    o->w=w;o->h=h;o->p=p; return 1;
}

/* ---------- built-in skin, drawn entirely in code ---------- */
static const char R2[]="0123456789~.:()-'!_+\\/[]^&%,=$#";      /* second row of text.bmp */
static const uint8_t FONT[][5]={ /* 4-bit rows, bit3 = left */
{6,9,15,9,9},{14,9,14,9,14},{7,8,8,8,7},{14,9,9,9,14},{15,8,14,8,15},{15,8,14,8,8},{7,8,11,9,7},{9,9,15,9,9},{14,4,4,4,14},{1,1,1,9,6},{9,10,12,10,9},{8,8,8,8,15},{9,15,15,9,9},{9,13,15,11,9},{6,9,9,9,6},{14,9,14,8,8},{6,9,9,11,7},{14,9,14,10,9},{7,8,6,1,14},{14,4,4,4,4},{9,9,9,9,6},{9,9,9,6,6},{9,9,15,15,9},{9,9,6,9,9},{10,10,4,4,4},{15,2,4,8,15},{10,10,0,0,0},{6,11,11,8,7}};
static const uint8_t FN2[31][5]={{6,9,9,9,6},{4,12,4,4,14},{14,1,6,8,15},{14,1,6,1,14},{9,9,15,1,1},{15,8,14,1,14},{6,8,14,9,6},{15,1,2,4,4},{6,9,6,9,6},{6,9,7,1,6},{0,0,0,0,10},{0,0,0,0,4},{0,4,0,4,0},{2,4,4,4,2},{4,2,2,2,4},{0,0,14,0,0},{4,4,0,0,0},{4,4,4,0,4},{0,0,0,0,15},{0,4,14,4,0},{8,8,4,2,2},{1,1,2,4,4},{6,4,4,4,6},{6,2,2,2,6},{4,10,0,0,0},{4,10,5,10,5},{9,1,6,8,9},{0,0,0,4,8},{0,14,0,14,0},{7,12,6,3,14},{10,15,10,15,10}};
static const uint8_t FN3[5][5]={{4,6,9,15,9},{9,6,9,9,6},{9,6,9,15,9},{6,1,2,0,2},{0,10,4,10,0}};
#define BODY0 RGB(44,38,66)
#define LCD RGB(12,14,24)
#define MINT RGB(110,255,190)
#define DIM RGB(40,74,70)
#define PINK RGB(255,92,138)
#define GOLD RGB(255,196,84)
static Img*mk(int i,int w,int h,uint32_t c){ Img*m=def+i; m->w=w;m->h=h;m->p=malloc((size_t)w*h*4); for(int k=0;k<w*h;k++)m->p[k]=c; return m; }
static void px(Img*m,int x,int y,uint32_t c){ if(x>=0&&y>=0&&x<m->w&&y<m->h) m->p[y*m->w+x]=c; }
static void box(Img*m,int x,int y,int w,int h,uint32_t c){ for(int j=0;j<h;j++)for(int i=0;i<w;i++)px(m,x+i,y+j,c); }
static uint32_t mixc(uint32_t a,uint32_t b,float t){ uint32_t o=0xFF000000u; for(int s=0;s<24;s+=8){ float v=(a>>s&255)*(1-t)+(b>>s&255)*t; o|=(uint32_t)(v+.5f)<<s; } return o; }
static void grad(Img*m,int x,int y,int w,int h,uint32_t a,uint32_t b){ for(int j=0;j<h;j++) box(m,x,y+j,w,1,mixc(a,b,h>1?j/(float)(h-1):0)); }
static void bevel(Img*m,int x,int y,int w,int h,int in){ uint32_t l=in?RGB(16,13,26):RGB(120,108,164),d=in?RGB(88,78,124):RGB(18,15,28); box(m,x,y,w,1,l); box(m,x,y,1,h,l); box(m,x,y+h-1,w,1,d); box(m,x+w-1,y,1,h,d); }
static void body(Img*m,int x,int y,int w,int h){ for(int j=0;j<h;j++)for(int i=0;i<w;i++){ float t=j/(float)(h>1?h-1:1); uint32_t c=mixc(RGB(66,56,98),RGB(32,27,50),t); if((i+j)%4==0)c=mixc(c,RGB(0,0,0),.07f); px(m,x+i,y+j,c); } }
static void btn(Img*m,int x,int y,int w,int h,int dn){ grad(m,x,y,w,h,dn?RGB(50,42,78):RGB(98,86,142),dn?RGB(76,64,116):RGB(52,44,80)); bevel(m,x,y,w,h,dn); }
static void glyph(Img*m,int x,int y,const uint8_t*g,uint32_t c){ for(int r=0;r<5;r++)for(int b=0;b<4;b++) if(g[r]>>(3-b)&1) px(m,x+b,y+r,c); }
static const uint8_t*gl(int ch){ if(ch>='A'&&ch<='Z') return FONT[ch-'A']; if(ch>='0'&&ch<='9') return FN2[ch-'0']; return 0; }
static void word(Img*m,int x,int y,const char*s,uint32_t c){ for(;*s;s++,x+=5){ const uint8_t*g=gl(*s); if(g) glyph(m,x,y,g,c); } }
static void digit(Img*m,int x,int n){ static const uint8_t SG[11]={0x3F,6,0x5B,0x4F,0x66,0x6D,0x7D,7,0x7F,0x6F,0}; int s=n>=0&&n<=10?SG[n]:0x40; uint32_t o=MINT,f=RGB(22,34,40);
    box(m,x+1,0,6,1,s&1?o:f); box(m,x+1,1,6,1,s&1?o:f); for(int i=0;i<2;i++){ box(m,x+6+i,1,1,5,s&2?o:f); box(m,x+6+i,7,1,5,s&4?o:f); box(m,x+i,7,1,5,s&16?o:f); box(m,x+i,1,1,5,s&32?o:f); } box(m,x+1,11,6,2,s&8?o:f); box(m,x+1,6,6,1,s&64?o:f); }
static void icon(Img*m,int k,int x,int y,uint32_t c){ /* 9x7 transport icons */
    if(k==0){ box(m,x,y,2,7,c); for(int i=0;i<4;i++) box(m,x+3+i,y+3-i,1,1+2*i,c); box(m,x+6,y,2,7,c);} if(k==1) for(int i=0;i<4;i++) box(m,x+1+2*i,y+i,2,7-2*i,c); if(k==2){ box(m,x+1,y,3,7,c); box(m,x+5,y,3,7,c);} if(k==3) box(m,x+1,y,7,7,c);
    if(k==4){ box(m,x+1,y,2,7,c); for(int i=0;i<4;i++) box(m,x+2+i,y+i,1,7-2*i,c); box(m,x+7,y,2,7,c);} if(k==5){ for(int i=0;i<4;i++) box(m,x+4-i,y+i,1+2*i,1,c); box(m,x+1,y+5,7,2,c);} }
static void build(void){
    if(built) return; built=1;
    for(int i=0;i<24;i++) dvc[i]=RGB(0,0,0);
    dvc[0]=LCD; dvc[1]=RGB(28,34,50); for(int i=0;i<16;i++) dvc[2+i]=i<8?mixc(PINK,GOLD,i/7.f):mixc(GOLD,MINT,(i-8)/7.f); for(int i=0;i<5;i++) dvc[18+i]=mixc(RGB(255,255,255),MINT,i/4.f); dvc[23]=RGB(230,230,255);
    dplc[0]=0xFF6EFFBE; dplc[1]=0xFFFFFFFF; dplc[2]=0xFF0C0E18; dplc[3]=0xFF3A3262;
    Img*m=mk(S_MAIN,275,116,0); body(m,0,0,275,116); bevel(m,0,0,275,116,0);
    box(m,10,22,94,42,LCD); bevel(m,9,21,96,44,1); box(m,107,23,161,14,LCD); bevel(m,106,22,163,16,1); box(m,108,41,21,10,LCD); bevel(m,107,40,23,12,1); box(m,153,41,15,10,LCD); bevel(m,152,40,17,12,1); word(m,132,43,"KBPS",RGB(170,158,214)); word(m,171,43,"KHZ",RGB(170,158,214)); bevel(m,15,71,250,12,1);
    box(m,74,29,2,2,MINT); box(m,74,35,2,2,MINT); for(int i=0;i<13;i++) for(int j=0;j<15;j++){ float a=i-6,b=j-7; float r=sqrtf(a*a+b*b); if(r<6.4f) px(m,253+i,91+j,mixc(PINK,GOLD,j/14.f)); } word(m,257,96,"P",RGB(40,20,50));
    m=mk(S_TITLE,344,87,BODY0); for(int k=0;k<2;k++){ int y=k*15; grad(m,27,y,275,14,k?RGB(48,42,72):RGB(112,64,140),k?RGB(36,31,54):RGB(58,38,92)); uint32_t c=k?RGB(130,120,160):RGB(255,225,240); word(m,27+120,y+5,"PICOAMP",c); for(int s=0;s<2;s++) for(int i=0;i<3;i++) box(m,s?27+162:27+20,y+4+2*i,s?76:94,1,k?RGB(64,56,92):mixc(PINK,GOLD,i/2.f)); for(int i=0;i<3;i++) box(m,27+7,y+4+3*i,8,1,c); box(m,27+245,y+9,7,1,c); for(int i=0;i<7;i++){ px(m,27+264+i,y+4+i,c); px(m,27+270-i,y+4+i,c); } box(m,27+254,y+4,7,2,c); }
    m=mk(S_CB,136,36,0); for(int k=0;k<5;k++) for(int d=0;d<2;d++){ int x=23*k,w=k==4?22:23; btn(m,x,18*d,w,18,d); icon(m,k,x+7+d,5+18*d+d,d?GOLD:RGB(240,236,255)); } for(int d=0;d<2;d++){ btn(m,114,16*d,22,16,d); icon(m,5,121+d,4+16*d+d,d?GOLD:RGB(240,236,255)); }
    m=mk(S_NUMX,108,13,LCD); for(int i=0;i<11;i++) digit(m,9*i,i); digit(m,99,99);
    m=mk(S_NUM,99,13,LCD); for(int i=0;i<11;i++) digit(m,9*i,i);
    m=mk(S_TEXT,155,18,LCD); for(int i=0;i<28;i++) glyph(m,5*i,0,FONT[i],MINT); for(int i=0;i<31;i++) glyph(m,5*i,6,FN2[i],MINT); for(int i=0;i<5;i++) glyph(m,5*i,12,FN3[i],MINT);
    m=mk(S_PP,42,9,LCD); for(int i=0;i<5;i++) box(m,1+i,i,1,9-2*i,MINT); box(m,10,0,2,9,GOLD); box(m,14,0,2,9,GOLD); box(m,19,1,7,7,PINK);
    m=mk(S_MONO,58,24,BODY0); for(int k=0;k<2;k++){ uint32_t c=k?RGB(92,82,128):MINT; body(m,0,12*k,58,12); word(m,0,12*k+3,"STEREO",c); word(m,33,12*k+3,"MONO",c); }
    m=mk(S_POS,307,10,LCD); grad(m,0,3,248,4,RGB(30,34,56),RGB(52,46,84)); for(int d=0;d<2;d++){ btn(m,248+30*d,0,29,10,d); for(int i=0;i<3;i++) box(m,258+30*d+3*i,3,1,4,d?GOLD:MINT); }
    for(int b=0;b<2;b++){ m=mk(b?S_BAL:S_VOL,68,433,LCD); for(int f=0;f<28;f++){ int y=15*f,x=b?9:0,w=b?38:68; body(m,0,y,68,15); bevel(m,x,y+3,w,7,1); float t=f/27.f; int n=(int)((w-2)*(b?t/2:t)); for(int i=0;i<w-2;i++){ int on=b?abs(i-(w-2)/2)<=n:i<n; box(m,x+1+i,y+4,1,5,on?mixc(MINT,b?GOLD:PINK,b?t:i/(float)(w-2)):LCD); } } for(int d=0;d<2;d++){ btn(m,d?0:15,422,14,11,d); box(m,(d?0:15)+6,425,2,5,d?GOLD:MINT); } }
    m=mk(S_SHUF,92,85,BODY0); for(int s=0;s<4;s++){ int on=s>1,d=s&1; uint32_t c=on?MINT:RGB(190,180,226); btn(m,0,15*s,28,15,d); word(m,7,15*s+5,"REP",c); btn(m,28,15*s,47,15,d); word(m,32,15*s+5,"SHUFFLE",c); } for(int on=0;on<2;on++) for(int d=0;d<2;d++){ int x=46*d,y=61+12*on; uint32_t c=on?MINT:RGB(190,180,226); btn(m,x,y,23,12,d); word(m,x+7,y+4,"EQ",c); btn(m,x+23,y,23,12,d); word(m,x+30,y+4,"PL",c); }
    m=mk(S_PL,280,186,BODY0); for(int k=0;k<2;k++){ int y=21*k; uint32_t a=k?RGB(48,42,72):RGB(112,64,140),b=k?RGB(36,31,54):RGB(58,38,92); grad(m,0,y,280,20,a,b); for(int i=0;i<3;i++){ box(m,127,y+5+3*i,25,1,k?RGB(64,56,92):mixc(PINK,GOLD,i/2.f)); box(m,8,y+5+3*i,17,1,k?RGB(64,56,92):mixc(PINK,GOLD,i/2.f)); } word(m,26+30,y+7,"PLAYLIST",RGB(255,225,240)); }
        body(m,0,42,12,29); body(m,31,42,20,29); for(int j=0;j<29;j++){ px(m,11,42+j,RGB(16,13,26)); px(m,31,42+j,RGB(88,78,124)); box(m,36,42+j,8,1,LCD); } for(int j=42;j<71;j++){ uint32_t c=RGB(48,41,72); box(m,0,j,11,1,c); box(m,32,j,3,1,c); box(m,45,j,6,1,c); } btn(m,52,53,8,18,0); btn(m,61,53,8,18,1); body(m,0,72,125,38); body(m,126,72,150,38); body(m,179,0,25,38); box(m,0,72,276,1,RGB(88,78,124)); box(m,179,0,25,1,RGB(88,78,124)); btn(m,11,80,30,20,0); word(m,19,88,"ADD",MINT); btn(m,43,80,40,20,0); word(m,53,88,"MENU",RGB(240,236,255));
    m=mk(S_EQ,275,315,BODY0); body(m,0,0,275,116); bevel(m,0,0,275,116,0); bevel(m,85,16,115,21,1); box(m,86,17,113,19,LCD); { static const char*L[10]={"60","170","310","600","1K","3K","6K","12K","14K","16K"}; for(int i=0;i<10;i++) word(m,85+18*i-(int)strlen(L[i])*5/2,104,L[i],RGB(170,158,214)); word(m,19,104,"PRE",RGB(170,158,214)); word(m,46,38,"12",RGB(170,158,214)); word(m,51,66,"0",RGB(170,158,214)); word(m,46,95,"12",RGB(170,158,214)); }
        for(int k=0;k<2;k++){ grad(m,0,134+15*k,275,14,k?RGB(48,42,72):RGB(112,64,140),k?RGB(36,31,54):RGB(58,38,92)); word(m,115,139+15*k,"EQUALIZER",RGB(255,225,240)); }
        for(int d=0;d<2;d++) for(int on=0;on<2;on++){ int x=(d?128:10)+59*on; btn(m,x,119,26,12,d); word(m,x+8,123,"ON",on?MINT:RGB(190,180,226)); } btn(m,224,164,44,12,0); btn(m,224,176,44,12,1); for(int d=0;d<2;d++) word(m,229,168+12*d,"PRESETS",RGB(240,236,255));
        for(int f=0;f<28;f++){ int x=13+15*(f%14),y=164+65*(f/14); body(m,x,y,14,63); bevel(m,x+4,y,6,63,1); int h=(int)(61*(f/27.f)); box(m,x+5,y+1,4,61,LCD); grad(m,x+5,y+62-h,4,h,mixc(MINT,PINK,f/27.f),MINT); } for(int d=0;d<2;d++){ btn(m,0,164+12*d,11,11,d); box(m,2,169+12*d,7,1,d?GOLD:MINT); }
        box(m,0,294,113,19,LCD); box(m,0,303,113,1,RGB(28,34,50)); for(int i=0;i<19;i++) px(m,115,294+i,mixc(PINK,MINT,i/18.f)); }

/* ---------- loading ---------- */
typedef struct { Img im[NS]; uint32_t vc[24],pl[4]; int n,hv,hp; } L;
static int hex(const char*s,uint32_t*o){ while(*s==' '||*s=='#'||*s=='"')s++; unsigned v; if(sscanf(s,"%6x",&v)!=1) return 0; *o=0xFF000000u|v; return 1; }
static int file(void*u,const char*n,uint8_t*d,size_t z){
    L*l=u; const char*b=n; for(const char*q=n;*q;q++) if(*q=='/'||*q=='\\') b=q+1; char t[40]; int k=0; for(;b[k]&&k<39;k++) t[k]=(char)tolower((uint8_t)b[k]); t[k]=0; char*x=strrchr(t,'.'); if(!x) return 0; *x++=0;
    if(!strcmp(x,"bmp")){ for(int i=0;i<NS;i++) if(!strcmp(t,FN[i])&&!l->im[i].p&&bmp(&l->im[i],d,z)) l->n++; }
    else if(!strcmp(x,"txt")){ char*s=(char*)d;                      /* zip_each zero-terminates */
        if(!strcmp(t,"viscolor")){ int i=0; while(*s&&i<24){ int r,g,c; if(sscanf(s," %d , %d , %d",&r,&g,&c)==3||sscanf(s," %d %d %d",&r,&g,&c)==3) l->vc[i++]=RGB(r&255,g&255,c&255); while(*s&&*s!='\n')s++; if(*s)s++; } l->hv=i==24; }
        else if(!strcmp(t,"pledit")){ static const char*K[4]={"normal","current","normalbg","selectedbg"}; l->hp=1; while(*s){ while(*s=='\n'||*s=='\r'||*s==' '||*s=='\t')s++; char w[16]; int i=0; while(isalpha((uint8_t)*s)&&i<15) w[i++]=(char)tolower((uint8_t)*s++); w[i]=0; while(*s==' ')s++; if(*s=='=') for(int j=0;j<4;j++) if(!strcmp(w,K[j])) hex(s+1,&l->pl[j]); while(*s&&*s!='\n')s++; } } }
    return 0;
}
int skin_load(const uint8_t*z,size_t n){
    build(); L l; memset(&l,0,sizeof l); memcpy(l.vc,dvc,sizeof dvc); memcpy(l.pl,dplc,sizeof dplc);
    if(z){ zip_each(z,n,file,&l); if(!l.im[S_MAIN].p){ for(int i=0;i<NS;i++) free(l.im[i].p); return 0; } static const uint32_t P[4]={0xFF00FF00,0xFFFFFFFF,0xFF000000,0xFF0000C6}; if(!l.hp) memcpy(l.pl,P,sizeof P); if(!l.hv) memcpy(l.vc,dvc,sizeof dvc); }
    for(int i=0;i<NS;i++){ free(cur[i].p); cur[i]=l.im[i]; } memcpy(vc,l.vc,sizeof vc); memcpy(plc,l.pl,sizeof plc); return 1;
}
uint32_t ui_plcolor(int i){ return plc[i&3]; }

/* ---------- drawing ---------- */
static uint32_t*O; static int OH;
static void blit(int s,int sx,int sy,int w,int h,int x,int y){ const Img*m=S(s); for(int j=0;j<h;j++){ int Y=y+j,q=sy+j; if(Y<0||Y>=OH||q<0||q>=m->h) continue; for(int i=0;i<w;i++){ int X=x+i,p=sx+i; if(X>=0&&X<UI_W&&p>=0&&p<m->w) O[Y*UI_W+X]=m->p[q*m->w+p]; } } }
static void dot(int x,int y,uint32_t c){ if(x>=0&&x<UI_W&&y>=0&&y<OH) O[y*UI_W+x]=c; }
static int cell(int c){ c=toupper(c); if(c>='A'&&c<='Z') return c-'A'; if(c=='"') return 26; if(c=='@') return 27; if(c=='?') return 65; if(c=='*') return 66; const char*q=c>32?strchr(R2,c):0; return q?31+(int)(q-R2):30; }
static int utf(const char**s){ const uint8_t*p=(const uint8_t*)*s; int c=*p++; if(c>=0xC0&&*p){ int n=c>=0xF0?3:c>=0xE0?2:1; c&=0x3F>>n; while(n--&&(*p&0xC0)==0x80) c=c<<6|(*p++&63); } *s=(const char*)p; return c; }
static int tcell(int c){ switch(c){ case 0xC4:case 0xE4:return 64; case 0xD6:case 0xF6:return 63; case 0xC5:case 0xE5:return 62; case 0xDC:case 0xFC:return cell('U'); case 0xDF:return cell('S'); case 0x2013:case 0x2014:return cell('-'); case 0x2019:case 0xB4:return cell('\''); }
    if(c>=0xC0&&c<0x100){ static const char T[]="AAAAAAACEEEEIIIIDNOOOOOXOUUUUYTSAAAAAAACEEEEIIIIDNOOOOO/OUUUUYTY"; return cell(T[c-0xC0]); } if(c<128) return cell(c); return cell('?'); }
static void ch(int c,int x,int y,int x0,int x1){ const Img*m=S(S_TEXT); int sx=c%31*5,sy=c/31*6; for(int j=0;j<6;j++)for(int i=0;i<5;i++){ int X=x+i; if(X>=x0&&X<x1&&sy+j<m->h&&sx+i<m->w) dot(X,y+j,m->p[(sy+j)*m->w+sx+i]); } }
static void text(const char*s,int x,int y,int x0,int x1){ while(*s){ int c=utf(&s); ch(tcell(c),x,y,x0,x1); x+=5; } }
static int press; static float dragv; static int dpos,inside;       /* press = event id being held */
static void vis(int x,int y){
    static float bar[19],pk[19],pv[19]; static float W[512]; static float tw[2][256]; static uint8_t rv[512]; static uint16_t rr[512]; (void)rv;
    if(!ui.vis){ for(int j=0;j<16;j++)for(int i=0;i<76;i++)dot(x+i,y+j,vc[0]); return; }
    for(int j=0;j<16;j++)for(int i=0;i<76;i++)dot(x+i,y+j,vc[(i&1)==0&&(j&1)?1:0]);
    if(ui.state==0) { memset(bar,0,sizeof bar); memset(pk,0,sizeof pk); return; }
    if(ui.vis==2){ int l=8; for(int i=0;i<76;i++){ float v=ui.wave[i*7]; int q=8-(int)lrintf(v*9); q=q<0?0:q>15?15:q; int a=i?l:q,b=q; if(a>b){int t=a;a=b;b=t;} for(int j=a;j<=b;j++){ int d=abs(j-8)/2; dot(x+i,y+j,vc[18+(d>4?4:d)]); } l=q; } return; }
    if(!W[1]) for(int i=0;i<512;i++){ W[i]=.5f-.5f*cosf(6.2831853f*i/511); int r=0; for(int b=0;b<9;b++) if(i>>b&1) r|=256>>b; rr[i]=r; if(i<256){ tw[0][i]=cosf(6.2831853f*i/512); tw[1][i]=-sinf(6.2831853f*i/512); } }
    if(ui.state==1){ float re[512],im[512]; for(int i=0;i<512;i++){ re[rr[i]]=ui.wave[i]*W[i]; im[i]=0; }
        for(int n=2;n<=512;n*=2) for(int k=0;k<512;k+=n) for(int j=0;j<n/2;j++){ int a=k+j,b=a+n/2; float c=tw[0][j*512/n],s=tw[1][j*512/n],r=re[b]*c-im[b]*s,q=re[b]*s+im[b]*c; re[b]=re[a]-r; im[b]=im[a]-q; re[a]+=r; im[a]+=q; }
        for(int b=0;b<19;b++){ int lo=(int)powf(2,b*.4f),hi=(int)powf(2,(b+1)*.4f); lo+=b<5?b/2:0; if(hi<=lo)hi=lo+1; if(hi>256)hi=256; float m=0; for(int i=lo;i<hi;i++){ float a=re[i]*re[i]+im[i]*im[i]; if(a>m)m=a; } float v=(10*log10f(m/16384+1e-9f)+52+b*.6f)*16/50; v=v<0?0:v>16?16:v; bar[b]=v>bar[b]?v:bar[b]-.6f<0?0:bar[b]-.6f; if(bar[b]>=pk[b]){pk[b]=bar[b];pv[b]=0;} else { pv[b]+=.012f; pk[b]-=pv[b]; if(pk[b]<0)pk[b]=0; } } }
    for(int b=0;b<19;b++){ int h=(int)bar[b]; for(int j=0;j<h;j++) for(int i=0;i<3;i++) dot(x+4*b+i,y+15-j,vc[2+15-j]); int p=(int)pk[b]; if(p>0) for(int i=0;i<3;i++) dot(x+4*b+i,y+16-p,vc[23]); }
}
static void eqcurve(int y0){ const Img*m=S(S_EQ); if(m->h<313) return; blit(S_EQ,0,294,113,19,86,y0+17); int l=-1; for(int i=0;i<109;i++){ float t=i/108.f*9; int k=(int)t; if(k>8)k=8; float f=t-k,a=ui.eq[1+k],b=ui.eq[2+k],z=k?ui.eq[k]:a,e=k<8?ui.eq[3+k]:b; float v=a+.5f*f*(b-z+f*(2*z-5*a+4*b-e+f*(3*(a-b)+e-z))); int q=9-(int)lrintf(v/12*9); q=q<0?0:q>18?18:q; int A=l<0?q:l,B=q; if(A>B){int s=A;A=B;B=s;} for(int j=A;j<=B;j++) dot(88+i,y0+17+j,m->p[(294+j)*m->w+115]); l=q; } }
static int ey(void){ return ui.eqwin?116:-1; }
static int py(void){ return 116+(ui.eqwin?116:0); }
void ui_plrect(int h,int r[4]){ int y=py(); r[0]=12;r[1]=y+20;r[2]=UI_W-20;r[3]=h-38; if(!ui.plwin||r[3]<r[1])r[3]=r[1]; }
void ui_draw(uint32_t*out,int h){
    build(); if(!vc[0]&&!plc[0]) skin_load(0,0); O=out;OH=h; for(int i=0;i<UI_W*h;i++)out[i]=0xFF000000;
    blit(S_MAIN,0,0,275,116,0,0); blit(S_TITLE,27,0,275,14,0,0);
    int st=ui.state; blit(S_PP,st==1?0:st==2?9:18,0,9,9,26,28); if(st==1) blit(S_PP,36,0,3,9,24,28);
    /* clock */
    if(st&&!ui.still&&!(st==2&&(ui.now/500)&1)){ int64_t t=ui.pos/1000; int neg=ui.remain&&ui.len>0; if(neg)t=(ui.len-ui.pos)/1000; if(t<0)t=0; int mi=(int)(t/60),s=(int)(t%60); if(mi>99){ s=mi%60; mi/=60; if(mi>99)mi=99; } int nx=cur[S_NUMX].p||!cur[S_NUM].p?S_NUMX:S_NUM,D[4]={mi/10,mi%10,s/10,s%10}; static const int X[4]={48,60,78,90}; for(int i=0;i<4;i++) blit(nx,9*D[i],0,9,13,X[i],26); if(neg){ if(nx==S_NUMX) blit(nx,99,0,9,13,36,26); else blit(nx,20,6,5,1,38,32); } }
    vis(24,43);
    /* title */
    { char b[420]; const char*s=ui.title; static char last[64]; static int64_t t0; if(strncmp(last,s,63)){ strncpy(last,s,63); t0=ui.now; } if(press==EV_VOL){ snprintf(b,sizeof b,"VOLUME: %d%%",(int)lrintf(ui.vol*100)); s=b; } else if(press==EV_BAL){ int p=(int)lrintf(ui.bal*100); if(p) snprintf(b,sizeof b,"BALANCE: %d%% %s",abs(p),p<0?"LEFT":"RIGHT"); else strcpy(b,"BALANCE: CENTER"); s=b; } else if(press==EV_SEEK&&ui.len>0){ int a=(int)(dragv*ui.len/1000),c=(int)(ui.len/1000); snprintf(b,sizeof b,"SEEK TO: %d:%02d/%d:%02d (%d%%)",a/60,a%60,c/60,c%60,(int)(dragv*100)); s=b; } else if(press>=100&&press<111){ static const char*N[11]={"PREAMP","60HZ","170HZ","310HZ","600HZ","1KHZ","3KHZ","6KHZ","12KHZ","14KHZ","16KHZ"}; snprintf(b,sizeof b,"EQ: %s %+.1f DB",N[press-100],ui.eq[press-100]); s=b; }
      for(int i=0;i<31;i++) ch(30,111+5*i,27,111,265);
      int n=0; for(const char*q=s;*q;n++) utf(&q); if(n<=30) text(s,111,27,111,265); else { int W=(n+7)*5; int o=(int)(((ui.now-t0)/30)%W); if(ui.now-t0<1500) o=0; else o=(int)(((ui.now-t0-1500)/30)%W); text(s,111-o,27,111,265); text("  ***  ",111-o+n*5,27,111,265); text(s,111-o+W,27,111,265); } }
    if(st){ char b[16]; int k=ui.kbps>999?999:ui.kbps; snprintf(b,sizeof b,"%3d",k); text(b,111,43,111,126); snprintf(b,sizeof b,"%2d",ui.khz>99?99:ui.khz); text(b,156,43,156,166); }
    blit(S_MONO,29,st&&ui.ch==1?0:12,27,12,212,41); blit(S_MONO,0,st&&ui.ch>1?0:12,29,12,239,41);
    { int f=(int)lrintf(ui.vol*27); blit(S_VOL,0,15*f,68,13,107,57); blit(S_VOL,press==EV_VOL?0:15,422,14,11,107+(int)lrintf(ui.vol*51),58); f=(int)lrintf(fabsf(ui.bal)*27); blit(S_BAL,9,15*f,38,13,177,57); blit(S_BAL,press==EV_BAL?0:15,422,14,11,177+(int)lrintf((ui.bal+1)/2*24),58); }
    #define DN(e) (press==(e)&&inside)
    blit(S_SHUF,DN(EV_EQWIN)?46:0,ui.eqwin?73:61,23,12,219,58); blit(S_SHUF,DN(EV_PLWIN)?69:23,ui.plwin?73:61,23,12,242,58);
    blit(S_POS,0,0,248,10,16,72); if(st&&ui.len>0){ float p=press==EV_SEEK?dragv:(float)ui.pos/(float)ui.len; p=p<0?0:p>1?1:p; blit(S_POS,press==EV_SEEK?278:248,0,29,10,16+(int)lrintf(p*219),72); }
    static const int CX[5]={0,23,46,69,92},CW[5]={23,23,23,23,22}; for(int i=0;i<5;i++) blit(S_CB,CX[i],DN(EV_PREV+i)?18:0,CW[i],18,16+CX[i],88); blit(S_CB,114,DN(EV_OPEN)?16:0,22,16,136,89);
    blit(S_SHUF,28,(ui.shuffle?30:0)+(DN(EV_SHUF)?15:0),47,15,164,89); blit(S_SHUF,0,(ui.repeat?30:0)+(DN(EV_REP)?15:0),28,15,210,89);
    if(ui.eqwin){ int y=ey(); blit(S_EQ,0,0,275,116,0,y); blit(S_EQ,0,134,275,14,0,y); blit(S_EQ,(DN(EV_EQ)?128:10)+(ui.eqon?59:0),119,26,12,14,y+18); blit(S_EQ,224,DN(EV_PRESET)?176:164,44,12,217,y+18);
        for(int i=0;i<11;i++){ int x=i?60+18*i:21; float t=(ui.eq[i]+12)/24; int f=(int)lrintf(t*27); blit(S_EQ,13+15*(f%14),164+65*(f/14),14,63,x,y+38); blit(S_EQ,0,press==100+i?176:164,11,11,x+1,y+38+(int)lrintf((1-t)*51)); } eqcurve(y); }
    if(ui.plwin&&h>py()+60){ int y=py(),b=h-38; for(int i=0;i<2;i++) for(int k=0;k<5;k++) blit(S_PL,127,0,25,20,i?200+25*k:25*k,y); for(int x=0;x<UI_W;x+=25) blit(S_PL,127,0,25,20,x,y); blit(S_PL,0,0,25,20,0,y); blit(S_PL,26,0,100,20,87,y); blit(S_PL,153,0,25,20,250,y);
        for(int q=y+20;q<b;q+=29){ int H=b-q<29?b-q:29; blit(S_PL,0,42,12,H,0,q); blit(S_PL,31,42,20,H,255,q); } uint32_t c=plc[2]; c=(c&0xFF00FF00)|(c>>16&255)|(c&255)<<16; for(int q=y+20;q<b;q++) for(int x=12;x<255;x++) dot(x,q,c);
        blit(S_PL,0,72,125,38,0,b); blit(S_PL,126,72,150,38,125,b); if(ui.thumb<1){ int R=b-y-20-18; blit(S_PL,52,53,8,18,260,y+20+(int)(ui.scroll*R)); } }
}

/* ---------- touch ---------- */
static int in(int x,int y,int a,int b,int w,int h){ return x>=a&&x<a+w&&y>=b&&y<b+h; }
static int hit(int x,int y,int h){                                    /* finger-sized zones around the tiny originals */
    if(y<19){ if(x<60) return EV_MENU; if(x>=257) return EV_CLOSE; if(x>=232) return EV_MIN; return EV_MENU; }
    if(y<116){
        if(in(x,y,12,84,119,32)){ int k=(x-16)/23; return EV_PREV+(k<0?0:k>4?4:k); } if(in(x,y,131,84,31,32)) return EV_OPEN; if(in(x,y,162,85,48,31)) return EV_SHUF; if(in(x,y,210,85,32,31)) return EV_REP; if(x>=243&&y>=86) return EV_LOGO;
        if(in(x,y,216,53,26,17)) return EV_EQWIN; if(in(x,y,242,53,33,17)) return EV_PLWIN; if(in(x,y,102,53,73,17)) return EV_VOL; if(in(x,y,175,53,41,17)) return EV_BAL; if(in(x,y,8,69,264,15)) return EV_SEEK;
        if(in(x,y,20,19,84,22)) return EV_TIME; if(in(x,y,14,41,90,24)) return EV_VIS; return 0; }
    if(ui.eqwin&&y<232){ y-=116; if(in(x,y,6,12,40,22)) return EV_EQ; if(in(x,y,206,12,69,22)) return EV_PRESET; if(y>=34){ if(x>=12&&x<44) return 100; int k=(x-76)/18; if(x>=76&&k<10) return 101+k; } return 0; }
    if(ui.plwin&&y>=h-38){ if(x<42) return EV_ADD; if(x<90) return EV_MENU; return 0; }
    return 0;
}
static int drag(int x,int y){
    float v; switch(press){ case EV_VOL: v=(x-107-7)/51.f; ui.vol=v<0?0:v>1?1:v; ui.val=ui.vol; return EV_VOL; case EV_BAL: v=(x-177-7)/12.f-1; v=v<-1?-1:v>1?1:v; if(fabsf(v)<.2f)v=0; ui.bal=v; ui.val=v; return EV_BAL; case EV_SEEK: v=(x-16-14)/219.f; dragv=v<0?0:v>1?1:v; return 0; }
    if(press>=100&&press<111){ v=12-(y-116-38-5)/51.f*24; v=v<-12?-12:v>12?12:v; if(fabsf(v)<.8f)v=0; ui.eq[press-100]=v; return EV_EQ; } return 0;
}
int ui_touch(int a,int x,int y,int h){
    if(a==0){ press=hit(x,y,h); inside=1; dpos=x; if(press==EV_SEEK&&(ui.len<=0||!ui.state)) press=0; if(press==EV_EQ) ui.val=1; return drag(x,y); }
    if(a==2){ inside=hit(x,y,h)==press; return drag(x,y); }
    int p=press; press=0; if(a==3||!p) return 0; if(p==EV_SEEK){ ui.val=dragv; return EV_SEEK; } if(p==EV_VOL||p==EV_BAL||p>=100) return 0; if(!inside) return 0;
    switch(p){ case EV_EQ: ui.eqon=!ui.eqon; break; case EV_EQWIN: ui.eqwin=!ui.eqwin; break; case EV_PLWIN: ui.plwin=!ui.plwin; break; case EV_TIME: ui.remain=!ui.remain; break; case EV_VIS: ui.vis=(ui.vis+1)%3; break; case EV_SHUF: ui.shuffle=!ui.shuffle; break; case EV_REP: ui.repeat=!ui.repeat; break; }
    return p;
}
