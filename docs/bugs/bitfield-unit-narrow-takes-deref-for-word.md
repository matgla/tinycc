# bitfield_unit_narrow takes `*Tv` for `Tv`: a pointer global gets one byte stored instead of the whole word

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (card of `bfun_try_one`) · **Reported by:** claude-sonnet-5-5

## Summary

A global pointer assigned from the masked bits of what it points to is compiled as a byte (or halfword) store into the
pointer. The bytes that should come from `*p` stay those of the old `p`.

## Reproducer

```c
#include <stdio.h>
#include <stdint.h>
unsigned word = 0x11223300u;
unsigned *p = &word;
__attribute__((noinline)) void f(unsigned x) { p = (unsigned *)(uintptr_t)((*p & ~255u) | (x & 255u)); }
int main(void) { f(0x44); printf("%08x\n", (unsigned)(uintptr_t)p); return 0; }
```

clang -O0 with ASan/UBSan (silent) and tcc -O0 print `11223344`; tcc -O1, -O2 and -Os print `80000044` (the high bytes of `&word`).
With `TCC_DISABLE_PASS=bitfield_unit_narrow` -O2 prints `11223344`.
`TCC_IR_EXEC=200`: `f: after ZZ2_shl32: input 0: memory differs at event 0`.

The same happens with the mask `0xffff00ff` and `<< 8` (prints `80004400`, expected `11224400`), with `0x00ffffff` and `<< 24`
(`44000000`, expected `44223344`), and when the pointer is a `volatile` member (`struct { unsigned * volatile p; } s;`).

```
before:
0000: T0 <-- GlobalSym(p)***DEREF*** [ASSIGN]
0001: T1 <-- T0***DEREF*** AND #-256
0002: T2 <-- P0 AND #255
0003: T3 <-- T1 OR T2
0004: GlobalSym(p)***DEREF*** <-- T3 [STORE]
after:
0000: T0 <-- GlobalSym(p)***DEREF*** [ASSIGN]
0001: GlobalSym(p)***DEREF*** <-- P0 [STORE]
```

## Root cause

`source/opt/flat/memory/bitfield_unit_narrow.c`, `bfun_try_one`: the clear is found by `tcc_ir_op_src1_vreg(ir, q) == tv`
(also `bfun_reads`). The vreg of `Tv***DEREF***` is `tv`, and `is_lval` is not tested, so an AND of the pointee is taken for
an AND of the loaded word. `bfun_match_op_imm` and the OR's operands do not test `is_lval` either.

Missing condition: every matched read of `Tv`, and of each temp in the chain, uses the value, not what it points to.

## Regression lock

None.

## Likely fix

Refuse an lval source operand on the clear, on both halves of an extraction, on the positioning shift and on the OR. Not
verified. Only the clear was shown to give wrong code.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: Add is_lval refusals to the matched reads in bfun_try_one and bfun_match_op_imm (opt/flat/memory/bitfield_unit_narrow.c).)
