# The "I"/"J"/"K"/"L" asm constraints accept any constant: no encodability check (GCC: "impossible constraint in 'asm'")

**Status:** open · **Severity:** diagnostics (accepts code GCC refuses; otherwise a misleading error) · **Found:** 2026-12-13 (while fixing asm-constraint-k-l-unknown.md) · **Reported by:** qwen4-35b

## Summary
The `I`/`J`/`K`/`L` group of `asm_compute_constraints` (arm-thumb-asm.c:1036-1048) only requires
the operand to be a constant (`(op->vt->r & (VT_VALMASK | VT_LVAL)) == VT_CONST`) and never checks
the condition each letter's own definition imposes. GCC's ARM back end refuses a constant that
does not satisfy the letter with `error: impossible constraint in 'asm'`. In tcc the constant is
substituted verbatim as `#c`, so the failure mode depends on the instruction:

- with `add`/`sub` the literal often encodes on its own, and tcc compiles code GCC refuses:
  `"add %0, %1, %2" ... "L"(5)` — −5 is not a modified immediate, GCC rejects the constraint;
  tcc emits `add.w r0, r1, #5` and runs;
- with `and`/`orr`/... the literal does not encode and the user gets the encoder's generic
  `instruction cannot be encoded: immediate out of range or invalid operand combination`
  (thumb_emit_opcode, arm-thumb-asm.c:228-229) instead of a constraint-level diagnostic.

Not a miscompile: the code tcc accepts is semantically what the asm string says; the gap is the
missing check (and the misleading error in the other case). The `n`/`i`/`s` letters sit in the
same group but are in scope only for `n`: GCC 15.2 accepts `n(-5)`/`n(5)` for `add` too, so tcc
matches there.

## Reproducer
```c
__attribute__((noinline)) int f(int a)
{
  int r;
  __asm__ volatile("add %0, %1, %2" : "=r"(r) : "r"(a), "L"(5));
  return r;
}
```
arm-none-eabi-gcc 15.2.0 -O2 -mcpu=cortex-m33 -mthumb: `error: impossible constraint in 'asm'`.
tcc -O0 / -O1 / -O2 / -Os: compiles (emits `add.w r0, r1, #5`).
The report's own out/k1.c / out/k2.c (`"K"(5)` / `"L"(5)`) are the same case — GCC refuses them
("neither ~5 nor -5 is a modified immediate"), tcc's constraint check passes; the
Likely-fix note of docs/bugs/asm-constraint-k-l-unknown.md predicted this.

GCC 15.2 probe table (constraint accepted / rejected for `"add %0, %1, %2"`):

| | accepted | rejected |
|---|---|---|
| I | 5, 255, 256, 4096 | 4095, 12345 |
| J | -4095, 5 | -4096, 4096, 5000 |
| K | -1, 0, -256 | 5, 6, 255 |
| L | -5, -255, -256 | 5, 255 |

(I = modified immediate, i.e. `th_pack_const(c) != 0`; J = −4095..4095; K = ~c a modified
immediate — GCC also accepts K(-1), whose ~c is 0, so the exact K predicate has an edge case to
match; L = −c a modified immediate.)

## Root cause
Pass: none (inline asm front end).
source/backend/arch/arm/thumb/arm-thumb-asm.c:1036-1048, the `case 'I': case 'J': case 'K':
case 'L': case 'n': case 'i': case 's':` group of asm_compute_constraints: only the VT_CONST
test, no per-letter range/encodability check. Missing condition: a constant must satisfy its
letter's definition (modified immediate for I; −4095..4095 for J; ~c a modified immediate for K;
−c a modified immediate for L) or the operand is rejected the way GCC rejects it.

## Regression lock
none

## Likely fix
In that group, after the VT_CONST test, check the constant against the letter's condition
(`th_pack_const(imm)` for I; `imm >= -4095 && imm <= 4095` for J; `th_pack_const(~imm)` for K,
matching GCC's K(-1) edge case; `th_pack_const(-imm)` for L) and tcc_error with a
constraint-level message (GCC's "impossible constraint in 'asm'" is the familiar wording). Keep
the check at constraint level, not in the encoder: `"L"(5)` substitutes `#5` and `add #5` is a
valid immediate through the ordinary positive path (the add/sub negative-immediate flip fixed
with asm-constraint-k-l-unknown.md does not change that), so only the constraint check refuses
it.

**Fix complexity:** S