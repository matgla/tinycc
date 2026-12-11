# rmw_byte_clear removes the ADD that computes an address when only an SSA phi still reads it

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of tcc_ir_ssa_regalloc) · **Reported by:** claude-sonnet-5-5

## Summary
`ssa:rmw_byte_clear` runs inside tcc_ir_ssa_regalloc after SSA rename, while phi nodes
(`ssa->block_phis`) still exist. It turns `T8 = P0 + #8; T1 = *T8 & 0xFFFFFF00; *T8 = T1` into
`STORE_INDEXED P0, #0, #8` and NOPs the ADD, after scanning only the instruction stream for other
readers of T8. A phi operand that names T8 is not an instruction, so the ADD is deleted while the
join still reads T8: the pointer after the join is an undefined register.

## Reproducer
`out/a2.c` (and `out/a1.c`, function f), judged "hit", irexec names `ssa:rmw_byte_clear`:

```c
__attribute__((noinline)) unsigned f(unsigned *base, int c, unsigned *other) {
  unsigned *p;
  if (c) { p = base + 2; *p &= 0xFFFFFF00u; } else { p = other; }
  *p += 1;
  return *p ^ (unsigned)c;
}
```
Output (f(a,1,o) with a[2] = 0x11223344; the rest of main is in the file):
- hosts, tcc -O0: `11223300` / `a` / `abcdef00`
- tcc -O1, -O2, -Os: a2.c prints `0` then `a`, the third line (h) is missing (crash);
  a1.c prints `80200fc0` for the first line instead of `11223300`.
- `TCC_DISABLE_PASS=ssa:rmw_byte_clear`: "same" for both files.

IR after `ssa:guard_collapse` has `T7 = phi(T8, T9)` (pointer read after the join as `T7***DEREF***`);
after `ssa:rmw_byte_clear` instructions 2-4 (the ADD T8 and the AND) are NOP, and nothing defines T8.

## Root cause
source/opt/flat/memory/rmw_byte_clear.c: tcc_ir_opt_rmw_byte_clear (the `extra` scan over
`compact_instructions`, and rmw_byte_clear_vreg_used_elsewhere in the run path) decides that the
ADD's result `addr_vr` has no other reader. Called from source/ir/regalloc_entry.c:3032
(tcc_ir_ssa_regalloc), in the window where phi operands are the only reader. Missing condition:
the address temp must not be an operand of any phi in `ssa->block_phis`.

(memmove_global_fwd at line 3044 of the same window rebuilds use counts including phi operands for
exactly this reason; the rmw_byte_clear call at 3032 only re-runs DCE on stale counts.)

## Regression lock
none

## Likely fix
Run the pass before SSA construction, or skip the ADD fold (keep ADD, only shrink the AND/STORE)
when `addr_vr` is a phi operand; simplest is to pass `ssa` to the pass and refuse such a vreg.

**Fix complexity:** S

## Second site: the AND of the value temp (MiniMax-M4, 2026-12-04, review of tcc_ir_opt_rmw_byte_clear)

### Summary
`ssa:rmw_byte_clear` runs in the window where phi nodes live in `ssa->block_phis` and are not instructions.
It justifies NOPing the AND with `tcc_ir_vreg_has_single_use(ir, and_dest_vr, -1)`
(`source/opt/flat/memory/rmw_byte_clear.c:421`, and line 234 for the run path). That helper counts src1/src2
uses and refuses MAC accumulator uses (`source/opt/util/vreg_def_use.c:194-250`), but it never looks at phi
operands. A value temp that the store is not the only reader of -- because a join or a loop header also reads
it -- is taken for single-use, the AND is NOPed, and the phi reads a register nothing defines.

This is the value-temp analogue of the known
this report, which covers the
*address* temp (the ADD) and the `extra` scan; here the removed instruction is the AND and the check is
`tcc_ir_vreg_has_single_use`, so the fix at line 421 is a second place.

### Reproducer
`out/a8.c` and `out/a9.c` (judged "hit", `irexec` names `ssa:rmw_byte_clear`), built with
`armv8m-tcc -fno-pic -mno-sb-relative-got -O1|-O2|-Os`; hosts and tcc -O0 agree.

a8.c:
```c
__attribute__((noinline)) unsigned f(unsigned *p, int c) {
  unsigned v = 7u;
  if (c) {
    v = *p & 0xFFFFFF00u;
    *p = v;
  }
  return v;
}
```
with `p = buf + 3`, `buf[i] = 0x11111111 * (i+1)`:

- hosts, tcc -O0: `44444400` / `44444400` / `7`
- tcc -O1: `88888888` / `44444400` / `7`;  tcc -O2, -Os: `10005490` / `44444400` / `7`

a9.c (the same with a loop phi `for (i = 0; i < n; i++) { v = *p & 0xFFFFFF00u; *p = v; }`, `n = 2`,
`p = buf + 2`): hosts/-O0 `33333300` / `33333300`; -O1 `88888888` / `33333300`, -O2 and -Os
`10005490` / `33333300`.

IR (a8.c): after `ssa_phi` the join is `T4 <-- PHI [B0: T5, B1: T6]` with `T6` the AND's dest; before the
pass the body is `T6 <-- P0***DEREF*** AND #-256`, `P0***DEREF*** <-- T6 [STORE]`; after it the AND is NOP
and the store is `P0***DEREF*** <-- #0 [STORE]`, while `RETURNVALUE T4` still reads the phi.

### Root cause
source/opt/flat/memory/rmw_byte_clear.c: `tcc_ir_opt_rmw_byte_clear` line 421 (and
`rmw_byte_clear_match_pair` line 234), through `tcc_ir_vreg_has_single_use` in
source/opt/util/vreg_def_use.c:194-250.

**Missing condition:** the AND's result temp must not be an operand of any phi in `ssa->block_phis`, not
merely have one use in the instruction stream.

### Regression lock
none

### Likely fix
Pass the SSA state to the pass and refuse a pair whose `and_dest_vr` is a phi operand (the same change the
known address-temp report asks for, applied to the value temp), or run the pass before SSA construction.
A local alternative that needs no `ssa` argument: keep the AND when the address temp or the value temp has
any use the instruction stream does not show -- i.e. treat "single use" as "single use and the def is not
live-out", which the caller can answer.

**Fix complexity:** S
