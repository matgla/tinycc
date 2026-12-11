/* docs/bugs/alive-share-misses-dead-def-write.md:
 * ra_alive_build marks an instruction in a vreg's row only when the vreg is
 * live-in or live-out there.  A def whose value is never read is neither, but
 * it still writes the register: ra_alive_reg_shareable then takes the owner for
 * dead across the new interval, lends its register, and the owner's dead def
 * overwrites the borrower.  The reproducer below (report, unchanged) has the
 * asm output x defined but never read again, sharing y's register. */
#include <stdio.h>
int sink;
__attribute__((noinline)) int f(int *p, int c) {
  int a0 = p[0];
  int a1 = p[1];
  int a2 = p[2];
  int a3 = p[3];
  int a4 = p[4];
  int a5 = p[5];
  int a6 = p[6];
  int a7 = p[7];
  int a8 = p[8];
  int a9 = p[9];
  int x = p[20] * 3;
  sink = x + c;
  int y = c * 7 + 1;
  int z = c ^ 0x55;
  __asm__ volatile("" : "=r"(x) : "0"(c + 999));
  sink += y * 3 + z;
  return a0*2 + a1*3 + a2*4 + a3*5 + a4*6 + a5*7 + a6*8 + a7*9 + a8*10 + a9*11 + y + z*5;
}
/* Neighbouring case the fix must keep: the asm output IS read afterwards, so
 * its interval is a real live range and no dead def is involved. */
__attribute__((noinline)) int g(int *p, int c) {
  int y = c * 7 + 1;
  int x;
  __asm__ volatile("" : "=r"(x) : "0"(c + 999));
  return x + y;
}
int main(void){int p[24]; for(int i=0;i<24;i++)p[i]=i*i+1; int r=f(p,5); printf("%d\n",r); printf("%d\n",sink); printf("%d\n",g(p,5)); return 0;}