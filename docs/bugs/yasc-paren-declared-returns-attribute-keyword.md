# yasc: a declarator `(* __attribute__((x)) name)` is named `__attribute__`, so an umbrella's C header loses it

**Status:** open · **Severity:** correctness (wrong generated C header of an umbrella module) · **Found:** 2026-12-10 (Sonnet review of `yasc_paren_declared`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`yasc_paren_declared` returns the first identifier inside `(*...)` that is not a pointer qualifier or a yasc word.
A GNU attribute after the `*` (`int (* __attribute__((unused)) cb)(int);`, valid GNU C) is such an identifier, so the
piece is recorded under the name `__attribute__` instead of `cb`. An umbrella module that re-exports `cb`
(`import p: cb;`) then finds no piece of that name, and its -fmodule-header C header silently lacks `cb`.

## Reproducer
Two modules (the judge cannot run this: it needs two units and -fmodule-header; the single-file out/a1.c gives
`missed`). Pack files: out/m1/p_attr.yc (with the attribute), out/m1_keep/p.yc (without), out/m1/u.yc.
```
// p.yc
module p export public {
  int zzz(void);
  int (* __attribute__((unused)) cb)(int);
  int yyy(void);
}
int zzz(void){return 1;}
int yyy(void){return 2;}
int (*cb)(int);
// u.yc
module u export public {
  import p: cb;
}
```
`armv8m-tcc -fno-pic -mno-sb-relative-got -fmodule-dir=ifc -fmodule-header=hdr -c p.yc -o p.o`, then the same for u.yc.

| p.yc declares | hdr/u.h, C part (`#else` .. `#endif`) |
|---|---|
| `int (* cb)(int);` | `extern int(* cb) (int);` |
| `int (* __attribute__((unused)) cb)(int);` | empty: `cb` missing |

gcc -fsyntax-only -Wall accepts `int (* __attribute__((unused)) cb)(int);`.

## Root cause
Pass: none (front end, module interface / C header writer).
source/frontend/gen/decl/module.c:4126-4130 (`yasc_paren_declared`): `t >= TOK_UIDENT && !yasc_ptr_qual(t)` and
not `yasc_paren_word(t)` returns `t`; `__attribute__` passes that test. yasc_piece_declared (4173 `paren = ...`,
4209 `fn = paren`) records it as the piece's name, so the umbrella's name list `cb` matches no piece. (That the
recorded name is `__attribute__` is read from the code; the run shows only that `cb` is lost.)
Missing condition: a GNU attribute (`__attribute__`/`__attribute` and its `((...))`) between `*` and the name is
skipped like a qualifier.

## Regression lock
none.

## Likely fix
In the loop of yasc_paren_declared skip TOK_ATTRIBUTE1/TOK_ATTRIBUTE2 together with its parenthesised argument list,
as is done for `@(...)`.

**Fix complexity:** S
