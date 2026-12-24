#include <stdio.h>

/* Report reproducer 1: add with forward .set and original clobber list */
__attribute__((noinline)) static int fwd_set_add(int a)
{
  int r;
#ifdef __arm__
  __asm__ volatile("add %0, %1, #FWD_K\n\t"
                   ".set FWD_K, 5"
                   : "=&r"(r)
                   : "r"(a)
                   : "r2", "r3", "cc");
#else
  r = a + 5;
#endif
  return r;
}

/* Report reproducer 2: ldr with forward .set offset */
static int tab[4] = {11, 22, 33, 44};

__attribute__((noinline)) static int fwd_set_ldr(int *p)
{
  int r;
#ifdef __arm__
  __asm__ volatile("ldr %0, [%1, #FWD_O]\n\t"
                   ".set FWD_O, 8"
                   : "=r"(r)
                   : "r"(p)
                   : "memory");
#else
  r = p[2];
#endif
  return r;
}

__attribute__((noinline)) static int fwd_set_alu_forms(int a)
{
  int s, m, c;
#ifdef __arm__
  __asm__ volatile("sub %0, %1, #FWD_SUB\n\t"
                   ".set FWD_SUB, 4"
                   : "=r"(s)
                   : "r"(a)
                   : "cc");
  __asm__ volatile("mov %0, #FWD_MOV\n\t"
                   ".set FWD_MOV, 7"
                   : "=r"(m));
  __asm__ volatile("cmp %1, #FWD_CMP\n\t"
                   "ite eq\n\t"
                   "moveq %0, #1\n\t"
                   "movne %0, #0\n\t"
                   ".set FWD_CMP, 20"
                   : "=&r"(c)
                   : "r"(a)
                   : "cc");
#else
  s = a - 4;
  m = 7;
  c = (a == 20) ? 1 : 0;
#endif
  return s * 100 + m * 10 + c;
}

__attribute__((noinline)) static int fwd_set_mem_forms(int *p)
{
  int v = 99;
  int r0, r1;
#ifdef __arm__
  int *q = p;
  __asm__ volatile("str %1, [%0, #FWD_STR]\n\t"
                   ".set FWD_STR, 12"
                   :
                   : "r"(p), "r"(v)
                   : "memory");
  __asm__ volatile("ldr %0, [%1], #FWD_POST\n\t"
                   ".set FWD_POST, 4"
                   : "=&r"(r0), "+r"(q)
                   :
                   : "memory");
  __asm__ volatile("ldr %0, [%1, #FWD_NEXT]\n\t"
                   ".set FWD_NEXT, 8"
                   : "=r"(r1)
                   : "r"(q)
                   : "memory");
#else
  p[3] = v;
  r0 = p[0];
  r1 = p[3];
#endif
  return r0 + r1;
}

__attribute__((noinline)) static int fwd_set_adr_alias(void)
{
  int a, b;
#ifdef __arm__
  __asm__ volatile("add %0, pc, #FWD_PC0\n\t"
                   "add %1, pc, #FWD_PC1\n\t"
                   ".set FWD_PC0, 4\n\t"
                   ".set FWD_PC1, 12"
                   : "=&r"(a), "=&r"(b));
  return b - a;
#else
  return 12;
#endif
}

int main(void)
{
  printf("%d %d\n", fwd_set_add(10), fwd_set_ldr(tab));
  printf("%d %d %d\n", fwd_set_alu_forms(20), fwd_set_mem_forms(tab), fwd_set_adr_alias());
  return 0;
}
