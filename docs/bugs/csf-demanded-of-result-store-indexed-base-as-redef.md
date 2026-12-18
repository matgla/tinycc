# copy_source_load_fwd: csf_demanded_of_result treats STORE_INDEXED base as a redefinition, returning 0 demand and forwarding across an overwriting store

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review) · **Reported by:** Antigravity, 2026-12-16

## Summary
`csf_demanded_of_result` stops its forward use scan with `break` whenever it sees an instruction with `has_dest`, `dest_vreg == vr`, and `!dest_is_lval`. For `TCCIR_OP_STORE_INDEXED` (whose `dest` holds the base address with `is_lval == 0`), this treats the base address use as a redefinition of `vr`, returning `demand == 0`. `csf_store_effect` then computes `(changed & demand) == 0` and falsely reports that an intervening store to the copied global field does not affect demanded bits, forwarding `x.p` to `G.p` across `G.p = other`.

## Reproducer
`out/test_csf_demand_bug2.c`:
```c
#include <stdio.h>

struct BF {
    unsigned int a : 8;
    unsigned int b : 8;
    unsigned int c : 16;
    int *p;
};

struct BF G = {1, 2, 3, 0};
int arr[4] = {10, 20, 30, 40};
int other[4] = {100, 200, 300, 400};

__attribute__((noinline))
int test_csf_ptr_store_idx(int k) {
    G.a = 1; G.b = 2; G.c = 3; G.p = arr;
    struct BF x = G;
    G.a += (unsigned)k;
    G.p = other;
    x.p[2] = 777;
    if (x.p != G.p)
        return arr[2];
    return -1;
}

__attribute__((noinline))
int test_csf_self_and(int k) {
    G.a = 0x12; G.b = 0x34; G.c = 0x5678;
    struct BF x = G;
    G.a = (unsigned char)k;
    unsigned int v = x.a;
    v = v & 0xffu;
    if (v != G.a)
        return (int)v;
    return -1;
}

int main(void) {
    printf("%d %d\n", test_csf_ptr_store_idx(5), test_csf_self_and(99));
    return 0;
}
```
| build | output |
|---|---|
| clang (ASan+UBSan), clang -O2, gcc -O2, tcc -O0 | `777 18` |
| tcc -O1, -O2, -Os | `30 18` |
| tcc -O1 with `TCC_DISABLE_PASS=copy_source_load_fwd` | `777 18` |

## Root cause
Pass `copy_source_load_fwd` (`ZZ_csfwd`), `source/opt/flat/memory/copy_source_load_fwd.c`: `csf_demanded_of_result` lines 336-342.
At instruction `0023: T20 <-- #777 STORE_INDEXED #8`, `STORE_INDEXED` has `has_dest == 1`, `dest_vreg == T20`, and `dest_is_lval == 0`. Line 336 enters the `dest == vr` branch, skips line 339 (`!dest_is_lval`), and executes `break;` at line 341, returning `0` demanded bits for `T20` (`T20 <-- StackLoc[-8] [LOAD]`). `csf_store_effect` (lines 415-424) then evaluates `(0xFFFFFFFFu & 0) == 0` for `0021: GlobalSym(G)+4***DEREF*** <-- GlobalSym(other) [STORE]` and returns `0`, letting `T20` forward to `G.p` (`other`) so `777` is written to `other[2]` instead of `arr[2]`.
(Similarly, self-modifying ops `vr = vr op ...` hit `break;` before lines 347-361 scan `src1`/`src2`, and `TCCIR_OP_UMAAL` accumulators are not checked at line 344.)

Missing condition: `dest` may only terminate the scan as a redefinition when `irop_dest_defines_vreg(dest)` holds (`STORE_INDEXED` and `STORE_POSTINC` read `dest` as a base pointer and must return `CSF_ALL64`), and any `src1`/`src2`/`accum`/`cond` uses on the redefining instruction itself must be scanned before `break`.

## Regression lock
none

## Likely fix
In `csf_demanded_of_result` (`source/opt/flat/memory/copy_source_load_fwd.c`), treat `TCCIR_OP_STORE_INDEXED`, `TCCIR_OP_STORE_POSTINC`, `TCCIR_OP_UMAAL`, and any `dest_is_lval` instruction using `vr` as `return CSF_ALL64;` (and scan `src1`/`src2`/`accum`/`cond` of `uq` before breaking on a value-defining `dest`). Also guard `csf_store_effect` against running `csf_store_changed_mask` on non-RMW stores when `demand == 0` is unexpected.

**Fix complexity:** S
