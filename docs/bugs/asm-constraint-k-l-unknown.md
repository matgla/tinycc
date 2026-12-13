# ARM inline asm rejects the "K" and "L" immediate constraints as unknown

**Status:** ready to verify · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-09 (Sonnet review of `constraint_priority`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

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

## Fix (ready to verify)

- Problem: `constraint_priority` (arm-thumb-asm.c) had no case for `'K'`/`'L'`, so every inline-asm
  statement using them died at parse time with `unknown constraint 'K'`/`'L'` at every -O level, although
  `asm_compute_constraints` handles both. The report's k4.c reproducer then exposed a second defect: the
  Thumb-2 immediate encoder rejects a negative immediate for `add`/`sub` ("instruction cannot be
  encoded: immediate out of range or invalid operand combination"), while GAS assembles
  `add r0, r1, #-5` as `sub.w r0, r1, #5` — the `L` constraint exists precisely to hand such negated
  immediates to `add`/`sub`, so the reproducer could not pass without it.
- Change: added `case 'K': case 'L':` to the priority-4 group of `constraint_priority`. Added
  `thumb_addsub_imm_opcode` / `thumb_addsub_wide_imm_opcode` (arm-thumb-asm.c): try the direct
  encoding first; if it fails and the immediate is negative, retry the complementary opcode
  (`add`↔`sub`) with the negated value — matching GAS, including the direct-encoding-wins case
  (`add #-1` stays `add.w #0xffffffff`, `add #-12345` stays rejected). Wired into the immediate
  paths of `add`/`adds`/`addw` and `sub`/`subs`/`subw`, SP variants included.
- Test: tests/ir_tests/1008_asm_constraint_k_l_unknown.c (the report's k3.c/k4.c reproducers,
  unchanged). On the unfixed compiler `python3 bench/basecheck.py` reports `base: ERROR` — a compile
  failure — at all four levels; this tree passes at -O0/-O1/-O2/-Os. (basecheck's closing line "the
  base passes this test" is the harness's classification quirk for bugs that reject valid code; the
  `base: ERROR` lines are the demonstration.)
- Code size: finish.py: -O1 7291260 → 7291260 (+0, +0.000%), -O2 6215960 → 6215960 (+0, +0.000%),
  -Os 6055194 → 6055194 (+0, +0.000%); no function grew. The three "new" functions are the new test
  file's own (f_and_k, f_add_l, main).
- Not covered: (1) GAS flips negative immediates for `cmp`↔`cmn` and `mov`↔`mvn` too, and tcc still
  rejects those four forms — new report docs/bugs/asm-neg-imm-cmp-mov-complement-rejected.md.
  (2) The `K`/`L` (and `I`/`J`) constraints still accept any constant without a range check, so
  `"K"(5)`/`"L"(5)` compile where GCC refuses them with "impossible constraint in 'asm'" — new report
  docs/bugs/asm-k-l-i-j-constant-range-unchecked.md (predicted by this report's Likely-fix note).
