# -Wlifetime: a `drop` parameter's owned member inside a nested struct (`o->in.aux`) is not checked at return

**Status:** closed (fixed in `source/ir/lifetime.c`: `lt_add_drop_members` recursively registers owned members of nested structs in `ir->lt_dmembers` with dotted `ntok`, and `lt_path` uses `m->ntok`) · **Severity:** correctness (false negative: missing error, leak) · **Found:** 2026-12-11 (Sonnet review of `lt_exit`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`lt_exit`'s self-rule loop (source/ir/lifetime.c:5293-5332) skips every member path whose base `pbase[k]` is not a
plain variable (`b >= c->nvars`, line 5296). A nested member `o->in.aux` of `struct outer { struct box in; ... }` has
the path `o->in` as its base, so the rule "a `drop` parameter must release every owned member" is applied to `o->top`
but never to `o->in.buf` / `o->in.aux`.

## Reproducer
`out/nested-drop-member-not-checked.c` (`// diag: -Wlifetime -Wno-missing-prototypes`, `#pragma yasc`):
```c
#pragma yasc
void free(drop void *?owned p);
struct box { char *?owned buf; char *?owned aux; int n; };
struct outer { struct box in; char *?owned top; };
void wipe(drop struct outer *o)  { free(o->top); free(o->in.buf); }  /* o->in.aux never freed */
void wipe2(drop struct outer *o) { free(o->top); }                   /* o->in.buf, o->in.aux never freed */
```

| | diagnostics |
|---|---|
| expected | `11: error: 'o->in.aux' is not freed when 'wipe' returns, which drops 'o'`; `15: error: 'o->in.buf' is not freed when 'wipe2' returns, which drops 'o'` (and `o->in.aux`) |
| tcc -O0, -O1, -O2, -Os | nothing |

`out/b1.c` d4 is the same shape (silent). A direct member left unfreed in the same kind of function is reported
(`out/b1.c` d1/d2: `'b->aux' is not freed when 'd1' returns, which drops 'b'`).

## Root cause
Pass: none (the -Wlifetime check, every level the same).
lifetime.c:5296 (lt_exit): `b < 0 || b >= c->nvars` -> `continue`: only paths whose base is a variable are considered;
the `lt_selfp` lookup (5299-5301) also needs the base variable's vreg. Read from the source (no pass gate).
Missing condition: a nested path's outermost variable base decides the rule.

## Regression lock
none

## Likely fix
Walk `pbase` to the outermost variable base (while it is >= nvars) and use that variable's `lt_selfp` record and
`drop` flag.

**Fix complexity:** M
