# gen_op_vector constant fold compares unsigned 64-bit elements as signed

**Status:** open · **Severity:** correctness (miscompile, all -O levels: front-end fold) · **Found:** 2026-12-03 (review of gen_op_vector) · **Reported by:** claude-sonnet-5-5

## Summary
When both operands of a vector comparison have constant initialisers, gen_op_vector folds the result in
compiler memory with `eval_vec_const_op`. Elements are read with `read_vec_const_elem(.., is_unsigned)`, which for
8-byte elements returns the raw `int64_t` regardless of `is_unsigned`. `eval_vec_const_op` then compares with the
signed operator the caller passed (TOK_LT, TOK_GT, TOK_LE, TOK_GE), and only the TOK_U* cases compare unsigned.
The unfolded path lets gen_op pick the unsigned compare from the element type, so the two paths disagree for
`unsigned long long` elements >= 2^63. (For 32-bit and narrower elements the values are zero-extended, so the
signed compare happens to be right.)

## Reproducer
`out/a1.c` (judge verdict "o0": tcc differs from the hosts at -O0, and the fold is in the front end so every level
agrees with -O0). `out/a5.c` is the same compare with non-constant elements and agrees with the hosts ("same").
```
typedef unsigned long long u64;
typedef u64 v2u __attribute__((vector_size(16)));
typedef long long v2s __attribute__((vector_size(16)));
v2u a = {1ULL, 0x8000000000000000ULL};
v2u b = {2ULL, 1ULL};
v2s c = (v2s)(a < b);   // hosts: -1 0    tcc: -1 -1
v2s d = (v2s)(a > b);   // hosts:  0 -1   tcc:  0  0
```

## Root cause
source/frontend/gen/op/vector.c: gen_op_vector, constant-fold block (lines 622-717) with
read_vec_const_elem (case 8, line 113) and eval_vec_const_op (lines 170-177). Missing condition: for an unsigned
element type the signed comparison ops must be evaluated as unsigned (the fold must map TOK_LT/GT/LE/GE to the
unsigned compare when `is_unsigned`, as gen_op does).

## Likely fix
In eval_vec_const_op (or at its call) when `is_unsigned`, compare via `(uint64_t)` for TOK_LT, TOK_GT, TOK_LE,
TOK_GE. Add a regression test with 64-bit unsigned elements above 2^63.

**Fix complexity:** S

## Program

```c
#include <stdio.h>
typedef unsigned long long u64;
typedef u64 v2u __attribute__((vector_size(16)));
typedef long long v2s __attribute__((vector_size(16)));
__attribute__((noinline)) void t(void){
  v2u a = {1ULL, 0x8000000000000000ULL};
  v2u b = {2ULL, 1ULL};
  v2s c = (v2s)(a < b);
  v2s d = (v2s)(a > b);
  v2u e = a / b;
  v2u f = a >> b;
  printf("%lld %lld %lld %lld\n", c[0], c[1], d[0], d[1]);
  printf("%llx %llx %llx %llx\n", e[0], e[1], f[0], f[1]);
}
int main(void){ t(); return 0; }
```
