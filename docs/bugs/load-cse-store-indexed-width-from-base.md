# load_cse: STORE_INDEXED computes kill size from base pointer btype instead of stored value btype

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (code review + DIR/judge) · **Reported by:** Antigravity, 2026-12-16

## Summary

In `source/opt/ssa/memory/load_cse.c`, the indirect-store invalidation path before `iload_kill_for_store` computes the store width from `dest`'s basic type (`irop_get_btype(dest)`). For `TCCIR_OP_STORE_INDEXED`, `dest` holds the base pointer (always 32-bit `IROP_BTYPE_INT32`, `size = 4`), whereas the stored type is on `src1`. For an 8-byte `STORE_INDEXED` (`INT64` or `FLOAT64`) at byte offset `io`, `store_hi` becomes `io + 4` instead of `io + 8`, so `iload_kill_for_store` fails to kill a tracked `LOAD_INDEXED` on the same base in `[io + 4, io + 8)`. When `lcse_indexed_store_sym` confines the store to a global symbol so the fallback `iload_kill_unplaced` is skipped, the post-store load is mis-CSE'd to the stale pre-store value.

## Reproducer

File: `out/p22.c` (`DIR/judge` result: `hit`, `-O0` and 32-bit hosts print `1007\n`, `-O1`/`-O2`/`-Os` print `1001\n`):

```c
#include <stdio.h>

char gbuf[64];

__attribute__((noinline)) int f(int off, long long v) {
    char *p = gbuf + off;
    int r1 = ((unsigned char *)p)[4];
    long long tmp[1];
    __builtin_memcpy(gbuf + off, (tmp[0] = v + 1, tmp), 8);
    return r1 * 1000 + ((unsigned char *)(gbuf + off))[4];
}

int main(void) {
    for (int i = 0; i < 64; i++)
        gbuf[i] = 1;
    printf("%d\n", f(8, 0x0700000000LL));
    return 0;
}
```

In `f` at `-O2`, `memmove_to_indexed_stores` lowers `__builtin_memcpy` to `T1 <-- T2 STORE_INDEXED #0` (`T2` is `INT64`), and `ssa:load_cse` replaces `0009: T5 <-- T8 LOAD_INDEXED #4` with `0009: T5 <-- T9 [ASSIGN]` (the pre-store load `0003: T9 <-- T8 LOAD_INDEXED #4`), producing `R0(T6) <-- R0(T9) MLA #1000 + R0(T9)`.

Note on pass isolation: running with `TCC_DISABLE_PASS=ssa:guard_collapse` still triggers the mis-CSE in `ssa:load_cse`; running with `TCC_DISABLE_PASS=ssa:load_cse` exposes a second fold of the same `LOAD_INDEXED #4` in `ssa:guard_collapse`; disabling both (`TCC_DISABLE_PASS=ssa:load_cse,ssa:guard_collapse`) keeps `0009: R1(T5) <-- R4(T8) LOAD_INDEXED #4`.

## Root cause

`source/opt/ssa/memory/load_cse.c`, caller of `iload_kill_for_store` (`929-954`) and `iload_kill_for_stack_store` (`1761`):

- Line 1735 reads `int store_btype = irop_get_btype(dest);` unconditionally for both `TCCIR_OP_STORE` and `TCCIR_OP_STORE_INDEXED`, giving `size = 4` for any `STORE_INDEXED` regardless of whether `src1` is `INT64` or `FLOAT64` (`8` bytes).
- Lines 1749-1750 compute `store_lo = io; store_hi = io + size;`.
- `iload_kill_for_store` (line 946) tests `eo < store_hi && eh > store_lo`, which evaluates `4 < 4` (`false`) for `LOAD_INDEXED #4` after an 8-byte `STORE_INDEXED #0`.
- Because `gbuf + off` is confined to `gbuf`, `lcse_indexed_store_sym` returns non-NULL (`load_cse.c:2035`), skipping the final `else` branch (`load_cse.c:2054`) that would otherwise have called `iload_kill_unplaced`.

Compare `load_cse.c:1880`, where the indirect stack-store branch already uses `q->op == TCCIR_OP_STORE_INDEXED ? irop_get_btype(src) : irop_get_btype(dest)`.

## Regression lock

None in repo yet (reproducer saved in review pack at `out/p22.c`).

## Likely fix

In `source/opt/ssa/memory/load_cse.c:1735`, compute `store_btype` from `src1` when `q->op == TCCIR_OP_STORE_INDEXED`:

```c
int store_btype = (q->op == TCCIR_OP_STORE_INDEXED)
                  ? irop_get_btype(tcc_ir_op_get_src1(ir, q))
                  : irop_get_btype(dest);
```

Also audit `ssa:guard_collapse` for the same `STORE_INDEXED` width computation.
