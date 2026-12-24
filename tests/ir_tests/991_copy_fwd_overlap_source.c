#include <stdio.h>
#include <string.h>

/* ssa:copy_fwd: copy 2 reads B (the destination of copy 1) as its source. The
   forwarded source is C+0, which would make copy 2 = memcpy(&C+4, &C+0, 20):
   source and destination overlap, and memcpy does not promise a result. */
typedef struct { int a[12]; } S;

__attribute__((noinline)) unsigned fn(int k)
{
  S B, C;
  B.a[0]=k+100+0; B.a[1]=k+100+1; B.a[2]=k+100+2; B.a[3]=k+100+3; B.a[4]=k+100+4; B.a[5]=k+100+5;
  B.a[6]=k+100+6; B.a[7]=k+100+7; B.a[8]=k+100+8; B.a[9]=k+100+9; B.a[10]=k+100+10; B.a[11]=k+100+11;
  C.a[0]=k+200+0; C.a[1]=k+200+1; C.a[2]=k+200+2; C.a[3]=k+200+3; C.a[4]=k+200+4; C.a[5]=k+200+5;
  C.a[6]=k+200+6; C.a[7]=k+200+7; C.a[8]=k+200+8; C.a[9]=k+200+9; C.a[10]=k+200+10; C.a[11]=k+200+11;
  memcpy(&B.a[0], &C.a[0], 24);   /* copy 1: B[0..6) = C[0..6) */
  memcpy(&C.a[1], &B.a[0], 20);   /* copy 2: C[1..6) = B[0..5); no overlap in the program */
  return B.a[3] + C.a[4] * 3u + C.a[2] * 5u;
}

int main(void)
{
  printf("%u\n", fn(1));
  return 0;
}
