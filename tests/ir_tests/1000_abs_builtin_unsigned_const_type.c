/* docs/bugs/abs-builtin-unsigned-constant-loses-long.md:
 * __builtin_ulabs(constant) must have type unsigned long, like the
 * non-folded (variable) case. The frontend constant folder dropped VT_LONG. */
#include <stdio.h>
#ifndef __TINYC__
#define __builtin_ulabs(x) ((unsigned long)((x)<0 ? -(unsigned long)(x) : (unsigned long)(x)))
#endif
#define T(e) _Generic((e), unsigned int:1, unsigned long:2, unsigned long long:3, default:4)
#define TS(e) _Generic((e), int:1, long:2, long long:3, default:4)
__attribute__((noinline)) int f(long x){ return T(__builtin_ulabs(x)); }
int main(void){
  printf("%d\n", T(__builtin_ulabs(-5L)));
  printf("%d\n", f(-5));
  /* neighbouring cases the fix must keep */
  printf("%d %d %d\n", T(__builtin_ulabs(5L)), T(__builtin_ulabs(0L)),
         T(__builtin_uabs(-5)));
  printf("%d %d %d %d\n", T(__builtin_ullabs(-5LL)), TS(__builtin_abs(-5)),
         TS(__builtin_labs(-5L)), TS(__builtin_llabs(-5LL)));
  printf("%u %llu %d %d\n", (unsigned)__builtin_ulabs(-5L),
         (unsigned long long)__builtin_ullabs(-5LL),
         (int)__builtin_labs(-5L), (int)__builtin_uabs(-5));
  return 0; }