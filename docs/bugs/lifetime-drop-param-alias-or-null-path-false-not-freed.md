# -Wlifetime: members of a `drop struct T *b` parameter freed through a local alias (`p = b`) are reported "not freed when ... drops 'b'"; a maybe-null `drop struct T *?b` is reported on its null path

**Status:** open (partial: null path of `?` drop parameter fixed in `lt_exit`; `by_alias` still open) · **Severity:** correctness (checker false positive: false error on a correct program) · **Found:** 2026-12-11 (Sonnet review of `lt_exit`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The `drop` branch of `lt_exit`'s self-rule loop (source/ir/lifetime.c:5329-5331) reports every owned member of the
parameter that is still owned at the exit. Two correct shapes get it:

1. `struct box *p = b; free(p->buf); free(p->aux);` -- the frees go through a copy of the parameter; the member states
   of `b` are not touched, so both members are "not freed".
2. `void f(drop struct box *?b) { if (!b) return; free(b->buf); free(b->aux); }` and
   `void f(drop struct box *?b) { if (b) { free(b->buf); free(b->aux); } }` -- on the null path the parameter is null
   and there is nothing to drop, but that path's member states are checked as if `b` were non-null.

## Reproducer
`out/drop-param-alias-false-not-freed.c` (`// diag: -Wlifetime -Wno-missing-prototypes`, `#pragma yasc`; no host
compiler takes yasc, the program is correct):
```c
#pragma yasc
void free(drop void *?owned p);
struct box { char *?owned buf; char *?owned aux; int n; };
void by_param(drop struct box *b) { free(b->buf); free(b->aux); }            /* clean */
void by_alias(drop struct box *b) { struct box *p = b; free(p->buf); free(p->aux); }
void maybe_null(drop struct box *?b) { if (!b) return; free(b->buf); free(b->aux); }
```

| | diagnostics |
|---|---|
| expected | none |
| tcc -O0, -O1, -O2, -Os | `15: error: 'b->buf' is not freed when 'by_alias' returns, which drops 'b'` and the same for `'b->aux'`; `25: error: 'b->buf' is not freed when 'maybe_null' returns, which drops 'b'` and the same for `'b->aux'` (line 25 is the `return` of the null path) |

`out/f1.c` gives the `if (b) { ... }` form: both members "not freed when 'r2' returns" at the closing brace (line 13).
`out/e1.c` r3 (`if (b) free(b->buf);`) gets an extra `'b->buf' is not freed` for the null path. With `-ccompat` the
same lines are warnings.

## Root cause
Pass: none (the -Wlifetime check reads the raw IR; every level is the same).
lifetime.c:5313 and 5329 (lt_exit): `null` is computed from the member's own null bits
(`lt_maybe(c, v) && (c->cur[v] & LT_NULLBITS) == LT_N_NULL`), never from the base parameter `b`.
Missing condition: (a) a `?` drop parameter that is null on this path (its null state at the exit) owns nothing;
(b) a member reached through a local copy of the parameter is the parameter's member. Both read from the source, not
shown by a disabling run (the check has no pass gate).

## Regression lock
none

## Likely fix
(a) Skip the drop check when the base parameter is `?` and its null bits at this exit are `LT_N_NULL`. (b) Map member
paths of a plain copy of a parameter (`p = b`) to the parameter's paths, or say that the copy is not followed.

**Fix complexity:** M
