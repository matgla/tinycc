# A static function or object named only by a yasc default argument is pruned at -O1 and up: undefined symbol at link

**Status:** open · **Severity:** correctness (valid program fails to link at -O1/-O2/-Os, fine at -O0) · **Found:** 2026-12-10 (Sonnet review of `yasc_default_param`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A yasc default argument may be the address of a static function or object
(docs/yasc_default_args.md). The default is evaluated once where it is written
(yasc_default_param, under DATA_ONLY_WANTED) and copied into each call by
yasc_default_push. Nothing marks the symbol as used, so the unused-static pruning
(prune_unused_statics, -fdrop-unused-statics, on from -O1) finds no reference in any
scanned body, drops the static, and the call's relocation is left against an undefined symbol.

## Reproducer
```c
#pragma yasc
#include <stdio.h>
static int tgt(int x) { return x * 3; }
__attribute__((noinline)) int run(int (*fp)(int) = tgt, int v = 4)
{
  return fp(v);
}
int main(void)
{
  printf("%d\n", run());
  return 0;
}
// expect: 12
```

| build | result |
|---|---|
| stated output (`// expect`) | `12` |
| tcc -O0 | `12` |
| tcc -O1 / -O2 / -Os | `tcc: error: undefined symbol 'tgt'` (link) |
| tcc -O1 with `-fno-drop-unused-statics` | `12` |

The same for static objects: out/p4.c (`static int tab[3]`, `static const char msg[]`,
`int run(int *p = &tab[1], const char *m = msg)`) gives `undefined symbol 'tab'` and `'msg'` at
-O1/-O2/-Os; out/p1.c (`int *p = &arr[2]` with `static int arr[4]`) and out/p2.c (a `= tgt`
default among others) also fail to compile at -O1 and up. Judge verdict for p1-p4: `hit`.

## Root cause
Pass: none (front end: the unused-static pruning, `-fdrop-unused-statics`, enabled at -O1 in
source/driver/libtcc.c:5325). Disabling it alone makes -O1 right (table above).

source/frontend/gen/decl/default_arg.c: yasc_default_param stores the default
(line 109, `(*pd)->d[idx].sv = *vtop`) without marking its symbol used; yasc_default_push
(line 257, `vpushv(&a->sv)`) later puts it into a caller's code. prune_unused_statics
(source/frontend/gen/inline/emit.c:955) roots a static only through `sym->a.used` or a
reference in a deferred body's tokens; the default lives in a declaration, so the static is
not live and is dropped. (That no other mark keeps it is inferred from the roots at
emit.c:975-1009 and the -fno-drop-unused-statics run.)

Missing condition: a default argument that names a static symbol must make that symbol live for the pruner.

## Regression lock
none (out/p3.c, out/p4.c of the review).

## Likely fix
In yasc_default_param, when the stored value has VT_SYM and the symbol is not the marker,
set `sym->a.used` (as other address-taking paths do); or do it in yasc_default_push, at the
call, so an uncalled default does not keep a static alive.

**Fix complexity:** S
