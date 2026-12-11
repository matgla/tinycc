# x86_64-tcc refuses a GNU nested function that passes a captured struct by value or does long double arithmetic on a captured long double

**Status:** open · **Severity:** compile error on a valid program (rejects-valid) · **Found:** 2026-12-10 (Opus rework of the `unsupported` card section) · **Reported by:** claude-opus-5-5 (program, verification, cause)

## Summary
A captured variable of a GNU nested function reaches the x86_64 backend as a `MACH_OP_CHAIN_REL` operand (kind 7:
the parent's frame slot through the static chain). `mem_of`, `load_value` and `store_value` have a CHAIN_REL case, so
scalar captures work (out/a1.c: int, short and char captures, built with `x86_64-tcc -c` and linked with gcc, prints
gcc's `5328 / 20728`). `load_address`, the helper for every operand that is used by its address (a struct argument,
a long double pushed with `fldt`, complex parts), has no CHAIN_REL case and falls through to
`unsupported("aggregate operand", m)`. So a nested function that passes a captured struct by value, or reads a captured
long double, does not compile at any level. GCC builds both; the ARM target (armv8m-tcc) compiles them too.

## Reproducer
`out/n1.c` (struct by value) and `out/n2.c` (long double), each with `// expect:` lines (clang has no nested
functions; the stated output is gcc -O2's):
```c
#include <stdio.h>
struct S { long a, b, c; };
__attribute__((noinline)) long take(struct S v) { return v.a - v.b + v.c; }
__attribute__((noinline)) long f(long k) {
  struct S s = { k, k * 2, k * 3 };
  long g(void) { return take(s); }
  return g();
}
__attribute__((noinline)) long f2(long k) {
  long double ld = k;
  long g(void) { ld = ld * 3; return (long)ld; }
  return g();
}
int main(void) { printf("%ld %ld\n", f(3), f2(3)); return 0; }
```

| | n1.c | n2.c |
|---|---|---|
| gcc -O2 | `6` / `-10` | `9` / `-15` |
| x86_64-tcc -O0, -O1, -O2, -Os | `error: x86_64 backend: aggregate operand not implemented yet (operand kind 7, btype 4, reg -1, vreg 0xffffffff)` | the same with `btype 3` |

Judge verdicts: n1.c `error`, n2.c `error` (tcc -O0). A captured `double _Complex` (z = z * z in the nested function)
compiles.

## Root cause
Pass: none (x86_64 code generation).
- source/backend/arch/x86_64/x86_64-gen.c:3922-3958 `load_address`: cases SPILL, FRAME_ADDR, PARAM_STACK, SYMBOL, REG,
  IMM; no `MACH_OP_CHAIN_REL`, so line 3958 calls `unsupported`.
- Reached from `tcc_gen_machine_func_parameter_mop` (x86_64-gen.c:3977, the struct argument of n1.c) and `x87_push`
  (x86_64-gen.c:3291, the long double of n2.c); `x87_pop_to` (3308), `cx_load_part` (3486), `cx_store` (3510),
  `x87_cx_push` (3604) and `copy_cx16` (1497/1508) call the same helper.
- Missing condition: a CHAIN_REL case, as `mem_of` has at x86_64-gen.c:567-571
  (`emit_chain_level(tmp, chain_depth(m))`, then the offset).

## Regression lock
none

## Likely fix
In `load_address` add `case MACH_OP_CHAIN_REL: emit_chain_level(reg, chain_depth(m)); emit_lea_mem(reg, reg,
m->u.chain.offset); return;` (a captured pointer that `needs_deref` would load instead of lea, as SPILL does).

**Fix complexity:** S
