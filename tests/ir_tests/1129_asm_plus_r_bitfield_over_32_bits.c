/* docs/bugs/asm-plus-r-bitfield-over-32-bits.md: a "+r" asm output
 * bound to a bit-field wider than 32 bits. */
#include <stdio.h>
struct Lbf64 { unsigned long long a:34; unsigned long long b:20; unsigned long long c:10; };
__attribute__((noinline)) int f(int v){
  struct Lbf64 s; s.a=v; s.b=77; s.c=42;
#ifdef __arm__
  asm volatile("lsrs %0, %0, #1" : "+r"(s.a) : : );
#else
  s.a = v >> 1;
#endif
  return (int)s.a*1000000 + s.b*1000 + s.c;
}
int main(void){ printf("%d %d\n", f(17), f(31)); return 0; }
