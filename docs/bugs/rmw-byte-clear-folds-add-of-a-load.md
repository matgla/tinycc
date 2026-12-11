# rmw_byte_clear folds an ADD whose base is a load: the byte store goes to the pointer, not to the loaded address

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of tcc_ir_opt_rmw_byte_clear) · **Reported by:** MiniMax-M4

## Summary
`ssa:rmw_byte_clear` turns `T = *P + #k; T2 = *T & 0xFFFFFF00; *T = T2` into
`STORE_INDEXED P, #0(INT8), #k` and NOPs the ADD and the AND. The scan that accepts the ADD
(`source/opt/flat/memory/rmw_byte_clear.c:437-446`) only asks that the ADD's src1 *has a vreg*; it never
asks that src1 is not an lvalue. `base_op.is_lval = 0` (line 491) then turns the fused memory read into a
plain register, so the byte store addresses `P + k` instead of `*(P) + k`: the word that should lose its low
byte keeps it, and one byte of unrelated storage is cleared. The load is dropped as well, so a `volatile`
read of the base pointer disappears with it.

The run path is not affected: `rmw_byte_clear_find_foldable_add` does test `irop_op_is_lval(add_src1)`
(line 137), which is exactly the test the single-pair path lacks.

## Reproducer
`out/a1.c`, `out/a1b.c`, `out/a1d.c` (judged "hit", `irexec` names `ssa:rmw_byte_clear`), built with
`armv8m-tcc -fno-pic -mno-sb-relative-got -O1|-O2|-Os`; hosts (clang ASan/UBSan, clang -O2, gcc -O2) and
tcc -O0 agree.

a1.c, function `v3`:
```c
__attribute__((noinline)) void v3(unsigned **pp) {
  unsigned *p = *pp + 2;
  *p &= 0xFFFFFF00u;
}
```
called with `pp = &b.p`, `b.p = buf + 8`, `buf[i] = 0x11111111 * (i+1)`, `b.pad[]` = aaaa/bbbb/cccc/dddd.

- hosts, tcc -O0: `aaaaaaaa bbbbbbbb cccccccc dddddddd` / `bbbbbb00 cccccccc`
- tcc -O1, -O2, -Os: `aaaaaaaa bbbbbb00 cccccccc dddddddd` / `bbbbbbbb cccccccc`
  (the low byte of `b.pad[2]` -- i.e. of `pp + 8` -- is cleared; `buf[10]` keeps `bbbbbbbb`)

a1b.c (base read from a global `unsigned **gp`, offset 1): hosts/-O0 `aaaaaaaa bbbbbbbb cccccccc dddddddd` /
`66666600 77777777`; -O1..-Os `aaaaaa00 bbbbbbbb cccccccc dddddddd` / `66666666 77777777`.
a1d.c (base read from `b->p`, offset 3): hosts/-O0 `aaaaaaaa bbbbbbbb cccccccc dddddddd` / `88888800 99999999`;
-O1..-Os `aaaaaaaa bbbbbbbb cccccc00 dddddddd` / `88888888 99999999`.

IR before the pass (a1.c): `T5 <-- P0***DEREF*** ADD #8`, `T2 <-- T5***DEREF*** AND #-256`,
`T5***DEREF*** <-- T2 [STORE]`. After it: `P0 <-- #0 STORE_INDEXED #8`, the ADD and the AND are NOP.
With `TCC_DISABLE_PASS=ssa:rmw_byte_clear` the IR is unchanged.

## Root cause
source/opt/flat/memory/rmw_byte_clear.c: `tcc_ir_opt_rmw_byte_clear`, the backward scan at lines 429-449 that
picks the foldable ADD: line 439 tests `irop_has_vreg(s1)` only.

**Missing condition:** the ADD's base operand must be a register value, not an lvalue (a fused memory read) --
`!irop_op_is_lval(s1)`, as `rmw_byte_clear_find_foldable_add` (line 137) already requires.

## Regression lock
none

## Likely fix
Add `|| irop_op_is_lval(s1)` to the test at line 439 (or reuse `rmw_byte_clear_find_foldable_add` for the
single-pair path, which also removes the duplicated range and offset checks). No other line changes: the
non-fold branch then leaves the ADD and rewrites only the AND/STORE.

**Fix complexity:** S
