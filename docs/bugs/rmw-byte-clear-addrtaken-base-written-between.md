# rmw_byte_clear: folds ADD of an address-taken parameter written through memory between ADD and STORE

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review) · **Reported by:** Antigravity, 2026-12-16

## Summary
`tcc_ir_opt_rmw_byte_clear` (and the sibling helper `rmw_byte_clear_find_foldable_add` for multi-clear runs) folds `T_addr = base + #imm` into `STORE_INDEXED base, #0, #imm` without checking that `base` is not an address-taken variable or parameter written through memory/call between the `ADD` and the `STORE`. When `*pp = q` overwrites `p` after `t = p + 1`, the folded `STORE_INDEXED` reads the new `p` (`q`) and clears the wrong object's byte.

## Reproducer
`out/test_rmw_runs_redef2.c` (and `out/test_rse_rmw.c`):
```c
#include <stdio.h>

__attribute__((noinline))
void test_rmw_runs_commute(unsigned int *p, unsigned int *q) {
    unsigned int **pp = &p;
    unsigned int *a = p + 1;
    unsigned int *b = 1 + p;
    *pp = q;
    *a &= ~0x0fu;
    *b &= ~0xf0u;
}

int main(void) {
    unsigned int p[2] = {1, 0x123456ffu};
    unsigned int q[2] = {2, 0xabcdef99u};
    test_rmw_runs_commute(p, q);
    printf("%08x %08x\n", p[1], q[1]);
    return 0;
}
```
| build | output |
|---|---|
| clang (ASan+UBSan), clang -O2, gcc -O2, tcc -O0 | `12345600 abcdef99` |
| tcc -O1, -O2, -Os | `123456ff abcdef00` |
| tcc -O1 with `TCC_DISABLE_PASS=ssa:rmw_byte_clear` | `12345600 abcdef99` |

## Root cause
Pass `ssa:rmw_byte_clear`, `source/opt/flat/memory/rmw_byte_clear.c`: `tcc_ir_opt_rmw_byte_clear` lines 429-482 (and `rmw_byte_clear_find_foldable_add` lines 108-147).
Before `ssa:rmw_byte_clear`, `GVN`/`cprop` merges `a` and `b` into `T7 <-- P0 ADD #4`, followed by `T6***DEREF*** <-- P1 [STORE]` (`*pp = q`) and `T5 <-- T7***DEREF*** AND #-256; T7***DEREF*** <-- T5 [STORE]`. Because `P0` is address-taken (`T6 <-- &P0`), it is not SSA-renamed, and `*pp = q` writes `P0`'s home slot through a pointer rather than as a vreg-defining instruction. Neither `tcc_ir_opt_rmw_byte_clear` nor `rmw_byte_clear_find_foldable_add` checks whether `add_src1` (`P0`) can be modified (directly or via its address) between `add_idx` and `store_idx`, so folding the `ADD` makes `STORE_INDEXED P0, #0, #4` use `q` instead of `p`.

Missing condition: the `ADD`'s base vreg `add_src1` must not be modified between `def_idx` and `before_idx` — in particular, it must be a `TEMP` (or non-address-taken SSA vreg) not redefined in `[def_idx+1, before_idx]` (and not an address-taken `VAR`/`PARAM` across any store/call/asm).

## Regression lock
none

## Likely fix
In both `rmw_byte_clear_find_foldable_add` and `tcc_ir_opt_rmw_byte_clear` (`source/opt/flat/memory/rmw_byte_clear.c`), require `add_src1` to be `IROP_TAG_VREG` with a `TEMP` vreg (or non-address-taken vreg with no defining instruction in `(def_idx, before_idx)` and no intervening memory/call write when address-taken). Note that `rmw-byte-clear-same-key-base-redefined.md` covers direct vreg reassignment in `rmw_byte_clear_runs`; this condition additionally rejects address-taken `PARAM`/`VAR` bases overwritten through memory.

**Fix complexity:** S
