# A yasc `alias` that drops the target's `?` is accepted, and importers dereference the null result unchecked

**Status:** open · **Severity:** correctness (missing diagnostic, safety check bypassed) · **Found:** 2026-12-13 (Sonnet review of `yasc_alias_decl`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The types of an alias and its function target are compared with `is_compatible_types`, which does not look at `?`.
A redeclaration with the same difference is an error. In the declaring unit the target's contract still applies,
but an importer sees the alias as written: a non-null result.

## Reproducer
`out/nm.yc` (module):

```c
module nm;
export public {
  struct S { int v; };
  typedef struct S S;
  void release(drop S *?owned p);
  S *?owned(release) find(int k);
  alias S *owned(release) f2(int k) = find;   /* accepted */
}
void release(drop S *?owned p) { unsafe_suppress(leak, p); }
S *?owned(release) find(int k) { unused(k); return nullptr; }
```

`out/nu.yc` (importer), `-Wlifetime`:

```c
#pragma yasc
import nm *;
int get(int k) { S *owned(release) p = f2(k); int v = p->v; release(move(p)); return v; }
```

| build | result |
|---|---|
| `nu.yc` (`f2`) | compiles, no diagnostic: null dereference |
| `out/nuc.yc` (same, calls `find`) | error: `a pointer that may be null is stored in 'p', which is not '?'` |
| `out/nul.yc` (the alias line alone, expects an error), -O0 and up | no diagnostic (judge: o0) |

Control: a second prototype `void *owned(release) find(int k);` after the `?owned` one gives
`'find' is declared again with another yasc contract: the result differs in ?` (`out/red.yc`).

## Root cause
`source/frontend/gen/decl/module.c:yasc_alias_decl`, lines 2874, 2883 and 2891: only C type compatibility is
tested. The yasc contract comparison that a redeclaration gets is not run. The documentation
(`docs/yasc_modules.md`, "Aliases") says both types must agree "as a redeclaration's must".

Missing condition: the alias's yasc contract (`?` on result and parameters) must agree with the target's.

## Regression lock
None.

## Likely fix
Run the redeclaration's contract comparison between `type` and `s->type` (per argument when there is a list).

**Fix complexity:** M
