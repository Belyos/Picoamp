#include "../core/ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
int main(int c,char**v){ int h=atoi(v[2]); ui.state=1;ui.pos=83000;ui.len=214000;ui.kbps=192;ui.khz=44;ui.ch=2;ui.now=100;ui.eqwin=c>4;ui.eqon=1;ui.vis=c>5?2:1;ui.thumb=.3f;ui.scroll=.2f; strcpy(ui.title,"1. Übermut - Größe zählt: Äpfel? (3:34)"); for(int i=0;i<11;i++)ui.eq[i]=8*sinf(i*.8f);
    if(strcmp(v[1],"-")){ FILE*f=fopen(v[1],"rb"); fseek(f,0,2); long n=ftell(f); rewind(f); uint8_t*d=malloc(n); if(fread(d,1,n,f)){} fclose(f); if(!skin_load(d,n)){puts("bad skin");return 1;} free(d);} else skin_load(0,0);
    uint32_t*p=malloc(275*h*4); for(int q=0;q<20;q++){ for(int i=0;i<1024;i++) ui.wave[i]=.5f*sinf(i*.06f+q)+.25f*sinf(i*.31f)+.1f*sinf(i*1.7f)+.05f*((rand()%200)/100.f-1); ui_draw(p,h);} FILE*o=fopen(v[3],"wb"); fprintf(o,"P6 275 %d 255\n",h); for(int i=0;i<275*h;i++){fputc(p[i]&255,o);fputc(p[i]>>8&255,o);fputc(p[i]>>16&255,o);} fclose(o); return 0; }
