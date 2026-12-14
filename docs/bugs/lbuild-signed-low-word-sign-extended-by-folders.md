# lbuild ORs a signed 32-bit low word into a 64-bit value; known_bits (and ssa:fold) sign-extend it

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `lbuild`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

`lbuild` rebuilds a signed long long as `(high << 32) OR low` with `low` a 32-bit signed temp. Every folder that
propagates a constant into that OR extends `low` by its sign, so a low word with bit 31 set corrupts the high word.
Related to `sccp-64bit-op-sign-extends-word-operand.md`, which names only `ssa:sccp` and asks for a fix inside sccp. Here
`known_bits` folds first, and with it off `ssa:fold`, then `ssa:guard_collapse` do the same, so a fix in sccp alone
does not fix this program.

## Reproducer

`out/i.c`:

```c
#include <stdio.h>
static inline long long pi(long long a){ long long o = a++; return o ^ (a << 1); }
__attribute__((noinline)) long long k3(void){ return pi(0x80000000LL); }
int main(void){ printf("%llx\n", (unsigned long long)k3()); return 0; }
```

| level | output |
|-------|--------|
| hosts, tcc -O0 | 180000002 |
| -O1, -O2, -Os | 80000002 |
| -O1 `TCC_DISABLE_PASS=ssa:sccp` | 80000002 |
| -O1 `TCC_DISABLE_PASS=ssa:sccp,known_bits` | 80000002 |
| -O1, -O2 `TCC_DISABLE_PASS=ssa:sccp,known_bits,ssa:fold` | 80000002 |

`TCC_IR_EXEC=200` names `known_bits` (the default and with sccp off), `ssa:fold` with known_bits also off, and
`ssa:guard_collapse` with `ssa:fold` also off. Pack `out/e.c` is another hit of this kind (judge: `known_bits`).

## Root cause

Pass: none single (`known_bits`, `ssa:fold`, `ssa:guard_collapse`, `ssa:sccp` all fold the IR shape).
`source/frontend/gen/value/longlong.c:lbuild`, line 320: `result = high_shifted OR low`, where `low` is a 32-bit
operand typed signed `int` when the long long is signed (`lexpand` gives `VT_INT | u`). The backend zero-extends it;
the folders extend it by its signedness.

- `source/opt/flat/scalar/known_bits.c`: `kb_operand_const_u64` (line 465) sign-extends the temp through
  `kb_apply_const_width`; `kb_const_compute` uses it unchanged in a 64-bit OR (`ZEXT` alone masks to source width).
  Dump with sccp off: `T5 <-- T6 OR T4` becomes `T5 <-- #-2147483648`.
- With known_bits also off: `ssa:tmp_block_const` makes `T1 <-- T2 OR #-2147483648` (a 32-bit constant in a
  64-bit OR) and `ssa:fold` folds it to `#-2147483648`; with `ssa:fold` off too, `ssa:guard_collapse` folds it the
  same way. That each folder sign-extends the constant operand is read from the dumps, not from their source.

Missing condition: the low word `lbuild` combines must be zero-extended to 64 bits in the IR itself, not only by
the backend.

## Regression lock

none

## Likely fix

In `lbuild`, emit `ZEXT low` into a 64-bit temp and OR that (the high-is-zero branch already uses ZEXT for this
reason). Check that the folders keep the ZEXT's source width after constant propagation, and that code size does
not grow.

**Fix complexity:** S
