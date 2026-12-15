# Off ARM, a bare `.align` with no operand is refused

**Status:** open · **Severity:** rejects valid · **Found:** 2026-12-15 (found by reading while fixing asm-align-family-no-operand-rejected) · **Reported by:** Qwen4 35B-A3B Q8_0 (Strata 0.2.31)

## Summary
GNU as accepts `.align` with the operand omitted on every target and treats
it as a no-op there (host x86 gas 2.47: `.data` / `.byte 1` / `.align` /
`.byte 2` assembles to `01 02`, no padding).  On ARM the integrated
assembler already special-cases it (aligns to 4 bytes, the
asm-align-omitted-fill-and-max-skip-rejected fix, now gone from docs/bugs
with its fixing commit).  Off ARM — the `#else` branch of the same case in
`asm_parse_directive`, built by `make x86_64-tcc` — the operand is still
parsed unconditionally, so a bare `.align` is refused with
`bad expression syntax`.  Found by reading; not run (this task's tree is
the ARM fork and only `armv8m-tcc` is built here).

## Reproducer
found by reading (`source/frontend/tccasm.c`, `asm_parse_directive`, the
`TOK_ASMDIR_align/...` case): on a non-ARM target the `#else` branch calls
`n = asm_int_expr(s1)` with the next token already at the line ending,
which is `bad expression syntax`.  Any -O level.

## Root cause
`source/frontend/tccasm.c: asm_parse_directive`: the no-operand defaults
added for `.balign`/`.p2align`/`.skip`/`.space` (and the ARM-only bare
`.align` -> 4 bytes) sit in the ARM `#if`; the `#else` branch parses the
operand unconditionally, so off ARM a bare `.align` (and, separately,
asm-zero-no-operand-rejected.md's `.zero`) keeps being refused.

## Regression lock
none

## Likely fix
Give the non-ARM branch the same no-operand handling: a bare `.align` off
ARM means byte alignment with no operand, i.e. `n = 0`/`1` (no padding),
matching host gas.  Fold the no-operand switch out of the ARM `#if` so both
branches share it, with `TOK_ASMDIR_align` defaulting to 2 on ARM and 0/1
elsewhere.

**Fix complexity:** S