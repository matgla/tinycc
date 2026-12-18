# `region_merge`, `cross_jump`, and `cross_jump_alloc` ignore post-increment offsets on `LOAD_POSTINC` / `STORE_POSTINC`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review of `tcc_ir_cross_jump`, `cjl_verify`, and `rm_match`) · **Reported by:** Antigravity, 2026-12-16

## Summary

`ra_load_postinc_fuse` (`source/ir/regalloc_post.c:1853-1865`) encodes `TCCIR_OP_LOAD_POSTINC` and `TCCIR_OP_STORE_POSTINC` with the pointer increment offset in `pool[operand_base + 3]`, but `source/ir/op_props.c:117-118` does not set `IROP_A_SLOT3` on either opcode. `cj_has_slot3` (`source/ir/cross_jump.c:81-84`) only checks `IROP_A_SLOT3`, so `rm_insn_same`, `cj_insn_same`, and `cjl_insn_same` never compare slot 3. Consequently, `region_merge`, `cross_jump`, and `cross_jump_alloc` treat `*p; p += 1` (`+4`) and `*p; p += 2` (`+8`) as identical instructions and merge them at `-O1`, `-O2`, and `-Os`, causing the second arm to advance `p` by the wrong stride.

## Reproducer

`DIR/out/t06_postinc_cross_jump.c`:

```c
#include <stdio.h>

__attribute__((noinline)) int test_load_rm(int k, int *p) {
    int a, b;
    switch (k) {
    case 1: a = *p; p += 1; b = *p; return a + b + 100;
    case 2: a = *p; p += 2; b = *p; return a + b + 100;
    case 3: return 300;
    case 4: return 400;
    default: return -1;
    }
}

__attribute__((noinline)) int test_load_cj(int k, int *p, int *out) {
    int a = 0, b = 0;
    if (k == 1) { a = *p; p += 1; b = *p; *out = a + b; }
    else if (k == 2) { a = *p; p += 2; b = *p; *out = a + b; }
    else { *out = -1; }
    return *out + 1;
}

int main(void) {
    int arr[4] = { 1, 2, 4, 8 };
    int o1 = 0, o2 = 0;
    printf("%d %d\n", test_load_rm(1, arr), test_load_rm(2, arr));
    printf("%d %d\n", test_load_cj(1, arr, &o1), test_load_cj(2, arr, &o2));
    return 0;
}
```

| build | output (`test_load_rm` / `test_load_cj`) |
|---|---|
| hosts (clang ASan/UBSan, clang -O2, gcc -O2), tcc -O0 | `103 105` / `4 6` |
| tcc -O1, -O2, -Os | `103 103` / `4 4` |
| tcc -O1/-O2/-Os with `TCC_DISABLE_PASS=cross_jump,cross_jump_alloc` | `103 103` / `4 6` (`region_merge` alone hits `test_load_rm`) |
| tcc -O1/-O2/-Os with `TCC_DISABLE_PASS=region_merge,cross_jump` | `103 103` / `4 4` (`cross_jump_alloc` hits both) |
| tcc -O1/-O2/-Os with `TCC_DISABLE_PASS=region_merge,cross_jump,cross_jump_alloc` (or `ra:load_postinc`) | `103 105` / `4 6` (`same`) |

## Root cause

`source/ir/cross_jump.c:cj_has_slot3` (lines 81-84), used by `cj_insn_same` (line 141), `cjl_insn_same` (line 538), and `rm_insn_same` (line 960):

`cj_has_slot3(op)` returns `ir_op_has(op, IROP_A_SLOT3)`. `TCCIR_OP_LOAD_POSTINC` and `TCCIR_OP_STORE_POSTINC` carry their increment immediate at `ir->iroperand_pool[q->operand_base + 3]`, but `source/ir/op_props.c` (lines 117-118) omits `IROP_A_SLOT3` on both opcodes, so slot 3 is never read by `cj_slot` or compared when matching instructions. (In addition, `cj_defines` at lines 250-257 returns `0` for `LOAD_POSTINC` slot 1 and `STORE_POSTINC` slot 0 even though both mutate their base pointer in place.)

Missing condition: instruction equality in `cj_insn_same`, `cjl_insn_same`, and `rm_insn_same` must compare `pool[operand_base + 3]` for `TCCIR_OP_LOAD_POSTINC` and `TCCIR_OP_STORE_POSTINC` (and `cj_defines` must treat their updated base-pointer operand as a definition).

## Regression lock

None.

## Likely fix

Either include `op == TCCIR_OP_LOAD_POSTINC || op == TCCIR_OP_STORE_POSTINC` in `cj_has_slot3` (or compare `pool[operand_base + 3]` explicitly in `cj_insn_same`/`cjl_insn_same`/`rm_insn_same`), and update `cj_defines` to treat `LOAD_POSTINC` `s == 1` and `STORE_POSTINC` `s == 0` as modifying their base pointer (or disallow `POSTINC` in `cj_mergeable_op` if `cjl_verify`'s `live_in` assumption cannot handle in-place base modification).

**Fix complexity:** S
