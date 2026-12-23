#ifndef EXPR_H
#define EXPR_H
#include "scope.h"
#define EX_NV 512
typedef struct { const double*a,*b; double*d,k; int op,j; } Ins;      /* *d = *a op *b */
typedef struct { Ins*o; int n; } Code;
/* one variable namespace with four code slots (0 init, 1 frame, 2 beat, 3 point) and a private megabuf; reg00-99 and gmegabuf are shared */
typedef struct { Code c[4]; double V[EX_NV]; char nm[EX_NV][24]; int nv,avs; float*mem; } Ex;   /* avs: | & round, % takes absolute values, as the original does */
Ex*  ex_new(const char*names);      /* space separated; they get V[0], V[1], ... in that order */
int  ex_comp(Ex*,int slot,const char*src,char*err,int cap);   /* on failure the slot stays empty */
void ex_run(Ex*,int slot);
void ex_free(Ex*);
void ex_reset(void);                /* clears reg00-99 and gmegabuf */
extern int ex_budget;               /* instructions left; code stops when it runs out */
uint32_t ex_rand(void);
/* audio analysis shared by both renderers: call once per frame, returns 1 on a beat */
int  snd_frame(const ScopeIn*,double*dt);
extern float snd_spec[3][288];      /* mid, left, right; 0..1 */
#endif
