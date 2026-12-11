# The value of an assignment to a big-endian floating member is an undefined vreg

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-09 (Sonnet review of `sso_store_reversed`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`sso_store_reversed` duplicates the converted source with `vdup()` (two stack entries, one vreg), then
`sso_reinterpret` stores the top copy into a temp slot. The store is folded into the instruction that computed the value
(the instruction's destination becomes the slot), so the vreg that the lower copy still names is never defined. The
assignment's value (`return b->f = x;`, `float r = (b->f = x);`, `b->f = b->d = x`) is garbage; the stored bytes are right.

## Reproducer
`out/sso_store_value_lost.c` (verdict "o0"):
```c
typedef struct { float f; double d; } __attribute__((scalar_storage_order("big-endian"))) BE;
__attribute__((noinline)) float st_float(BE *b, float x) { return b->f = x + 1.0f; }
__attribute__((noinline)) double st_double(BE *b, double x) { double r = (b->d = x); return r; }
```
| | output (st_float(&b, 3.5f), st_double(&b, 2.25), b.f, b.d) |
|---|---|
| clang (ASan, UBSan), clang -O2, gcc -O2 | `4.500000 2.250000 4.500000 2.250000` |
| tcc -O0, -O1, -O2, -Os | `-0.000000 -0.000000 4.500000 2.250000` |

The stored bytes are right (lines 3-4); the value of the assignment is not.
Also `out/g1.c` (`b->f = b->d = x; return b->f` and five more forms), `out/h1.c` (float and double members, from a
parameter, a sum, a global) and the `chain()` line of `out/f1.c`, all `o0`. Integer members (`b->i = x`, h1.c p6,
g1.c c5) are right.

IR of `st_float` before optimizations (-O1, `-dump-ir`; the soft-float add is a call):
```
0001: PARAM0[call_0] P1
0002: PARAM1[call_0] #1065353216
0003: CALL GlobalSym(__aeabi_fadd) --> ?131070   <- the sum goes straight into the temp slot
0004: T2 <-- ?131070
0005: T0***DEREF*** <-- T2 [STORE]
0006: RETURNVALUE T1                              <- T1 has no definition
```
Machine code at -O0: after `str r0,[r4]` the return value is `mov r0, r5`, and r5 is never written in `st_float`.

## Root cause
Pass: none (front end; wrong at -O0). Function: sso_store_reversed (source/frontend/gen/value/load.c:446-449), with
sso_reinterpret (:389-394). The IR above shows the producer retargeted to the slot; that vstore's folding of a store
into the instruction that made a fresh value is what retargets it is read from the source (inference, not traced).
Missing condition: the copy of the value kept as the assignment's result must not share a vreg with the copy that is
stored into the reinterpret slot (the producer is retargeted although the vreg is still live on the vstack).

## Regression lock
none

## Likely fix
Line 446: use `gv_dup()` (an ASSIGN into a fresh vreg) instead of `vdup()` when `is_float(type.t)`, so only the copy is
retargeted; or have sso_reinterpret keep the source vreg alive (copy it first).

**Fix complexity:** S
