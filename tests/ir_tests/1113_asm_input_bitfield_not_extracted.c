#include <stdio.h>
struct Lbf { unsigned int a:5; unsigned int b:20; unsigned int c:7; };
__attribute__((noinline)) int plus_bf_shr(int v){
  struct Lbf s; s.a=v; s.b=77; s.c=42;
#ifdef __arm__
  asm volatile("lsrs %0, %0, #1" : "+r"(s.a) : : );
#else
  s.a = v >> 1;
#endif
  return s.a*1000000 + s.b*1000 + s.c;
}
int main(void){
  printf("%d %d\n", plus_bf_shr(17), plus_bf_shr(31));
  return 0;
}
