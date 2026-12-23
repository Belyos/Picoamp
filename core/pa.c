#include "pa.h"
#include <string.h>
void text_clean(char*o,size_t cap,const uint8_t*s,size_t n){
    size_t k=0; for(size_t i=0;i<n&&s[i]&&k+3<cap;i++){ uint8_t c=s[i]; if(c<32)c=' '; if(c<128)o[k++]=c; else {o[k++]=0xC0|c>>6;o[k++]=0x80|(c&63);} }
    while(k&&o[k-1]==' ')k--; o[k]=0;
}
/* Unreal package (.umx): the music object is a plain module stored somewhere inside */
static Dec*umx(const uint8_t*d,size_t n){
    for(size_t i=64;i+1100<n&&i<(1u<<20);i++){ Dec*r=0; const uint8_t*p=d+i;
        if(!memcmp(p,"IMPM",4)||!memcmp(p,"Extended Module: ",17)||!memcmp(p+44,"SCRM",4)||!memcmp(p+1080,"M.K.",4)) r=mod_open(p,n-i);
        if(r) return r; }
    return 0;
}
Dec*pa_open(const uint8_t*d,size_t n){
    Dec*r; if(n>1200&&d[0]==0xC1&&d[1]==0x83&&d[2]==0x2A&&d[3]==0x9E) return umx(d,n);
    if((r=flac_open(d,n))||(r=vorbis_open(d,n))) return r;
    if((r=wav_open(d,n))||(r=mod_open(d,n))||(r=mp3_open(d,n))) return r; return 0;
}
