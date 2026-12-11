# x86_64 inline asm rejects the `Q` constraint: "unknown constraint 'Q'"

**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-11 (Sonnet review of `constraint_priority`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
x86_64-tcc stops with `error: unknown constraint 'Q'` on a GNU C asm operand constrained `Q` (one of a, b, c, d:
the registers with an addressable high byte), which gcc and clang accept on x86. Every level, -O0 included.
Target: x86_64.

## Reproducer
out/q3.c:
```c
#include <stdio.h>
__attribute__((noinline)) int f(int a){ int r; __asm__("movl %1, %0\n\taddl $1, %0" : "=r"(r) : "Q"(a)); return r; }
int main(void){ printf("%d\n", f(41)); return 0; }
```
| build | result |
|---|---|
| hosts (gcc, clang) | `42` |
| x86_64-tcc -O0 / -O1 / -O2 / -Os | `q3.c:2: error: unknown constraint 'Q'` |

Judge verdict `error` for q3.c and for out/q1.c (`"=Q"(r) : "Q"(a)`, same message).

## Root cause
Pass: none (x86_64 inline asm backend).
source/backend/arch/x86_64/x86_64-asm.c:1257: `constraint_priority` has no `case 'Q'` and reaches the default
`tcc_error`; `asm_compute_constraints` (1326; the `case 'q'` at 1459 allocates registers 0-3, i.e. eax, ecx, edx,
ebx) has no `case 'Q'` either.

Missing condition: every GCC x86 register-class constraint letter, here `Q`, has a case in both switches.

## Regression lock
none

## Likely fix
Add `case 'Q':` next to `case 'q':` in `constraint_priority` (priority 2) and in `asm_compute_constraints`: tcc's
`q` already allocates only a, b, c, d, which is exactly `Q` (gcc's `q` in 64-bit mode means any integer register).

**Fix complexity:** S

## Second way


**Status:** open · **Severity:** rejects-valid · **Found:** 2026-12-11 (Sonnet review of `subst_asm_operand`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
GCC's x86 constraint `Q` (one of a, b, c, d: the registers with a `%h` high-byte form) is refused by x86_64-tcc with
"unknown constraint 'Q'". It is the constraint `%h` operands need (the `h` modifier is already supported by
`subst_asm_operand`).

## Reproducer
`out/g2.c` (also out/a4.c):
```c
// expect: 300
#include <stdio.h>
__attribute__((noinline)) int h(int a, int b){
 int r; __asm__("movl %1, %0\n\taddb %h2, %h0":"=&Q"(r):"Q"(a),"Q"(b)); return r;}
int main(void){ printf("%x\n", h(0x100, 0x200)); return 0;}
```

| compiler | output |
|---|---|
| gcc -O2, clang -O2 | `300` |
| x86_64-tcc -O0, -O1, -O2 | `error: unknown constraint 'Q'` |

## Root cause
Pass: none (inline-asm constraints).
`source/backend/arch/x86_64/x86_64-asm.c`: `constraint_priority` (lines 1199-1262) knows `q` but not `Q`, and
falls to `tcc_error("unknown constraint '%c'")` at line 1257; the register choice (line 1459, `case 'q':`, registers
0-3) has no `Q` case either.

Missing condition: `Q` must be accepted and restricted to registers 0-3 (eax, ecx, edx, ebx), as tcc's `q` already
is (line 1459).

## Regression lock
None.

## Likely fix
Add `case 'Q':` next to `case 'q':` in `constraint_priority` (line 1225) and in the register selection (line 1459);
the `q` code already limits the choice to the four registers with a high byte.

**Fix complexity:** S
