# byte_store_merge merges constant byte stores across a label that only `goto *p` reaches

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `tcc_ir_opt_compact_nops`) · **Reported by:** MiniMax-M4

## Summary

`tcc_ir_opt_byte_store_merge` groups adjacent constant byte stores of one word into a single wide store.  It refuses a store that
carries `is_jump_target` (line 407), a NOP that carries it breaks the group (line 374) and the region gate stops at one (line 767).
A label whose address is taken (`&&L`, reached by `goto *p`) is not flagged: `tcc_ir_opt_compact_nops` re-derives `is_jump_target`
from JUMP, JUMPIF and switch tables only (`source/opt/flat/dce/compact_nops.c` lines 182-205) and re-marks asm-goto targets alone
(line 209).  The stores behind the label are folded into a store in front of it and NOP'd; the computed-goto path, which enters at the
label, then writes nothing.  Wrong code at -O1, -O2 and -Os.  Not in the list of open reports: the other label-address reports name
other passes (`sl_forward`, `known_bits`, `global_deref_cse`, `ra:load_postinc`, `ra:reload_elim`, `jumpif_invert`, `select`, `licm`,
`entry_store`, `pack64` ...).

## Reproducer

Program: ~/.cache/tinycc-review/m4c/compact_nops__tcc_ir_opt_compact_nops/out/b7_bsm1.c
(also `out/b7_bsm3.c`: the label at the third store; `out/b7_bsm4.c`: the label's anchor instruction is a NOP.)

```c
#include <stdio.h>
struct S { unsigned char a, b, c, d; };
static struct S s;
static __attribute__((noinline)) void f(int k)
{
  int dead = k * 3;
  void *t = &&L;
  if (k) goto *t;
  s.a = 5;
 L:
  s.b = 6;
  s.c = 7;
  s.d = (unsigned char)(8 + (dead & 0));
}
int main(void)
{
  s.a = 0; s.b = 0; s.c = 0; s.d = 0;
  f(0);
  printf("%d %d %d %d\n", s.a, s.b, s.c, s.d);
  s.a = 0; s.b = 0; s.c = 0; s.d = 0;
  f(1);
  printf("%d %d %d %d\n", s.a, s.b, s.c, s.d);
  return 0;
}
```

| level | output |
|---|---|
| clang -fsanitize=address,undefined, clang -O2, gcc -O2, tcc -O0 | `5 6 7 8` then `0 6 7 8` |
| tcc -O1 | `5 6 7 8` then `0 0 0 0` |
| tcc -O2 | `5 6 7 8` then `0 0 0 0` |
| tcc -Os | `5 6 7 8` then `0 0 0 0` |
| tcc -O1/-O2/-Os with `TCC_DISABLE_PASS=byte_store_merge` | `5 6 7 8` then `0 6 7 8` |

The IR of `f` (`dump out/b7_bsm1.c 1`, `-dump-ir-passes=all`):

```
=== AFTER propagation_group ===          === AFTER compact_nops_pre_jthread ===
0000: V0 <-- P0 MUL #3                    0000: V0 <-- P0 MUL #3
0001: NOP                                 0001: TEST_ZERO P0
0002: TEST_ZERO P0                        0002: JMP to 4  if "=="
0003: JMP to 5  if "=="                   0003: IJMP GlobalSym(1595)      goto *t
0004: IJMP GlobalSym(1595)                0004: GlobalSym(1522)***DEREF*** <-- #5 [STORE]
0005: GlobalSym(1522)***DEREF*** <-- #5   0005: GlobalSym(1522)+1***DEREF*** <-- #6   <- L, flag cleared here
0006: GlobalSym(1522)+1***DEREF*** <-- #6 0006: GlobalSym(1522)+2***DEREF*** <-- #7
0007: GlobalSym(1522)+2***DEREF*** <-- #7 0007: GlobalSym(1522)+3***DEREF*** <-- #8
0008: GlobalSym(1522)+3***DEREF*** <-- #8
```

```
=== AFTER zero_vla ===                   === AFTER byte_store_merge ===
0004: GlobalSym(1522)***DEREF*** <-- #5   0004: GlobalSym(1522)***DEREF*** <-- #134678021 [STORE]
0005: GlobalSym(1522)+1***DEREF*** <-- #6 0005: NOP        <- L is here: the goto *t path writes nothing
0006: GlobalSym(1522)+2***DEREF*** <-- #7 0006: NOP
0007: GlobalSym(1522)+3***DEREF*** <-- #8 0007: NOP
```

The asm-goto twin of the program (`out/b7_ag.c`, `asm goto` to `L` instead of `goto *t`) is right at every level: line 209
(`tcc_ir_asm_mark_targets`) is exactly what the `&&` path lacks.

## Root cause

`source/opt/flat/memory/byte_store_merge.c`, `tcc_ir_opt_byte_store_merge`: `is_jump_target` is the only entry test (lines 374, 407,
767); the pass never looks at `ir->func_has_label_addr` (compare `source/ir/cross_jump.c:325`, `source/ir/self_store.c:199`,
`source/opt/ra/return_sink.c:258`).  `source/opt/flat/dce/compact_nops.c` lines 182-205 clear the flag on every surviving instruction and
re-set it from JUMP, JUMPIF and switch-table targets; line 209 re-marks asm-goto labels only.  `source/ir/regalloc_phi.c:938-956`
rebuilds the flags the same way, so the late passes lose them a second time.

Missing condition: a label whose address is taken is an entry into the store group, so the merge must not cross it (or must not run in a
function with `func_has_label_addr`).

## Regression lock

none.

## Likely fix

Return early from `tcc_ir_opt_byte_store_merge` when `ir->func_has_label_addr` is set, as `tcc_ir_cross_jump` and `tcc_ir_self_store`
do; or, the fix that covers every pass that trusts the flag, have `tcc_ir_opt_compact_nops` (and `regalloc_phi.c:938-956`) keep
`is_jump_target` on the instructions `tcc_ir_label_insn` resolves to, the way line 209 already does for asm-goto labels.

**Fix complexity:** S
