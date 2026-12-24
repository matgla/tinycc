#include <stdio.h>
#include <stdint.h>
long add(long, long); int inc(int); unsigned mul_hi(unsigned, unsigned); long shl(long, int);
void mem_inc(int *); long glob(void); long swap(long *, long); int with_rbx(int);
int many(int, int, int, int, int, int); int swapped(int, int); uint64_t imm(void);
long twice(long); long triple(long); int count_down(int); int is_neg(int);
long mods(long, long, long, long, long, long, long, long);
int main(void) {
  int m = 10;
  long s = 5;
  mem_inc(&m);
  long old = swap(&s, 99);
  printf("%ld %d %u %ld %d %ld\n", add(30, 12), inc(41), mul_hi(0x80000001u, 6), shl(3, 5), m, glob());
  printf("%ld %ld %d %d %d %lu\n", old, s, with_rbx(35), many(1, 2, 3, 4, 5, 6), swapped(3, 4), (unsigned long)imm());
  unsigned eax, ebx, ecx, edx;
  __asm__ volatile("cpuid" : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx) : "a"(0), "c"(0));
  printf("cpuid ok %d\n", eax > 0);

  printf("%ld %ld %d %d %d %ld\n", twice(21), triple(14), count_down(7), is_neg(-3), is_neg(4),
         mods(1000, 2, 3, 4, 5, 6, 7, 8));
    return 0;
}
