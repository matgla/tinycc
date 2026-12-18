# memmove_to_indexed_stores: mtis_may_touch_dst misses LOAD_INDEXED/STORE_INDEXED with a SYMREF base when destination is a pointer

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review) · **Reported by:** Antigravity, 2026-12-16

## Summary
When relocating stores from a stack temporary onto a pointer destination (`dst_is_stackoff == 0`), `mtis_may_touch_dst` checks whether intervening instructions may access global memory that the pointer could alias. Its `SYMREF` check requires `o.is_lval`, which is `0` on the base operand of `TCCIR_OP_LOAD_INDEXED` and `TCCIR_OP_STORE_INDEXED`, so indexed global reads/writes in the relocation window are treated as harmless and stores are moved ahead of them.

## Reproducer
`out/test_mtis_sym_idx7.c`:
```c
#include <stdio.h>

typedef struct { int a[6]; } S;

int g_arr[16] = {
    1, 2, 3, 4,
    5, 6, 7, 8,
    9, 10, 11, 12,
    13, 14, 15, 16
};

S * volatile g_ptr;

__attribute__((noinline))
void test_read(int idx) {
    *g_ptr = (S){ 100, g_arr[idx], 200, 300, 400, 500 };
}

__attribute__((noinline))
void test_write(int idx) {
    *g_ptr = (S){ 11, 22, (g_arr[idx] = 999, 33), 44, 55, 66 };
}

int main(void) {
    g_ptr = (S *)&g_arr[4];
    test_read(4);
    printf("%d %d %d\n", g_arr[4], g_arr[5], g_arr[6]);
    g_ptr = (S *)&g_arr[8];
    test_write(8);
    printf("%d %d %d\n", g_arr[8], g_arr[9], g_arr[10]);
    return 0;
}
```
| build | output |
|---|---|
| clang (ASan+UBSan), clang -O2, gcc -O2, tcc -O0 | `100 5 200\n11 22 33` |
| tcc -O1, -O2, -Os | `100 100 200\n999 22 33` |
| tcc -O1 with `TCC_DISABLE_PASS=memmove_to_indexed_stores` | `100 5 200\n11 22 33` |

## Root cause
Pass `memmove_to_indexed_stores`, `source/opt/flat/memory/memmove_to_indexed_stores.c`: `mtis_may_touch_dst` line 189.
For `LOAD_INDEXED` and `STORE_INDEXED`, `base_slot` holds the base operand (slot 1 for `LOAD_INDEXED`, slot 0 for `STORE_INDEXED`). After `gens_deref_indexed`/`disp_fusion`, a global array base is an `IROP_TAG_SYMREF` operand with `is_lval == 0` (`GlobalSym(g_arr) LOAD_INDEXED P0`). Line 189 tests `if (irop_is_sym(o) && o.is_lval && !dst_is_stackoff) return 1;` and skips it because `o.is_lval` is `0`, returning `0` so the stores (`100`, `11`, `22`) are relocated before `g_arr[idx]`.

Missing condition: a `SYMREF` operand at `si == base_slot` (just like `o.is_lval`) denotes a memory access to that global and must return `1` when `!dst_is_stackoff`.

## Regression lock
none

## Likely fix
In `mtis_may_touch_dst` (`source/opt/flat/memory/memmove_to_indexed_stores.c:189`), change:
```c
if (irop_is_sym(o) && (o.is_lval || si == base_slot) && !dst_is_stackoff)
  return 1;
```

**Fix complexity:** S
