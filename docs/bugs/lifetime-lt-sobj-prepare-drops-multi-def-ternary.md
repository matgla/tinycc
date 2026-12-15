# `-Wlifetime` `lt_sobj_prepare`: misses use-after-free on `c ? span_of(b1) : span_of(b2)` and clears borrow via `&t.non_ptr`

**Status:** open · **Severity:** correctness (missing `-Wlifetime` diagnostics, every level) · **Found:** 2026-12-14 (review of `lt_sobj_prepare`) · **Reported by:** Gemini 3.1 Pro (Antigravity)

## Summary
When a borrowing struct (`struct T borrows(...)`) is returned from `c ? f(b1) : f(b2)`, its temporary holds two definitions (`ndef[pos] == 2`). `lt_sobj_prepare` requires `ndef[pos] == 1` to propagate `so_tcw`, `so_tld`, and `so_tfa`, so both 4-byte register-returned structs (`so_tcw`) and `sret` structs (`so_tfa`) are left untracked (`use` after `free(b1)` passes with zero diagnostics).

In addition, passing `&t.n` (a non-pointer member of a borrowing struct `t`) to a non-`keep` function (`inc(&t.n)`) resolves via `lt_so_at` to `t` and clears `t`'s borrowed owner (`lt_so_set(c, k, -1, 0, -1)`), silencing subsequent use-after-free errors on `*t.pos`.

## Reproducer
`/tmp/tinycc-review/lt_sobj_tern.yc` and `/tmp/tinycc-review/lt_controls.yc`:
```c
#pragma yasc
void free(drop void *?owned p);
char *owned make(void);
struct span borrows(t) { const char *borrows(t) p; };
struct span borrows(src) span_of(char *src);
struct tokenizer borrows(text) { const char *borrows(text) pos; int n; };
struct tokenizer borrows(src) tok_init(char *src);
void inc(inout int *p);

int test_ternary_span(int c) {
    char *owned b1 = make();
    char *owned b2 = make();
    struct span s = c ? span_of(b1) : span_of(b2);
    free(b1);
    int r = *s.p;
    free(b2);
    return r;
}

int test_inc_other_field(void) {
    char *owned b = make();
    struct tokenizer t = tok_init(b);
    inc(&t.n);
    free(b);
    return *t.pos;
}
```
Compiled with `./armv8m-tcc -Wlifetime -O0 -c`:
- Control `struct span s = span_of(b1); free(b1); return *s.p;` (`ctl_span`): `error: 's' is used after 'b1', which it borrows from, was freed`.
- `test_ternary_span`: compiles with **no** lifetime diagnostic (`rc=0`).
- `test_inc_other_field`: compiles with **no** lifetime diagnostic (`rc=0`).

## Root cause
Pass: none (`-Wlifetime`). `source/ir/lifetime.c`:
- `lt_sobj_prepare` (`3795`, `3853`, `3860`): requires `ndef[pos] == 1` / `once`, so multi-definition join temps from `?:` drop `so_tcw`, `so_tld`, and `so_tfa` (leaving `so_untracked = 1` at `3883`).
- `lt_sobj_instr` (`3688-3700`): matches `FUNCPARAMVAL` against `lt_so_at(c, off, &w)` for any field offset in the struct without checking `lt_so_word_ptr(c, k, w)`, so passing `&t.n` calls `lt_so_set(c, k, -1, 0, -1)` (`3699`) and erases `t.pos`'s borrow.

Missing conditions:
1. Track borrowing struct temps across joins/multi-def temps (`?:`), rather than dropping them whenever `ndef > 1`.
2. Only reset a borrowing struct's owner on non-`keep` `&field` argument when the addressed word `w` holds a pointer field (`lt_so_word_ptr`).

## Regression lock
none.

## Likely fix
Collect unioned owner sets for multi-def borrowing struct temps (or merge `so_tcw`/`so_tfa` per instruction), and gate `lt_so_set(c, k, -1, 0, -1)` at `lifetime.c:3699` on `lt_so_word_ptr(c, k, w)`.

**Fix complexity:** M
