# Inline asm `"Q"` input passes a register instead of `[rN]` (link error "undefined symbol r0"), and `"o"` is an unknown constraint

**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-07 (Sonnet review of `asm_instr`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
Both are GCC memory constraints for Arm: `Q` (memory addressed by a single base register) and `o` (offsettable
memory). tcc's frontend keeps an input operand as memory only when its constraint string contains `m`; a `Q` input
is loaded into a register (`gv`), so `%1` prints `r0` and `ldr r0, r0` assembles as a PC-relative load of a
label `r0`, which the link cannot resolve. The backend lists `Q` but not `o`, so `o` is refused at once.

## Reproducer
```c
int f(int *p) { int v; __asm__("ldr %0, %1" : "=r"(v) : "Q"(*p)); return v; }
int g(int *p) { int v; __asm__("ldr %0, %1" : "=r"(v) : "o"(*p)); return v; }
```
| | result |
|---|---|
| arm-none-eabi-gcc -mcpu=cortex-m33 -mthumb -c | accepted (`ldr r3, [r3]`) |
| tcc -O0, -O1 | `g`: `error: unknown constraint 'o'`. `f` alone compiles to `ldr r0, [r0]` (the load of `*p`) then `ldr.w r0, [pc]` with `R_ARM_THM_PC12 r0` and `U r0` in the symbol table: the link fails with an undefined symbol `r0` (the judge's "error" for q4.c) |

With `"m"` the same asm is right (`ldr r0, [r0]`). Original programs: `tccasm__asm_instr/out/q4.c` (`"Q"`) and
`tccasm__asm_instr/out/m1.c` (`"o"`).

## Root cause
Pass: none (frontend + Thumb inline asm).
- source/frontend/tccasm.c:1954-1961: an input lvalue is loaded (`gv(RC_INT)`) unless
  `strchr(op->constraint, 'm')`; `Q`, `o` (and `V`) are not tested. The later marking at tccasm.c:2200
  (`strpbrk(cstr, "mQoV")`) already treats all four as memory.
- source/backend/arch/arm/thumb/arm-thumb-asm.c:1049-1061 (`asm_compute_constraints`): `case 'Q'` and `'m'` share
  code, but the memory-operand register path is taken for `j < nb_outputs || c == 'm'` only.
- arm-thumb-asm.c:700-727 (`constraint_priority`): no `case 'o'`, so line 727 `tcc_error("unknown constraint '%c'")`;
  `asm_compute_constraints` has no `'o'` either.
Missing case: `Q` and `o` as memory constraints in the frontend and `o` in the backend.

## Regression lock
none

## Likely fix
Test for any memory constraint letter (`strpbrk(op->constraint, "mQoV")`) at tccasm.c:1959, add `'o'` (and `'V'`)
next to `'Q'`/`'m'` in `constraint_priority` and `asm_compute_constraints`, and use the memory test instead of
`c == 'm'` at arm-thumb-asm.c:1061. `Q` must print `[rN]` with no offset; `o`/`m` may print `[rN, #off]`.

**Fix complexity:** S
