# decode_strd_ldrd_imm decodes STREXB/STREXH/STLEX* as STRD and records a bogus "Rt holds [Rn+imm]" cache entry

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-09 (Sonnet review of `decode_strd_ldrd_imm`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`decode_strd_ldrd_imm` tests only `(hi & 0xFE40) == 0xE840`. That also matches the
exclusive stores with P=0, W=0: STREXB (0xE8C0), STREXH, STLEXB/H, STLEX. For those the
low halfword is `Rt 1111 0100 Rd` (or `1100`, `1101`): the decoder reads it as imm8 and
`ot()` (arm-thumb-emit.c:392-393) records `Rt holds [Rn + imm8*4]` as a cache entry. Rt (the stored value, e.g. the
user's `k` of an exchange) was never stored there, so a later compiler-emitted
`ldr Rt,[Rn,#imm8*4]` is elided and Rt keeps the old value.

## Reproducer
`out/strexb_record.c` (inline atomics, -O1/-O2/-Os; the `ldr r1,[r0,#268]` disappears):
```c
#pragma comment(option, "-minline-atomics")   // under #ifdef __TINYC__
__attribute__((noinline)) unsigned h(unsigned a, unsigned b) { return a * 7u + b; }
__attribute__((noinline)) unsigned f(unsigned char *p, unsigned char k)
{
  (void)__atomic_exchange_n(p, k, __ATOMIC_RELAXED);
  unsigned w = ((unsigned *)p)[67];
  return h(1u, w);
}
```
buf[67]=123456, k=3 (full program: `out/strexb_record.c`).

| build | output |
|---|---|
| hosts (gcc, clang) | `123463` |
| tcc -O0 | `123463` |
| tcc -O1, -O2, -Os | `10` (r1 still holds k) |

Code at -O1: `strexb r3, r1, [r0]` (opcode e8c0 1f43 -> imm8 0x43 -> 268), then `movs r0,#1; bl h` with no load.
At -O0 the same function keeps `add.w r1, r0, #268; ldr r4, [r1, #0]` (the base differs, so no cache match).

## Root cause
arm-thumb-gen.c: `decode_strd_ldrd_imm`, line 3196: the mask does not require P|W (bits 8 and 5)
to be non-zero, so the P=0,W=0 exclusive/table-branch group (STREX 0xE840, STREXB/H 0xE8C0, LDREX*,
TBB/TBH) is taken for LDRD/STRD. The caller in `ot()` (arm-thumb-emit.c:348 uses the same 0xFE40 mask to enter the LDRD/STRD block; line 375
calls the decoder) then records the entries at lines 392-393 (Rt at imm, and the "Rt2" field, here 0xF, at imm+4).
Shown by disassembly; no pass is involved (Pass: none, Thumb emitter peephole cache).
(The Rd status register is not invalidated either, but the exclusive store also drops all entries of other bases.)

## Regression lock
none

## Likely fix
Line 3196: after the mask test, `if (!(hi & 0x0120)) return 0;` (P=0 and W=0 is not LDRD/STRD).
The caller's else branch (arm-thumb-emit.c:396) then resets the STR/LDR cache, which is the safe path for an
exclusive store. Better also tighten the caller's own mask at arm-thumb-emit.c:348 the same way, so the exclusive
group falls through to the generic GPR-clobber handling (Rd, the status register, is a written GPR that the
LDRD/STRD block never invalidates in the mov-equivalence / immediate caches).
Missing condition: the opcode has P=1 or W=1 (bit 8 or bit 5 of the high halfword), otherwise it is not LDRD/STRD.

**Fix complexity:** S
