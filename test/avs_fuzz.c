/* mutates presets: avs_fuzz rounds file.avs ... ; build with -fsanitize=address,undefined */
#include "../core/avs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef OFF
#define OFF 0
#endif
static uint32_t s; static uint32_t R(uint32_t n){ s^=s<<13; s^=s>>17; s^=s<<5; return s%n; }
int main(int c,char**v){ int N=atoi(v[1]),ok=0; long nf=0; static uint8_t o[100000]; static ScopeIn in; char rep[300]; for(int q=0;q<N;q++){ s=(uint32_t)(q+OFF)*7919+1; FILE*f=fopen(v[2+R((uint32_t)c-2)],"rb"); if(!f) return 2; size_t n=fread(o,1,sizeof o,f); fclose(f); size_t cut=R(8)?n:R((uint32_t)n+1); uint8_t*d=malloc(cut+!cut); memcpy(d,o,cut);
        int m=q<c-2?0:(int)R(12); static const uint32_t X[]={0,1,2,0xFFFFFFFF,0x7FFFFFFF,0x80000000,255,256,32767,65536,100000,0xFFFFFFFE,16384}; while(m--&&cut>30){ size_t p=24+R((uint32_t)cut-28); if(R(3)) d[p]=(uint8_t)R(256); else { uint32_t x=X[R(13)]; memcpy(d+p,&x,4); } if(!R(6)){ size_t l=R(64),t=24+R((uint32_t)cut-24); if(p+l<=cut&&t+l<=cut) memmove(d+t,d+p,l); } }
        Avs*a=avs_load(d,cut,rep,1+(int)R(300)); free(d); if(!a) continue; ok++; int w=8+(int)R(150),h=8+(int)R(120); in.playing=1; in.rate=44100; in.dt=R(9)?.016:3; for(int k=0;k<4;k++,nf++){ if(k==3&&R(3)==0){ w=8+(int)R(80); h=8+(int)R(80); } uint32_t*px=malloc((size_t)w*h*4); float g=k&1?1:.01f; for(int i=0;i<576;i++){ in.wave[i][0]=g*((float)R(2001)/1000-1); in.wave[i][1]=R(500)?g*((float)R(2001)/1000-1):9; } avs_frame(a,px,w,h,&in); free(px); } avs_free(a); }
    printf("%d presets, %d loaded, %ld frames\n",N,ok,nf); return 0; }
