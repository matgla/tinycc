# setif_paired_fuse removes a zero test that a switch case or `goto *p` enters

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `setif_paired_fuse`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`CMP a,b; t <- SETIF; TEST_ZERO t; JUMPIF` becomes `CMP; JUMPIF` although control can enter at the TEST_ZERO from
elsewhere. That path has no `a,b` flags: the branch reads whatever flags it arrived with, and `t` is never tested.
Two such entries are not seen: a switch table entry (plain `case` fall-through) and a label whose address is taken.

## Reproducer
Switch fall-through (`out/sw.c`), -O1, -O2, -Os:
```c
#include <stdio.h>
__attribute__((noinline)) int f(int a, int b, int sel, int init)
{
  int r = 0;
  signed char t = init;
  switch (sel) {
  case 0:
    t = a < b;
  case 1:
    if (t) r += 1; else r += 2;
    break;
  case 2: r = 5; break;
  case 3: r = 6; break;
  case 4: r = 7; break;
  }
  t = a == b;
  if (t) r += 10; else r += 20;
  return r;
}
int main(void)
{
  for (int i = 0; i < 40; i++) {
    int x = f(i & 1, (i >> 1) & 1, (i >> 2) % 5, i & 1);
    printf("%d %d\n", i, x);
  }
  return 0;
}
```
Rows that differ (hosts and tcc -O0 -> tcc -O1/-O2/-Os): `4: 12 -> 11`, `6: 22 -> 21`, `24: 12 -> 11`, `26: 22 -> 21`.
The judge's irexec names `setif_fuse`.

IR after the first `setif_fuse` (`SWTAB 0 targets=[8,10,16,18,20]`; 10 was the TEST_ZERO):
```
0008: CMP P0,P1
0009: NOP
0010: NOP
0011: JMP to 14  if ">=S"
```

Computed goto (`out/g_sc.c`), -O1, -O2, -Os:
```c
#include <stdio.h>
__attribute__((noinline)) int f(int a, int b, int sel, int init)
{
  int r = 0;
  signed char t = init;
  void *p = sel ? &&test : &&def;
  goto *p;
def:
  t = a < b;
test:
  if (t) r += 1; else r += 2;
  t = a == b;
  if (t) r += 10; else r += 20;
  return r;
}
int main(void)
{
  for (int i = 0; i < 16; i++) {
    int x = f(i & 1, (i >> 1) & 1, (i >> 2) & 1, i >> 3);
    printf("%d %d\n", i, x);
  }
  return 0;
}
```
Rows 12..15: expected `11 21 21 11`, tcc -O1/-O2/-Os `12 22 22 12`. (With `int t`, -O0 is also wrong, which is the
separate open report codegen-drops-reload-at-address-taken-label.md.)

`TCC_DISABLE_PASS=setif_fuse,ra:setif_fuse` removes the difference in both programs. For sw.c `setif_fuse` alone is
enough; g_sc.c needs both (`ra:setif_fuse` runs the same `tcc_ir_opt_setif_branch_fuse`, branch.c:1205, after
register allocation). `gen:setif_branch_fuse` alone does not help (verified 2026-12-07).

## Root cause
Pass `setif_fuse`, `source/opt/flat/scalar/branch.c`: `paired_prev` (lines 723, 730), used by `setif_paired_fuse`
(lines 811, 819) and `paired_zero_test` (line 751), trusts `is_jump_target`. At the first `setif_fuse` run the flag
comes from JUMP backpatching and asm goto (`ir/gen/jump.c`, `ir/gen/asm.c`); switch table targets are marked only when
`tcc_ir_opt_compact_nops` re-derives flags, which in the dump happens after this pass. Label-address targets are not
marked by that either.

Where the flag comes from at the first run is inferred from the code and the dump order, not traced.

Missing condition: no entry of any kind (jump, switch table, `&&label`) lands after the SETIF up to and including the
JUMPIF.

## Regression lock
None.

## Likely fix
In `setif_paired_fuse`, build the target set from JUMP/JUMPIF, every switch table (targets and default) and every
address-taken label (or give up when the function has an IJMP), and use it in `paired_prev`. Check `setif_window_fuse`
and the `setif_branch_fuse` generator for the same assumption (not tested here).

**Fix complexity:** M
