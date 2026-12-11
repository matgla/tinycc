# ub_only_body_elide taints a STORE_INDEXED base from the stored value and empties a valid function

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (review of `dfe_undef_stores`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

A partly written struct is copied (valid: the unwritten bytes are only copied as part of a struct) and stored to a global.
The words past the written member are loads of never-written stack slots, stored with `STORE_INDEXED` through the
destination address. The taint loop takes that store's base operand for a definition of the base TEMP, so the address
becomes "uninitialised", every store through it counts as UB, and the whole body is removed.

## Reproducer

Program: `out/ub_elide_base.c` (this directory).

```c
#include <stdio.h>
#include <string.h>
union P { int a; int w[6]; };
struct T { union P p; int tag; };
struct T out[8];
__attribute__((noinline)) void f(int i, int v) { struct T a, b, c; a.p.a = v + i; a.tag = v ^ i; memcpy(&b, &a, sizeof a); c = b; out[i] = c; }
int main(void) { for (int i = 0; i < 2; i++) f(i, 70); printf("%d %d\n", out[1].p.a, out[1].tag); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan), tcc -O0, -O1 | `71 71` |
| tcc -O2, -Os | `0 0` |

The -O2 object of this program has `f` as a lone `bx lr`. The IR after the last RA-time dump still has the seven
`T13 <-- Tn STORE_INDEXED #k` stores (`T6`..`T10` loaded from never-written slots), so the body is removed after that
point, where `tcc_ir_opt_ub_only_body_elide` runs (regalloc.c:1249). Also `out/m.c` (same program) and `g3` of `out/g.c`
(loop variant).

## Root cause

Pass: ub_only_body_elide (called from regalloc.c:1249 under opt_dce; no knob of its own, so the attribution rests on the
IR shape and Sonnet's gdb run below). `source/opt/flat/dce/ub_only_body_elide.c: tcc_ir_opt_ub_only_body_elide`, the
"Forward fixpoint" loop (lines 272-302). It treats any
instruction with `has_dest` and a non-lval TEMP dest as a definition. `STORE_INDEXED` (and `STORE_POSTINC`) have the
base address in that slot. IR at entry to the pass (from `out/r/h2.c`):

    T14 <-- T23 MLA #28 + T33
    T7 <-- StackLoc[-4] [LOAD]
    T14 <-- T7 STORE_INDEXED #4      ; taints T14

The final check then finds every store's address tainted. `ir_opt_nop_body` removes the body (Sonnet's gdb run: the function
returns 1 for this input; not repeated by the verifier).

Missing condition: a store's destination operand is an address that is read, not a definition of that TEMP.

Not the same as `docs/bugs/ub-only-body-elide-one-path.md` (taint from any of several definitions): here there is one
real definition, no branch in `f`, and the tainted "definition" is not one. That report's all-definitions fix would
still count the store as a definition, which has to be excluded explicitly.

## Regression lock

None.

## Likely fix

Skip `STORE`, `STORE_INDEXED` and `STORE_POSTINC` in the taint loop. Check `tcc_ir_opt_const_return_uninit_elide` and
`tcc_ir_opt_uninit_local_ub` for the same shape (not checked).

**Fix complexity:** S
