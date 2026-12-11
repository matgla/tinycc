# A stack-passed struct or `_Complex` parameter captured by a nested function is only partly copied into its frame home

**Status:** open · **Severity:** correctness (miscompile, every level) · **Found:** 2026-12-08 (Sonnet review of `tcc_ir_avoid_spilling_stack_passed_params`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A parameter passed on the stack and captured by a nested function gets a frame slot. The prologue fills it with 8 bytes
for `double` / `long long` and 4 bytes for everything else, so a struct, `_Complex float` or `_Complex double` loses the rest.

## Reproducer
```c
#include <stdio.h>
struct S { int x, y; };
#ifndef __TINYC__ /* host equivalent: clang has no nested functions */
__attribute__((noinline)) static int h(struct S *s) { return s->x * 10 + s->y; }
#endif
__attribute__((noinline)) int f(int a, int b, int c, int d, struct S s)
{
#ifdef __TINYC__
  __attribute__((noinline)) int in(void) { return s.x * 10 + s.y; }
  int r = in();
#else
  int r = h(&s);
#endif
  return r * 1000 + s.x * 10 + s.y + a + b + c + d;
}
int main(void)
{
  struct S s = {5, 6};
  printf("%d\n", f(1, 2, 3, 4, s));
  return 0;
}
```
Judged `o0`; the other levels were run on QEMU (mps2-an505, the judge's `tcc_run`):

| program | type | hosts | tcc -O0 | tcc -O1 | tcc -O2 | tcc -Os |
|---|---|---|---|---|---|---|
| out/n5.c (above) | `struct {int x, y;}` | 56066 | 51061 | -2145876032 | -2145876032 | -2145876032 |
| out/n1.c | `_Complex float` | 577 | 517 | 517 | 517 | 517 |
| out/n2.c | `_Complex double` | 570 | 510 | 510 | 510 | - |
| out/n3.c | 16-byte struct, then `long long` | 5817 | 16857899 | 6045 | 6045 | - |

(`-` = not run.) The disassembly of `f` in n1.c at -O0 and at -O2 has the same prologue: `ldr ip, [r7, #48]` /
`str ip, [r7, #8]` copies the real part into the slot, `[r7, #52]` (the imaginary part) is never read, and the next
parameter `e` goes to `[r7, #4]`.

## Root cause
No pass; code generation. `source/backend/arch/arm/thumb/arm-thumb-frame.c`, prologue, `nested_home` branch (line 693):
it copies `is_64bit ? 8 : 4` bytes, with `is_64bit = is_double || is_llong` (line 678). Shown by the disassembly above.
`source/ir/codegen.c: tcc_ir_avoid_spilling_stack_passed_params` line 760 keeps the linear-scan slot for any `nested_home`
parameter, whatever its size (`stack_param_home`, line 199, does the same).

Missing condition: the frame home of a captured stack-passed parameter must be as large as the parameter and receive all of it.

## Regression lock
None.

## Likely fix
In the prologue copy the whole parameter, word by word, and make sure the slot has that size (not checked here how
large a slot linear scan reserves for a struct or complex). The alternative is to copy composites into a local in the
front end, as register-passed structs are.

**Fix complexity:** M
