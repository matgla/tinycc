# `aligned(N)` on a function parameter is silently ignored: `__alignof__(p)` gives 1 (clang gives 16; gcc rejects the declaration)

**Status:** open · **Severity:** correctness (wrong value vs the only accepting compiler; missing diagnostic vs gcc) · **Found:** 2026-12-13 (while fixing alignof-of-local-ignores-declared-alignment.md: deciding whether its fix's local branch should include VT_PARAM) · **Reported by:** qwen4-35b-iq4_xs

## Summary
`int f(char p __attribute__((aligned(16))))` with `__alignof__(p)` in the body: gcc rejects the declaration
("alignment may not be specified for 'p'"), clang accepts and gives 16, tcc accepts and gives 1 at every level.
The parameter's declared alignment never reaches the parameter's sym (verified: declarator.c:363-376 records only
`param_volatile` / `param_array`), so the `__alignof__` site -- which would honour a local's `a.aligned` -- has
nothing to read. Whether the attribute should be accepted at all is a diagnostic decision (gcc says no, clang says
yes); if it is accepted as clang does, the value must follow.

## Reproducer
```c
#include <stdio.h>
int f(char p __attribute__((aligned(16))));
int main(void) { return f((char)0); }
int f(char p __attribute__((aligned(16)))) { printf("%d\n", (int)__alignof__(p)); return 0; }
```

| | output |
|---|---|
| gcc -m32 | compile error: alignment may not be specified for 'p' |
| clang | `16` |
| tcc -O0, -O1, -O2, -Os (QEMU, mps2-an505) | `1` |

## Root cause
Pass: none (front end).
- source/frontend/gen/decl/declarator.c:295: each parameter's declarator is parsed with
  `type_decl(&pt, &ad1, ..., TYPE_PARAM)`; a post-name attribute reaches `parse_attribute(ad)` (declarator.c:1936),
  which writes `ad->a.aligned = exact_log2p1(n)` (attribute.c:740). Whether it lands in the parameter's `ad1.a`
  was not independently checked -- tcc accepts the declaration silently, so it is not rejected anywhere.
- source/frontend/gen/decl/declarator.c:363-376 (verified): the parameter's sym is pushed
  (`sym_push(n, &pt, VT_LOCAL | VT_LVAL, 0)`) and only `param_volatile` / `param_array` are recorded from the
  AttributeDef; `ad1.a` (with `aligned`) is never copied into `s->a`, so the sym carries no alignment.
- The `__alignof__` site (source/frontend/gen/expr/primary.c:543-547) consults a local's `sym->a.aligned`; a
  parameter value passes its VT_LOCAL check (VT_PARAM is outside VT_VALMASK), so it would honour the alignment if
  the sym carried it.
Missing condition: the parameter's sym must carry the declared alignment (if the attribute is accepted), and the
parse side must keep it in `ad1` up to declarator.c:363.

## Regression lock
none

## Likely fix
Decide the diagnostic first: gcc (and C++, and the C standard's parameter rules as gcc reads them) reject
alignment on a parameter; clang accepts it. If tcc keeps accepting it as clang does, copy the alignment into the
parameter's sym at declarator.c:363ff (`s->a.aligned = ad1.a.aligned` or `s->a = ad1.a` with the fields already
set there), and check what the IR-side parameter sym (source/ir/gen/params.c:579) and any placement need. If tcc
instead rejects it like gcc, this becomes a diagnostic test.

**Fix complexity:** S (value) / M (diagnostic decision)