/* Regression for inline-asm outputs invalidating a local const_init buffer. */
#include <stdio.h>

typedef int v4 __attribute__((vector_size(16)));
typedef int v1 __attribute__((vector_size(4)));

#if defined(__arm__)
#define ASM_REG_OUT "mov %0, %1"
#define ASM_MEM_OUT "str %1, %0"
#else
#define ASM_REG_OUT "mov %1, %0"
#define ASM_MEM_OUT "mov %1, %0"
#endif

/* The report's reproducer. */
__attribute__((noinline)) void report_reproducer(int k)
{
  int a[4] __attribute__((aligned(16))) = {1, 2, 3, 4};
  __asm__ volatile(ASM_REG_OUT : "=r"(a[0]) : "r"(k));
  v4 r = *(v4 *)a + *(v4 *)a;
  printf("%d %d\n", r[0], r[1]);
}

/* A memory output naming the whole const-init vector must also invalidate it. */
__attribute__((noinline)) void vector_memory_output(int k)
{
  v1 a = {1};
  __asm__ volatile(ASM_MEM_OUT : "=m"(a) : "r"(k));
  v1 r = a + a;
  printf("%d\n", r[0]);
}

/* The same write through an element of an array of const-init vectors. */
__attribute__((noinline)) void vector_array_memory_output(int k)
{
  v1 a[1] = {{1}};
  __asm__ volatile(ASM_MEM_OUT : "=m"(a[0]) : "r"(k));
  v1 r = a[0] + a[0];
  printf("%d\n", r[0]);
}

int main(void)
{
  report_reproducer(100);
  vector_memory_output(100);
  vector_array_memory_output(100);
  return 0;
}
