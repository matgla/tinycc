# `inline_body_writes_ident` ignores `TOK_LINENUM` between a parameter and `=`/`++`/`--`/`&`, substituting the constant argument into inline-asm operands

**Status:** open · **Severity:** correctness (miscompile, wrong code at -O1 up) · **Found:** 2026-12-16 (group review of `inline_body_writes_ident`) · **Reported by:** Antigravity, 2026-12-16

## Summary
`inline_body_writes_ident` (`source/frontend/gen/inline/analysis.c:1432`) checks whether an `always_inline` body writes or takes the address of a parameter by inspecting the immediately preceding token (`prev`) and the next token (`next_tv`) around each occurrence of `ident_tok`. Neither `prev` (line 1467) nor the peek (`tok_get(&next_tv, &peek, &dummy)` at line 1452) skips `TOK_LINENUM` pseudo-tokens. When a newline separates the operator from the parameter (`x\n= 7;`, `++\nx;`, `x\n++;`, `&\nx;`), `prev` or `next_tv` is `TOK_LINENUM`, so `inline_body_writes_ident` returns `0`, `call.c:3001` records the constant call-site argument in `inline_const_args`, and `tccasm.c:2981` substitutes that original constant into inline-asm input operands.

## Reproducer
`out/linenum_write.c`:
```c
#include <stdio.h>

#ifdef __TINYC__
#define ASM_READ(r, x) __asm__ volatile("mov %0, %1" : "=r"(r) : "r"(x))
#else
#define ASM_READ(r, x) ((r) = (x))
#endif

static inline __attribute__((always_inline)) int w_assign_nl(int x) {
    int r;
    x
    = 7;
    ASM_READ(r, x);
    return r;
}

static inline __attribute__((always_inline)) int w_inc_nl(int x) {
    int r;
    ++
    x;
    ASM_READ(r, x);
    return r;
}

static inline __attribute__((always_inline)) int w_postinc_nl(int x) {
    int r;
    x
    ++;
    ASM_READ(r, x);
    return r;
}

static inline __attribute__((always_inline)) int w_addr_nl(int x) {
    int r;
    int *p = &
    x;
    *p = 33;
    ASM_READ(r, x);
    return r;
}

static inline __attribute__((always_inline)) int w_ctrl(int x) {
    int r;
    ASM_READ(r, x);
    return r;
}

int main(void) {
    printf("%d %d %d %d %d\n", w_assign_nl(1), w_inc_nl(8), w_postinc_nl(10), w_addr_nl(2), w_ctrl(5));
    return 0;
}
```

| build | output |
|---|---|
| clang (ASan/UBSan), clang -O2, gcc -O2 | `7 9 11 33 5` |
| armv8m-tcc -O0 | `7 9 11 33 5` |
| armv8m-tcc -O1, -O2, -Os | `1 8 10 2 5` |

Judge verdict: `hit` on `out/linenum_write.c`. Control `out/linenum_ctrl.c` (identical except no newlines between operator and `x`) gives judge verdict `same` (`7 9 11 33 5` at all levels).

## Root cause
Pass: none (front end, `always_inline` constant-argument substitution; no `TCC_DISABLE_PASS` gate).
- `source/frontend/gen/inline/analysis.c:1452`: `tok_get(&next_tv, &peek, &dummy)` peeks one token without skipping `TOK_LINENUM`.
- `source/frontend/gen/inline/analysis.c:1467`: `prev = tv;` records `TOK_LINENUM` as the preceding token.
- `source/frontend/gen/builtin/call.c:3001`: records the constant argument in `tcc_state->inline_const_args` when `!inline_body_writes_ident(...)`.

Missing condition: `inline_body_writes_ident` must skip `TOK_LINENUM` pseudo-tokens both when updating `prev` and when peeking `next_tv`.

## Regression lock
none

## Likely fix
In `inline_body_writes_ident`, skip `tv == TOK_LINENUM` (continuing without updating `prev`) and advance `peek` past any `TOK_LINENUM` tokens before checking `next_tv`.

**Fix complexity:** S
