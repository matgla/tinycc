# A `static inline` function loses its `__attribute__((section(...)))` attribute at every optimization level

**Status:** open · **Severity:** correctness (miscompile, wrong section at -O0 up) · **Found:** 2026-12-16 (group review of `emit_inline_functions`) · **Reported by:** Antigravity, 2026-12-16

## Summary
A `static inline` function with `__attribute__((section(".text.zz")))` whose standalone body is emitted (e.g. via address-taken or an out-of-line call) is placed in `.text` instead of `.text.zz` at every optimization level (`-O0` through `-Os`, unaffected by `-fno-inline-functions-called-once`). When `define_global_function` records a `VT_INLINE` body into `InlineFunc`, `ad_section` is discarded (`InlineFunc` has no `section` field), and `emit_inline_functions` (`source/frontend/gen/inline/emit.c:514`) unconditionally assigns `cur_text_section = function_text_section(s, sym)`.

## Reproducer
`out/emit_section_inline.c`:
```c
#include <stdio.h>
#include <stdint.h>

__attribute__((section(".text.zz"), noinline)) static int anchor(int x) {
    return x + 1;
}

__attribute__((noinline)) int pad_fn(int x) {
    volatile int a = x;
    a += 1; a += 2; a += 3; a += 4; a += 5; a += 6; a += 7; a += 8;
    a += 9; a += 10; a += 11; a += 12; a += 13; a += 14; a += 15; a += 16;
    a += 17; a += 18; a += 19; a += 20; a += 21; a += 22; a += 23; a += 24;
    a += 25; a += 26; a += 27; a += 28; a += 29; a += 30; a += 31; a += 32;
    a += 33; a += 34; a += 35; a += 36; a += 37; a += 38; a += 39; a += 40;
    a += 41; a += 42; a += 43; a += 44; a += 45; a += 46; a += 47; a += 48;
    return a;
}

static inline __attribute__((section(".text.zz"))) int helper_sec(int x) {
    return x + 7;
}

typedef int (*fn_t)(int);

__attribute__((noinline)) int call_via(fn_t f, int x) {
    return f(x);
}

int main(void) {
    fn_t p1 = anchor;
    fn_t p2 = helper_sec;
    uintptr_t a1 = (uintptr_t)p1;
    uintptr_t a2 = (uintptr_t)p2;
    uintptr_t diff = a1 > a2 ? a1 - a2 : a2 - a1;
    printf("%d %d %d\n", call_via(p1, 10), call_via(p2, 10), diff < 256 ? 1 : 0);
    printf("%d\n", pad_fn(1));
    return 0;
}
```

| build | output | `objdump -t` sections |
|---|---|---|
| clang (ASan/UBSan), clang -O2, gcc -O2 | `11 17 1` / `1177` | `anchor` and `helper_sec` in `.text.zz` |
| armv8m-tcc -O0, -O1, -O2, -Os (and `-O2 -fno-inline-functions-called-once`) | `11 17 0` / `1177` | `anchor` in `.text.zz`, `helper_sec` in `.text` |

Judge verdict: `o0` on `out/emit_section_inline.c`.

## Root cause
Pass: none (front end, inline body recording and emission; no `TCC_DISABLE_PASS` gate).
- `source/frontend/gen/decl/decl.c:1137-1145` (`define_global_function`): the `VT_INLINE` branch allocates `InlineFunc` without recording `ad_section`.
- `source/frontend/gen/inline/emit.c:514` (`emit_inline_functions`): sets `cur_text_section = function_text_section(s, sym)` unconditionally, ignoring any section attribute on the function.

Missing condition: an `InlineFunc` must preserve its explicit `ad_section` and `emit_inline_functions` must emit into that section when present instead of `function_text_section(s, sym)`.

## Regression lock
none

## Likely fix
Add a `Section *section` field to `InlineFunc` (or record it from `ad_section` in `define_global_function` and `gen_deferred_function_bodies`), and in `emit_inline_functions` (and `gen_late_reopt_functions` if needed) use `fn->section` when non-NULL before falling back to `function_text_section(s, sym)`.

**Fix complexity:** S
