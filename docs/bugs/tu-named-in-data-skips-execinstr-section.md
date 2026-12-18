# `tu_named_in_data` skips `SHF_EXECINSTR` sections, deleting stores to a static whose address is stored in `.text`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review of `tu_named_in_data`) · **Reported by:** Antigravity, 2026-12-16

## Summary

`tu_named_in_data` skips any section with `SHF_EXECINSTR` when scanning relocations to find symbols whose addresses escaped into emitted static data. When a static pointer or table holding `&g` is placed in `.text` via `__attribute__((section(".text")))`, `tu_named_in_data` leaves `in_data[g->c] == 0`. `tcc_ir_tu_analyze_dead_statics` then concludes `g` has no readers and sets `g->a.tu_no_readers = 1`, causing `dead_static_store` to delete writes to `g`.

## Reproducer

`out/a11c_dot_text_data.c` (judged `hit`):
```c
#include <stdio.h>

static int g = 1;
static int *tbl[1] __attribute__((section(".text"))) = { &g };

__attribute__((noinline)) void set_g(int v) {
    g = v;
}

__attribute__((noinline)) int read_tbl(int idx) {
    return *tbl[idx];
}

int main(void) {
    set_g(42);
    printf("%d\n", read_tbl(0));
    return 0;
}
```

| Build | Output |
| --- | --- |
| clang (ASan+UBSan), clang -O2, gcc -O2, tcc -O0 | `42` |
| tcc -O1, tcc -O2, tcc -Os | `1` |

With `TCC_DISABLE_PASS=dead_static_store`, `a11c_dot_text_data.c` prints `42` at every level (`same`).

## Root cause

`source/opt/flat/ipa/tu_dead_statics.c`: `tu_named_in_data`, line 32 (`if (!sec || !(sec->sh_flags & SHF_ALLOC) || (sec->sh_flags & SHF_EXECINSTR) || !sec->reloc) continue;`).

Missing condition: relocations emitted for data objects placed in `SHF_EXECINSTR` sections (outside compiled function bodies) must still be recorded as data escapes by `tu_named_in_data`.

## Regression lock

none.

## Likely fix

In `tu_named_in_data`, do not blindly skip `SHF_EXECINSTR` sections for relocations belonging to static data objects (e.g., record data-object address ranges in `SHF_EXECINSTR` sections or scan relocations in `SHF_EXECINSTR` sections whose `r_offset` is not inside a summarized function's code range).

**Fix complexity:** M
