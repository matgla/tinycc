# x86_64: `register long v asm("r12")` (GCC's spelling, no `%`) is silently ignored: the asm operand is not put in r12

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-10 (Sonnet review of `asm_parse_regvar`) · **Reported by:** claude-opus-5-5 (program and verification)

## Summary
GCC and clang name the register of a local register variable without a prefix: `register long v asm("r12")`
(they also take `"%r12"`). x86_64-tcc only recognises the `%` form; with `asm("r12")` the variable becomes an
ordinary local, no diagnostic, and an asm statement that takes `v` as an operand gets it in any register. Code that
relies on the documented guarantee (the operand is in r12, e.g. a syscall argument in r10/r8/r9) reads garbage.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) long viapct(long a)
{
  register long v asm("%r12") = a * 3;
  long r;
  __asm__ volatile("mov %%r12, %0" : "=r"(r) : "r"(v));
  return r;
}
__attribute__((noinline)) long plain(long a)
{
  register long v asm("r12") = a * 5;
  long r;
  __asm__ volatile("mov %%r12, %0" : "=r"(r) : "r"(v));
  return r;
}
int main(void)
{
  printf("%ld %ld\n", viapct(7), plain(7));
  return 0;
}
```
(out/rv1.c)

| | output |
|---|---|
| gcc -O2, clang -O2, clang ASan/UBSan | `21 35` |
| x86_64-tcc -O0, -O1, -O2, -Os | `21 140728825239608` (second number: whatever r12 held; varies) |

Judge verdict `o0`; the other levels with `tcc_run_x86`. The `"%r12"` spelling is right at every level.

## Root cause
Pass: none (front end / x86_64 assembler).
source/backend/arch/x86_64/x86_64-asm.c:1275-1292, `asm_parse_regvar`: `if (s[0] != '%') return -1;` — a name
without `%` is refused, and its caller source/frontend/gen/init/alloc.c:905-910 then leaves the variable an ordinary
local without a word. (The ARM version, arm-thumb-asm.c:1300, takes the bare `rN` names.)
Missing condition: a register name without the `%` prefix must be accepted too (GCC strips an optional `%`/`#`).

Note: docs/bugs/asm-mem-base-clobbered-by-non-early-b-output.md's reproducer uses `register int *p asm("rbx")`;
with this bug tcc does not put `p` in rbx at all, so that report's evidence should be re-read with this in mind.

## Regression lock
none

## Likely fix
In `asm_parse_regvar`, when `s[0] != '%'`, parse `s` itself as the register name (unget the identifier and `%` the
same way); keep returning -1 for names that are not registers, and have alloc.c warn when a register variable's
name is not a known register instead of ignoring it.

**Fix complexity:** S
