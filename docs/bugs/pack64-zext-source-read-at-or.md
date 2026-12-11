# tcc_ir_opt_pack64 reads the ZEXTs' source operands at the OR, after they changed

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of `tcc_ir_opt_pack64`) · **Reported by:** MiniMax-M4

## Summary

`tcc_ir_opt_pack64` folds `T <- (ZEXT a) SHL #32 OR (ZEXT b)` into `T <- PACK64 b a` and NOPs the two
ZEXTs and the SHL.  The new `PACK64` takes its operands from the **ZEXTs' sources** (`pack64.c:80-81`), so
the read of `a` and of `b` moves from the ZEXT's position to the OR's position.  Nothing checks that the
source operands still hold the same value at the OR.  When the source is a mutable operand (a VAR vreg, or
any operand written through its address) and something writes it between the ZEXT and the OR, the packed
half is the new value instead of the one the ZEXT widened.  Both halves are affected: the low half through
`src1` (`pack64.c:87`) and the high half through `src2` (`pack64.c:88`).

The sister pass `tcc_ir_opt_pack64_implicit` is not affected: it takes the OR's own operands, so it moves no
read.

## Reproducer

`out/p10_call.c` (low half) — plain C, no GNU extensions:

```c
#include <stdio.h>
#include <stdint.h>

__attribute__((noinline)) uint32_t setit(uint32_t *p, uint32_t v)
{
  *p = v;
  return 0;
}

__attribute__((noinline)) uint64_t f(uint32_t hi, uint32_t lo, uint32_t c)
{
  uint32_t t;
  return (uint64_t)(t = lo) | ((uint64_t)(hi + setit(&t, c)) << 32);
}

int main(void)
{
  printf("%llx\n", (unsigned long long)f(0xdeadbeefu, 0x12345678u, 0x5u));
  printf("%llx\n", (unsigned long long)f(0x1u, 0x2u, 0x3u));
  return 0;
}
```

Output (clang ASan+UBSan, clang -O2, gcc -O2 and `armv8m-tcc -O0` all agree):

```
deadbeef12345678
100000002
```

`armv8m-tcc -O1`, `-O2` and `-Os`:

```
deadbeef00000005
100000003
```

The IR the pass is given (`-O1`, before the pack64 group) and what it produces:

```
0000: V0 <-- P1 [LOAD]        ; t = lo
0001: T0 <-- V0               ; ZEXT  (zl_def) -- src_lo = V0
0002: T1 <-- &V0
0003: PARAM0[call_0] T1
0004: PARAM1[call_0] P2
0005: CALL setit --> T2       ; *(&t) = c
0006: T3 <-- P0 ADD T2
0007: T4 <-- T3               ; ZEXT  (zh_def)
0008: T5 <-- T4 SHL #32       ; shl_def
0009: T6 <-- T0 OR T5         ; i
```

becomes

```
0001: NOP
0007: NOP
0008: NOP
0009: T6 <-- V0 PACK64 T3     ; V0 read here, after the call wrote it
```

`out/p11_hi.c` is the same defect on the high half (`swap == 0`): it prints `512345678` / `300000002` at
`-O1`, `-O2` and `-Os` instead of `deadbeef12345678` / `100000002`.  `out/p09_stmtexpr.c` is the low-half
variant with a statement expression instead of a helper call; it prints `deadbeef00000005` /
`100000003`.  With `TCC_DISABLE_PASS=pack64` the IR keeps the ZEXT and the fold does not happen; with
`TCC_DISABLE_PASS=pack64_implicit` the bad `PACK64` is still produced, so the fault is in
`tcc_ir_opt_pack64`.

## Root cause

`source/opt/flat/fusion/pack64.c`, `tcc_ir_opt_pack64`, lines 80-88.  The pass checks the three rewritten
temps (`shl_vr`, `zl_vr`, `shl_input_vr`: TEMP type, one use, one definition) but checks nothing at all
about the two operands it moves into the new instruction.  `tcc_ir_opt_pack64_from_stack_stores` has exactly
this scan for its own halves (`pack64.c:214-247`, "A vreg half must not be redefined between its STORE and
the LOAD"), and `tcc_ir_opt_pack64` has no counterpart.

**Missing condition:** the operand each ZEXT read must still hold, at the OR, the value it held when that
ZEXT ran — no definition of it and no write through its address on any path from the ZEXT to the OR.

## Regression lock

None.

## Likely fix

In `tcc_ir_opt_pack64`, after `pack64.c:80-81`, refuse the fold unless both moved operands are stable:

* accept an immediate operand as it is;
* for an operand with a vreg, require the ZEXT's index and the OR's index to be in one straight-line region
  (no `is_jump_target` on either, no `JUMP`/`JUMPIF`/`IJUMP`/`SWITCH_TABLE` between them, no call or
  inline asm between them unless it provably cannot write the operand), and scan
  `[zl_def + 1, i)` / `[zh_def + 1, i)` for any instruction whose destination defines that vreg or that
  stores through its address — the loop already written at `pack64.c:214-247` is the model.

A cheaper sufficient restriction: only fold when both source operands are immediates or single-definition
TEMP vregs whose definition precedes the ZEXT and is not rewritten in between.

**Fix complexity:** S
