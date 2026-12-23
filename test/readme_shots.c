/* Renders README pictures with the app's own code: built-in skin plus a scope in the playlist window.
   usage: readme_shots music scope.txt out.rgb seconds fps mode(0 player, 1 scope only) w h start */
#include "../core/pa.h"
#include "../core/ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint8_t *slurp(const char*p,long*n){ FILE*f=fopen(p,"rb"); if(!f) exit(2); fseek(f,0,SEEK_END); *n=ftell(f); rewind(f); uint8_t*b=calloc(*n+8,1); if(fread(b,1,*n,f)){} fclose(f); return b; }
int main(int c,char**v){ if(c<10) return 1; long n; uint8_t*d=slurp(v[1],&n); Dec*D=pa_open(d,n); if(!D) return 1; char*s=(char*)slurp(v[2],&n),e[200]; const char*k[4]; for(int q=0;q<4;q++){ k[q]=s; s+=strcspn(s,"\1"); if(*s) *s++=0; } if(!scope_set(k,e,200)){ puts(e); return 1; }
    double sec=atof(v[4]),st=atof(v[9]); int fps=atoi(v[5]),mode=atoi(v[6]),W=atoi(v[7]),H=atoi(v[8]),Z=2,r[4],sub=60/fps; ui.eqwin=mode==2; skin_load(0,0); if(mode!=1){ W=UI_W*Z; H*=Z; } ui_plrect(H/Z,r); int sw=mode!=1?(r[2]-r[0])*Z:W,sh=mode!=1?(r[3]-r[1])*Z:H; uint32_t*u=malloc(UI_W*(H/Z+1)*4),*p=malloc(sw*sh*4); uint8_t*o=malloc(W*H*3); FILE*f=fopen(v[3],"wb");
    static ScopeIn in; static float b[4096*2]; int B=D->rate/60; in.rate=D->rate; in.playing=1; in.dt=1/60.; D->seek(D,(int64_t)((st-3)*D->rate)); ui.state=1; ui.len=D->frames*1000/D->rate; ui.kbps=D->kbps; ui.khz=D->rate/1000; ui.ch=2; ui.eqon=1; ui.thumb=1; strcpy(ui.title,"PICOAMP - TINY NATIVE PLAYER FOR ANDROID"); static const float EQ[11]={0,5,4,1,-2,-3,-1,2,4,5,5}; memcpy(ui.eq,EQ,sizeof EQ);
    int total=(int)((sec+3)*60); for(int i=0;i<total;i++){ D->read(D,b,B); for(int j=0;j<576;j++){ in.wave[j][0]=b[2*j]; in.wave[j][1]=b[2*j+1]; ui.wave[j]=(b[2*j]+b[2*j+1])/2; } in.nch=D->chan?D->chan(D,in.ch,64):0; scope_frame(p,sw,sh,&in); ui.now=i*1000/60; ui.pos=(int64_t)((st-3)*1000)+ui.now; if(mode!=1) ui_draw(u,H/Z); if(i<180||i%sub) continue;
        for(int y=0;y<H;y++) for(int x=0;x<W;x++){ uint32_t q; if(mode==1) q=p[y*W+x]; else if(x>=r[0]*Z&&x<r[2]*Z&&y>=r[1]*Z&&y<r[3]*Z) q=p[(y-r[1]*Z)*sw+x-r[0]*Z]; else q=u[(y/Z)*UI_W+x/Z]; uint8_t*t=o+(y*W+x)*3; t[0]=(uint8_t)q; t[1]=(uint8_t)(q>>8); t[2]=(uint8_t)(q>>16); } fwrite(o,3,W*H,f); }
    fclose(f); return 0; }
