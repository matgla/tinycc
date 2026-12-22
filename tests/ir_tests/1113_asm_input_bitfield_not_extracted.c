/* docs/bugs/asm-input-bitfield-not-extracted.md: a "+r" inline asm
 * output bound to a bit-field was loaded as its whole container word,
 * not the field, so a body shifting the register saw neighbouring
 * fields' bits.  The report's reproducer is plus_bf_shr; the other
 * cases are neighbouring shapes the fix must also keep: a field at a
 * non-zero position, a signed field, short and char containers, and
 * 64-bit containers (field in the low word, wholly in the high word,
 * and crossing the 32-bit boundary).  The non-ARM branch computes the
 * same `field >>= 1` in C. */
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

struct Ubf { unsigned int a:3; unsigned int b:5; unsigned int c:24; };
__attribute__((noinline)) int pos_bf_shr(int v){
  struct Ubf s; s.a=5; s.b=v; s.c=42;
#ifdef __arm__
  asm volatile("lsrs %0, %0, #1" : "+r"(s.b) : : );
#else
  s.b = v >> 1;
#endif
  return s.a*1000000 + s.b*1000 + s.c;
}

struct Sbf { int a:3; int b:4; int c:25; };
__attribute__((noinline)) int signed_bf_shr(int v){
  struct Sbf s; s.a=5; s.b=v; s.c=42;
#ifdef __arm__
  asm volatile("lsrs %0, %0, #1" : "+r"(s.b) : : );
#else
  s.b = v >> 1;
#endif
  return s.a*1000000 + s.b*1000 + s.c;
}

struct Shbf { unsigned short a:4; unsigned short b:12; };
__attribute__((noinline)) int short_bf_shr(int v){
  struct Shbf s; s.a=v; s.b=15;
#ifdef __arm__
  asm volatile("lsrs %0, %0, #1" : "+r"(s.a) : : );
#else
  s.a = v >> 1;
#endif
  return s.a*10000 + s.b;
}

struct Chbf { unsigned char a:3; unsigned char b:5; };
__attribute__((noinline)) int char_bf_shr(int v){
  struct Chbf s; s.a=v; s.b=10;
#ifdef __arm__
  asm volatile("lsrs %0, %0, #1" : "+r"(s.a) : : );
#else
  s.a = v >> 1;
#endif
  return s.a*1000 + s.b;
}

struct Lbf64 { unsigned long long a:10; unsigned long long b:20; unsigned long long c:34; };
__attribute__((noinline)) int bf64_lo_shr(int v){
  struct Lbf64 s; s.a=v; s.b=77; s.c=42;
#ifdef __arm__
  asm volatile("lsrs %0, %0, #1" : "+r"(s.a) : : );
#else
  s.a = v >> 1;
#endif
  return (int)s.a*1000000 + s.b*1000 + s.c;
}

struct Lbf64hi { unsigned long long lo:40; unsigned long long hi:10; unsigned long long rest:14; };
__attribute__((noinline)) int bf64_hi_shr(int v){
  struct Lbf64hi s; s.lo=0x12345; s.hi=v; s.rest=42;
#ifdef __arm__
  asm volatile("lsrs %0, %0, #1" : "+r"(s.hi) : : );
#else
  s.hi = v >> 1;
#endif
  return (int)s.hi*1000000 + (int)(s.lo & 0xffff)*1000 + s.rest;
}

struct Lbf64x { unsigned long long lo:30; unsigned long long mid:10; unsigned long long rest:24; };
__attribute__((noinline)) int bf64_cross_shr(int v){
  struct Lbf64x s; s.lo=0x12345; s.mid=v; s.rest=42;
#ifdef __arm__
  asm volatile("lsrs %0, %0, #1" : "+r"(s.mid) : : );
#else
  s.mid = v >> 1;
#endif
  return (int)s.mid*1000000 + (int)(s.lo & 0xffff)*1000 + s.rest;
}

int main(void){
  printf("%d %d\n", plus_bf_shr(17), plus_bf_shr(31));
  printf("%d %d\n", pos_bf_shr(17), pos_bf_shr(31));
  printf("%d %d\n", signed_bf_shr(-8), signed_bf_shr(7));
  printf("%d %d\n", short_bf_shr(9), short_bf_shr(15));
  printf("%d %d\n", char_bf_shr(5), char_bf_shr(7));
  printf("%d %d\n", bf64_lo_shr(17), bf64_lo_shr(31));
  printf("%d %d\n", bf64_hi_shr(17), bf64_hi_shr(31));
  printf("%d %d\n", bf64_cross_shr(17), bf64_cross_shr(31));
  return 0;
}
