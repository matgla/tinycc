# A `static inline __attribute__((used))` function is never emitted when all calls are inlined or none appear in C

**Status:** open · **Severity:** correctness (rejects valid code / link failure) · **Found:** 2026-12-16 (group review of `emit_inline_functions`) · **Reported by:** Antigravity, 2026-12-16

## Summary
`emit_inline_functions` (`source/frontend/gen/inline/emit.c:448`) emits a `VT_INLINE` function only when `sym->c` is nonzero (line 499), and skips `func_alwinl` functions whenever `!sym->a.addrtaken && !sym->type.ref->f.func_outofline_needed` (lines 463-465). Neither test checks `sym->a.used`. Consequently, a `static inline __attribute__((used))` function whose calls were all inlined (at `-O1` and up), or with no C call sites (even at `-O0`), or marked `always_inline, used`, is never emitted, breaking assembly `.set` / external assembly references. `-fno-inline-functions-called-once` does not avoid the failure.

## Reproducer
`out/emit_used_inline.c` (`-O1`, `-O2`, `-Os`):
```c
#include <stdio.h>

static inline __attribute__((used)) int helper_inl(int x) {
    return x + 7;
}

extern int by_asm_inl(int);
__asm__(".global by_asm_inl\n.set by_asm_inl, helper_inl\n");

__attribute__((noinline)) int run(int a) {
    return helper_inl(a);
}

int main(void) {
    printf("%d\n", run(1));
    printf("%d\n", by_asm_inl(2));
    return 0;
}
```

| build | output |
|---|---|
| clang (ASan/UBSan), clang -O2, gcc -O2 | `8` / `9` |
| armv8m-tcc -O0 | `8` / `9` (`helper_inl` emitted in `.text` at `0x30`) |
| armv8m-tcc -O1, -O2, -Os (and `-O2 -fno-inline-functions-called-once`) | compile/link error (`by_asm_inl` is `*ABS* 0`, `helper_inl` absent from `.o`) |

Judge verdict: `hit` on `out/emit_used_inline.c`. With no C call to the `used` function or with `__attribute__((always_inline, used))` (`out/emit_used_alwinl.c`), `used_nocall` is omitted even at `-O0` (judge verdict `error`: `tcc: error: can't relocate value at 10000164,30 (branch out of range)`).

## Root cause
Pass: none (`emit_inline_functions`, front end; unaffected by `-fno-inline-functions-called-once`).
- `source/frontend/gen/inline/emit.c:463-465`: skips `func_alwinl` without checking `!sym->a.used`.
- `source/frontend/gen/inline/emit.c:499`: gates emission on `sym->c || !(sym->type.t & VT_INLINE)` without checking `sym->a.used`.
- `prune_unused_statics` (`emit.c:997`) already roots `sym->a.used`, so the two disagree.

Missing condition: `emit_inline_functions` must emit a `VT_INLINE` body whenever `sym->a.used` is set (and not skip `func_alwinl` when `sym->a.used` is set).

## Regression lock
none

## Likely fix
Add `!sym->a.used` to the `func_alwinl` skip condition at `emit.c:463` and include `sym->a.used` in the emission condition at `emit.c:499` (and check `owed_only` or emit before `gen_inline_functions` only once).

**Fix complexity:** S
