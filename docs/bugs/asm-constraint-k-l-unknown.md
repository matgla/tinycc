# ARM inline asm rejects the "K" and "L" immediate constraints as unknown

**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-09 (Sonnet review of `constraint_priority`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`asm_compute_constraints` handles `'K'` and `'L'` (arm-thumb-asm.c:1035-1038, the same arm as `I`/`J`/`n`/`i`),
but `constraint_priority` has no case for them. `asm_check_constraints` (called from tccasm.c:1805 when the asm
statement is parsed) runs every input constraint through `constraint_priority` (line 789), which stops with
`unknown constraint 'K'` / `'L'`. GCC accepts both letters (Thumb-2: `K` = a value whose one's complement is a valid
modified immediate, `L` = one whose negation is).

## Reproducer
```c
// expect: 250
#include <stdio.h>
__attribute__((noinline)) int f(int a)
{
  int r;
  __asm__ volatile("and %0, %1, %2" : "=r"(r) : "r"(a), "K"(-1));
  return r;
}
int main(void) { printf("%d\n", f(250)); return 0; }
```
(out/k3.c; out/k4.c is `"add %0, %1, %2" ... "L"(-5)`, expected 245.)

| | k3.c | k4.c |
|---|---|---|
| arm-none-eabi-gcc -O2 -mcpu=cortex-m33 -mthumb | accepted: `and.w r0, r0, #0xffffffff` | accepted: `sub.w r0, r0, #5` |
| tcc -O0 / -O1 / -O2 / -Os | `error: unknown constraint 'K'` | `error: unknown constraint 'L'` |

The error is in the front-end check, so every level fails the same way. (The pack's first programs out/k1.c,
out/k2.c used `"K"(5)` / `"L"(5)`: GCC rejects those with "impossible constraint in 'asm'", since neither ~5 nor -5
is a modified immediate; they are not valid reproducers.)

## Root cause
Pass: none (inline asm front end).
source/backend/arch/arm/thumb/arm-thumb-asm.c:703-728, `constraint_priority`: the priority-4 group (lines 712-725)
lists `M I J n i s Q m g X` but not `K` and `L`, which fall to `default: tcc_error("unknown constraint '%c'")`.
Missing condition: every constraint letter that `asm_compute_constraints` accepts has a case in `constraint_priority`.

## Regression lock
none

## Likely fix
Add `case 'K': case 'L':` to the priority-4 group in `constraint_priority`. Note that `asm_compute_constraints`
then accepts any constant for `K`/`L` (and `I`/`J`) without range checking, so k1.c/k2.c would compile where GCC
refuses them; that is a missing diagnostic, not wrong code.

**Fix complexity:** S
