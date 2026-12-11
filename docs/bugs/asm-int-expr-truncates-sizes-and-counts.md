# `asm_int_expr` narrows every directive operand to `int`: sizes and counts above 32 bits are silently truncated

**Status:** open · **Severity:** correctness (silent misassembly of pathological operands, every level) · **Found:** 2026-12-10 (found by reading, while fixing [asm-if-condition-truncated-to-int.md](asm-if-condition-truncated-to-int.md)) · **Reported by:** qwen4-35b-a3b

## Summary
`asm_int_expr` (`source/frontend/tccasm.c`) returns `int`, but `ExprValue.v` is
`uint64_t`. The `.if` caller was fixed in place to test the whole 64-bit value;
the other callers still take the narrowed `int`, so a directive operand that
needs more than 32 bits — or whose low 32 bits are zero — is silently truncated
instead of being used or diagnosed:

- `.fill 0x100000000, 1, 0`: `repeat` becomes 0, no bytes are emitted and no
  error is given (GAS fills 2^32 bytes).
- `.skip 0x100000000` / `.space 0x100000000`: `n` becomes 0, the section does
  not advance (GAS advances it). The `.balign`/`.align` count and the `.space`
  fill byte go through the same narrowing (`n`, `v` are `int`).
- `.align 0x100000001` (ARM: p2align): `n` becomes 1, so it aligns to 2 bytes
  instead of rejecting an out-of-range exponent — the `0..30` check sees the
  truncated value.
- `.rept 0x100000000`: `repeat` becomes 0, the body is not expanded.
- `.text 0x100000000` / `.data 0x100000000` / `.bss 0x100000000`: the section
  number suffix `n` becomes 0, so the plain section name is used.
- `.incbin "f", 0x100000000[, count]`: `skip_bytes`/`count` are `long`
  (32-bit on this target), so they truncate at the assignment even if
  `asm_int_expr` returned 64 bits.
- `source/backend/arch/x86_64/x86_64-asm.c:263` has the same caller (not built
  for the ARM target).

`.org` is not affected: it evaluates with `asm_expr` itself (its `unsigned long
n` still truncates on this 32-bit target, which is a separate target-width
question).

## Reproducer
none — found by reading; no test pins the current behaviour. The operands above
are pathological (GAS itself only errors on some of them), which is why this
stays a report and not a test.

## Root cause
`asm_int_expr` returns `int` (`source/frontend/tccasm.c`); `ExprValue.v` is
`uint64_t` (`source/include/tcc.h`). Every caller that takes a size or a count
inherits the narrowing. The report
[asm-if-condition-truncated-to-int.md](asm-if-condition-truncated-to-int.md)
scoped these out as "a separate question" when it fixed `.if` in place.

## Regression lock
none

## Likely fix
Decide per directive what a too-large operand means (GAS uses the full 64-bit
value and errors only where the target cannot express it), then either evaluate
those callers with `asm_expr` and range-check the 64-bit value, or widen
`asm_int_expr` to `uint64_t` and adjust the callers (the `.incbin` counts need
64-bit types on this target too).