# `-Wtainted-format` at link time: `rd_fun` drops a function and the rest of its unit when `nfobj`/`nvar`/`ntemp` exceeds remaining bytes

**Status:** open · **Severity:** correctness (missing `-Wtainted-format` diagnostics at link time) · **Found:** 2026-12-14 (review of `rd_fun`) · **Reported by:** Gemini 3.1 Pro (Antigravity)

## Summary
During link-time `-Wtainted-format` checking, `rd_fun` deserializes `f->nvar`, `f->nparam`, `f->ntemp`, and `f->nfobj` via `rd_n(r, limit)`, which checks `n <= (uint32_t)(r->end - r->p)` (`taint.c:2205`). Unlike serialized array counts, `nvar`/`nparam`/`ntemp`/`nfobj` are table bounds rather than lists stored in the remaining bytes of the record. When a function (such as one near the end of an object file) has more local objects or temporaries than bytes remaining in the `.tcc_taint` section, `rd_n` sets `r->bad = 1`, causing `rd_unit` to discard `f` and bail out of reading all subsequent functions, `tu.said`, and `tu.taken` entries in that translation unit.

## Reproducer
`/tmp/tinycc-review/taint_rd/a_stub.c` linked with `/tmp/tinycc-review/taint_rd/b_ok.c` (1 local array in `sink`) vs `b_drop.c` (150 local arrays `a0[1]..a149[1]` in `sink`):
```c
/* a_stub.c */
__attribute__((tainted_result, noinline)) char *my_source(void) { return "x"; }
extern void sink(const char *fmt);
extern void sink2(const char *fmt);
int main(void) { char *s = my_source(); sink(s); sink2(s); return 0; }
```
```c
/* b_drop.c (vs b_ok.c with only int a0[1];) */
__attribute__((format(printf, 1, 2))) int my_printf(const char *fmt, ...) { (void)fmt; return 0; }
void sink(const char *fmt) {
    int a0[1], a1[1], /* ... */ a149[1];
    (void)a0;
    my_printf(fmt);
}
void sink2(const char *fmt) { my_printf(fmt); }
```
Compiled and linked with `armv8m-tcc -ccompat -Wtainted-format -nostdlib`:
- Linking `a_stub.o b_ok.o`: emits **both** `-Wtainted-format` warnings (`b_ok.c:7` in `sink` and `b_ok.c:9` in `sink2`).
- Linking `a_stub.o b_drop.o`: emits **zero** `-Wtainted-format` warnings (`sink` and `sink2` are both silently skipped).

## Root cause
Pass: none (`-Wtainted-format` link checker). `source/ir/taint.c`:
- `rd_n` (`2202-2211`): rejects any `n > (uint32_t)(r->end - r->p)` by setting `r->bad = 1`.
- `rd_fun` (`2272-2273`): reads `f->nvar`, `f->nparam`, `f->ntemp`, and `f->nfobj` through `rd_n(r, 1 << 20)` / `rd_n(r, 1 << 24)`.
- `rd_unit` (`2403-2433`): stops the function loop on `r->bad` (`tf_free(f)`) and skips `tu.said` and `tu.taken` for the unit.

Missing condition: table sizes (`nvar`, `nparam`, `ntemp`, `nfobj`) are not byte-length-backed serialized arrays; they must be bounds-checked only against their type/safety limits (`rd_u` + upper limit), not `r->end - r->p`.

## Regression lock
none.

## Likely fix
In `rd_fun` (`taint.c:2272-2273`), read `nvar`, `nparam`, `ntemp`, and `nfobj` with `rd_u(r)` checked against their `1 << 20` / `1 << 24` limits rather than `rd_n`.

**Fix complexity:** S
