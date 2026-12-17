/* docs/bugs/bit-builtin-argument-pending-compare-not-materialised.md
 * The bit builtins whose argument cast is a no-op (int -> int / unsigned int)
 * must materialise a pending VT_CMP / VT_JMP argument into its 0/1 value
 * before handing it to the libcall helper. */
#include <stdio.h>

__attribute__((noinline)) int f1(int a, int b) { return __builtin_popcount(a > b); }
__attribute__((noinline)) int f2(int a, int b) { return __builtin_ffs(a && b); }
__attribute__((noinline)) int f3(int a) { return __builtin_ffs(!a); }

/* Neighbouring shapes of the same bug: the other no-op-cast bit builtins
 * (parity, and the remaining comparison / logical operators). */
__attribute__((noinline)) int f4(int a, int b) { return __builtin_parity(a != b); }
__attribute__((noinline)) int f5(int a, int b) { return __builtin_ffs(a || b); }
__attribute__((noinline)) int f6(int a, int b) { return __builtin_popcount(a == b); }
__attribute__((noinline)) int f7(int a) { return __builtin_parity(!a); }

/* Neighbouring cases that were already correct and must keep working. */
__attribute__((noinline)) int f8(int a, int b) { return __builtin_popcount(a & b); }
__attribute__((noinline)) int f9(int a, int b) { return __builtin_ffs(a + b); }
__attribute__((noinline)) int f10(int a) { return __builtin_popcount(a); }
/* clz/ctz helper calls (the ll variants): the int -> long long cast is a real
 * conversion, so these were already correct and must stay correct. */
__attribute__((noinline)) long f11(int a, int b) { return __builtin_clzll(a || b); }
__attribute__((noinline)) long f12(int a, int b) { return __builtin_ctzll(a < b); }

int main(void) {
    printf("%d %d %d\n", f1(7, 5), f2(1, 4), f3(0));
    printf("%d %d %d\n", f4(-1, 2), f5(0, 4), f6(4, 5));
    printf("%d %d %d %d\n", f7(0), f8(6, 3), f9(1, 2), f10(7));
    printf("%ld %ld\n", f11(0, 3), f12(-1, 2));
    return 0;
}