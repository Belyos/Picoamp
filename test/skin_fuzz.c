/* Mutates skins (.wsz) before and after compression and draws them. usage: skin_fuzz ROUNDS file.wsz ... (build with -fsanitize=address,undefined) */
#include "../core/ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint32_t R=1; static uint32_t rnd(void){ R^=R<<13; R^=R>>17; R^=R<<5; return R; }
typedef struct { uint8_t *b; size_t n,cap; int c; uint8_t dir[1<<16]; size_t dn; } Z;
static void w(Z*z,const void*p,size_t n){ if(z->n+n>z->cap){ z->cap=(z->n+n)*2; z->b=realloc(z->b,z->cap); } memcpy(z->b+z->n,p,n); z->n+=n; }
static void p2(uint8_t*o,unsigned v){ o[0]=(uint8_t)v; o[1]=(uint8_t)(v>>8); } static void p4(uint8_t*o,uint32_t v){ p2(o,v&65535); p2(o+2,v>>16); }
/* store entry uncompressed, damaged */
static int add(void*u,const char*nm,uint8_t*d,size_t n){ Z*z=u; size_t l=strlen(nm),h=rnd()%3?(n<70?n:70):n; if(z->dn+46+l>sizeof z->dir) return 0; for(int k=rnd()%6;k>0&&n;k--) d[rnd()%h]=(uint8_t)(rnd()%3?rnd():rnd()%2?255:0); if(rnd()%8==0) n=rnd()%(n+1); if(!n) return 0;
    uint8_t a[46]={0}; uint32_t at=(uint32_t)z->n; p4(a,0x04034b50); p4(a+18,(uint32_t)n); p4(a+22,(uint32_t)n); p2(a+26,(unsigned)l); w(z,a,30); w(z,nm,l); w(z,d,n); memset(a,0,46); p4(a,0x02014b50); p4(a+20,(uint32_t)n); p4(a+24,(uint32_t)n); p2(a+28,(unsigned)l); p4(a+42,at); memcpy(z->dir+z->dn,a,46); memcpy(z->dir+z->dn+46,nm,l); z->dn+=46+l; z->c++; return 0; }
int main(int c,char**v){ int N=atoi(v[1]),ok=0,all=0; static uint32_t px[UI_W*420]; ui.state=1; ui.len=200000; ui.pos=5000; ui.eqwin=1; ui.ch=2; ui.thumb=.5f; strcpy(ui.title,"fuzz \xC3\xA4\xC3"); for(int i=0;i<1024;i++) ui.wave[i]=(float)(i%50)/25-1;
    for(int a=2;a<c;a++){ FILE*f=fopen(v[a],"rb"); if(!f) continue; fseek(f,0,SEEK_END); long n=ftell(f); rewind(f); uint8_t*o=malloc(n); if(fread(o,1,n,f)){} fclose(f);
        for(int i=0;i<N;i++){ R=a*7919+i*104729+1; uint8_t*d; size_t m; if(i&1){ m=rnd()%5?n:1+rnd()%n; d=malloc(m); memcpy(d,o,m); for(int k=1+rnd()%20;k>0;k--) d[rnd()%2?rnd()%m:m-1-rnd()%(m<900?m:900)]=(uint8_t)rnd(); }
            else { Z*z=calloc(1,sizeof*z); zip_each(o,n,add,z); uint32_t at=(uint32_t)z->n; w(z,z->dir,z->dn); uint8_t e[22]={0}; p4(e,0x06054b50); p2(e+8,z->c); p2(e+10,z->c); p4(e+12,(uint32_t)z->dn); p4(e+16,at); w(z,e,22); m=z->n; d=malloc(m); memcpy(d,z->b,m); free(z->b); free(z); }
            all++; if(skin_load(d,m)){ ok++; ui.vis=i%3; ui.eqon=i&4; ui_draw(px,300+rnd()%120); } free(d); } free(o); }
    skin_load(0,0); printf("ok, %d of %d loaded\n",ok,all); return 0; }
