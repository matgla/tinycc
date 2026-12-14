# yasc: a parameter array bound that is one constant name (`int a[N]`, enum or global) is rejected as "'N' undeclared"

**Status:** open · **Severity:** correctness (valid program rejected) · **Found:** 2026-12-09 (Sonnet review of `param_list_has` / `param_bounds_apply`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
In a yasc unit (`#pragma yasc`, not C-in-yasc), a parameter array whose bound is a single identifier is treated as a
"size is another parameter, maybe declared later" bound and deferred. If the identifier is not a parameter, but an
enum constant or a global, the deferral is never undone and the end of the list reports "'N' undeclared".
A bound that is not a lone identifier (`N + 0`) works.

## Reproducer
`out/g6.c` (stated output `7`; the judge: "error", tcc fails to compile it) and the 3-line `out/g5.c`:
```c
#pragma yasc
enum { N = 3 };
int sum(int *view a[N], int k) { return k; }
```
| compiler | result |
|---|---|
| hosts | none (yasc) |
| tcc -O0, -O1, -O2, -Os | `g5.c:3: error: 'N' undeclared` |

g6.c (`int a[N]`, enum N) fails the same way at every level, and so does a global (`int n = 3; int sum(int *view a[n], int k)`, out/g3.c, out/g1.c). A bound that is not a lone identifier (`a[n + 0]`, out/g4.c) compiles.

## Root cause
Pass: none (front end). source/frontend/gen/decl/declarator.c, in `post_type` at line 564: `bt && yasc && !pp_in_c() && !param_list_has(bt)` sets
`param_note.deferred = 1` for any lone identifier that is not an earlier parameter, without looking it up
(`sym_find(bt)`).  `param_bounds_apply` line 178-179 then reports `'%s' undeclared` for a deferred name no parameter
has, though line 180's comment says a global or macro value needs no check.

## Regression lock
none

## Likely fix
Missing condition: a bound identifier may be deferred only if no ordinary object/enumerator of that name is visible, or `param_bounds_apply` must skip (not error) a deferred name that `sym_find` resolves to a non-parameter.

**Fix complexity:** S
