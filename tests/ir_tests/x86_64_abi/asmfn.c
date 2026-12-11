/* Inline asm (AT&T) in functions compiled by one compiler and called from
 * the other's main (test_x86_64_abi.py): register/memory/immediate operands,
 * matching and specific-register constraints, clobbers of callee-saved
 * registers, numeric labels, asm goto, operand modifiers, top-level asm. */
#include <stdio.h>
#include <stdint.h>
long g_val = 40;
__attribute__((noinline)) long add(long a, long b) {
  long r;
  __asm__("mov %1, %0\n\tadd %2, %0" : "=&r"(r) : "r"(a), "r"(b));
  return r;
}
__attribute__((noinline)) int inc(int x) { __asm__("incl %0" : "+r"(x)); return x; }
__attribute__((noinline)) unsigned mul_hi(unsigned a, unsigned b) {
  unsigned lo, hi;
  __asm__("mull %3" : "=a"(lo), "=d"(hi) : "0"(a), "rm"(b));
  return hi ^ lo;
}
__attribute__((noinline)) long shl(long v, int n) { __asm__("shl %%cl, %0" : "+r"(v) : "c"(n)); return v; }
__attribute__((noinline)) void mem_inc(int *p) { __asm__ volatile("addl $3, %0" : "+m"(*p)); }
__attribute__((noinline)) long glob(void) { long v; __asm__("mov %1, %0" : "=r"(v) : "m"(g_val)); return v; }
__attribute__((noinline)) long swap(long *p, long v) { __asm__ volatile("xchg %0, %1" : "+r"(v), "+m"(*p) :: "memory"); return v; }
__attribute__((noinline)) int with_rbx(int a) {
  int out;
  __asm__("mov %1, %%ebx\n\tlea 7(%%rbx), %0" : "=r"(out) : "r"(a) : "rbx");
  return out;
}
__attribute__((noinline)) int many(int a, int b, int c, int d, int e, int f) {
  int r = 0;
  __asm__("add %1, %0\n\tadd %2, %0\n\tadd %3, %0\n\tadd %4, %0\n\tadd %5, %0\n\tadd %6, %0"
          : "+r"(r) : "r"(a), "r"(b), "r"(c), "r"(d), "r"(e), "r"(f));
  return r;
}
__attribute__((noinline)) int swapped(int a, int b) {   /* operands land in each other's registers */
  int x, y;
  __asm__("mov %2, %0\n\tmov %3, %1" : "=&r"(x), "=&r"(y) : "r"(b), "r"(a));
  return x * 10 + y;
}
__attribute__((noinline)) uint64_t imm(void) { uint64_t v; __asm__("mov %1, %0" : "=r"(v) : "i"(1234)); return v; }

__asm__(".text\n.globl twice\ntwice:\n\tlea (%rdi,%rdi), %rax\n\tret\n");
long twice(long);
__attribute__((noinline)) int count_down(int n) {
  int c = 0;
  __asm__("1:\n\tinc %1\n\tdec %0\n\tjnz 1b" : "+r"(n), "+r"(c));
  return c;
}
__attribute__((noinline)) int is_neg(int x) {
  __asm__ goto("test %0, %0\n\tjs %l1" :: "r"(x) :: neg);
  return 0;
neg:
  return 1;
}
__attribute__((noinline)) long mods(long a, long b, long c, long d, long e, long f, long g, long h) {
  /* many live values: operands reach r8-r15; %k/%b/%q forms */
  long r;
  __asm__("movq %q1, %0\n\taddl %k2, %k0\n\taddb %b3, %b0" : "=&r"(r) : "r"(a + h), "r"(b * g), "r"(c));
  return r + d + e + f;
}

/* the .S triple of the test, as top-level asm */
__asm__(".text\n.globl triple\n.type triple, @function\ntriple:\n\tleaq (%rdi,%rdi,2), %rax\n\tret\n");
