/* renders a scope program over a music file into a contact sheet: scope_shot music code.txt out.ppm w h */
#include "../core/pa.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
int main(int c,char**v){ (void)c; FILE*f=fopen(v[1],"rb"); fseek(f,0,2); long n=ftell(f); rewind(f); uint8_t*d=malloc(n+8); if(fread(d,1,n,f)){} fclose(f); Dec*D=pa_open(d,n); if(!D) return 1; f=fopen(v[2],"rb"); static char t[20000]; if(fread(t,1,19999,f)){} fclose(f); const char*k[4]={"","","",""}; char*s=t; for(int q=0;q<4;q++){ k[q]=s; s+=strcspn(s,"\1"); if(*s) *s++=0; } char e[200]; if(!scope_set(k,e,200)){ puts(e); return 1; }
    int w=atoi(v[4]),h=atoi(v[5]),B=D->rate/60; uint32_t*p=malloc(w*h*4); static ScopeIn in; static float b[4096*2]; FILE*o=fopen(v[3],"wb"); fprintf(o,"P6 %d %d 255\n",w,h*3); in.rate=D->rate; in.playing=1; in.dt=1/60.; D->seek(D,D->rate*12); double ms=0; for(int i=0;i<900;i++){ D->read(D,b,B); for(int j=0;j<576;j++){ in.wave[j][0]=b[2*j]; in.wave[j][1]=b[2*j+1]; } in.nch=D->chan?D->chan(D,in.ch,64):0; struct timespec a,z; clock_gettime(CLOCK_MONOTONIC,&a); scope_frame(p,w,h,&in); clock_gettime(CLOCK_MONOTONIC,&z); ms+=(z.tv_sec-a.tv_sec)*1e3+(z.tv_nsec-a.tv_nsec)/1e6; if(i==299||i==620||i==899) for(int j=0;j<w*h;j++){ fputc(p[j]&255,o); fputc(p[j]>>8&255,o); fputc(p[j]>>16&255,o); } } fclose(o); D->close(D); free(d); free(p); printf("%s: %.2f ms/frame\n",v[2],ms/900); return 0; }
