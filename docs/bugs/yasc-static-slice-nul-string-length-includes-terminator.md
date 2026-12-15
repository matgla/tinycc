# String literal with embedded `\0` assigned to a slice gets length `N + 1` instead of `N` and is rejected for `[:0]const char`

**Status:** open · **Severity:** wrong code + rejects-valid · **Found:** 2026-12-15 (local review of `yasc_slices__elem_converts_6`) · **Reported by:** Antigravity

## Summary

When a string literal containing an embedded `\0` (e.g. `"a\0b"`) is assigned to a `[]const char` or `[:0]const char` slice (either static or local), `SYM_STR_LITERAL` is neither set nor accepted under normal code/data generation because both `primary.c:237` and `yasc_slices.c:277` guard `SYM_STR_LITERAL` with `NOSTATIC_WANTED` (`NODATA_WANTED || check_only`, which is `0` when emitting code/data). The fallback `try_get_constant_string` stops at the embedded `\0` (`slen = 1 != 3`), so `[]const char` receives length `4` instead of `3` and `[:0]const char` is rejected.

## Reproducer

Tested with `review_pipeline.py eval` (verdict `o0`) and `armv8m-tcc -c` + `arm-none-eabi-objdump -s -j .rodata`:

```c
#pragma yasc
#include <stdio.h>

static const []const char s_static = "a\0b";

static __attribute__((noinline)) unsigned get_local_len(void)
{
  []const char s_local = "a\0b";
  return s_local.len;
}

int main(void)
{
  printf("%u %u\n", s_static.len, get_local_len());
  return 0;
}
// expect: 3 3
```

- Expected (`// expect: 3 3`): both static and local slice lengths are `3`.
- Actual (`armv8m-tcc -O0`..`-Os`): prints `4 4` (`.rodata` length word for `s_static` is `04000000`, and `get_local_len` IR sets `V0 <-- T1 OR #17179869184` i.e. `4ULL << 32`).
- Replacing `[]const char` with `[:0]const char` is rejected with `error: const char [4] to [:0]const char: only a string literal is known to end in a zero`.

## Root cause

`source/frontend/gen/expr/yasc_slices.c:277` (`yasc_slice_assign`) and `source/frontend/gen/expr/primary.c:237`:

- `NOSTATIC_WANTED` (`source/frontend/gen/gen_priv.h:87`) is `(NODATA_WANTED || tcc_state->check_only)`, which is `0` during both normal function bodies (`nocode_wanted == 0`) and static initializers (`nocode_wanted == DATA_ONLY_WANTED`, negative).
- `primary.c:237` only sets `vtop->sym->ymod |= SYM_STR_LITERAL` when `NOSTATIC_WANTED` is nonzero (i.e. inside unevaluated contexts / `check_only`, never when emitting string data).
- `yasc_slice_assign` (`yasc_slices.c:277`) likewise requires `NOSTATIC_WANTED && ... (vtop->sym->ymod & SYM_STR_LITERAL)`, so normal initializers always fall through to `try_get_constant_string(vtop, &slen)`, which scans with `memchr(..., '\0', ...)` and fails `slen + 1 == n` whenever there is an embedded NUL.

## Regression lock

none.

## Likely fix

Set `vtop->sym->ymod |= SYM_STR_LITERAL` in `primary.c:237` whenever `vtop->sym` was created for a string literal (not gated on `NOSTATIC_WANTED`, or ensuring `str_lit_pool_merge` only shares string-literal symbols), and drop the `NOSTATIC_WANTED &&` guard at `yasc_slices.c:277`.

**Fix complexity:** S
