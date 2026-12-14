# yasc: a member's non-null fact is lost when the callee that re-checks it is inlined

## Repro

```c
/* in1.yc */
typedef struct { bool visible; } Fm;
typedef struct { Fm *?owned fm; int n; } Ed;
void toggle(inout Fm *?f);
void toggle(inout Fm *?f) {
  if (f) {
    f->visible = !f->visible;
  }
}
int show(inout Ed *e);
int show(inout Ed *e) {
  if (!e->fm) {
    return 0;
  }
  toggle(e->fm);
  if (e->fm->visible) {
    e->n = 1;
  }
  return e->n;
}
```

| | `in1.yc` | with `__attribute__((noinline))` on `toggle` |
|---|---|---|
| `-fsyntax-only`, `-O0` | accepted | accepted |
| `-O1`, `-O2`, `-Os` | `in1.yc:15: error: 'e->fm' may be null where it is dereferenced` | accepted |

`e->fm` is checked on line 11 and nothing assigns it after that. `toggle`
takes it as `*?` and tests it again. My guess, not traced: inlined, the null
branch of `toggle`'s own `if (f)` reaches the code after the call and is taken
for a state of `e->fm`, although line 11 has ruled that branch out.

## Expected

The same result at every level, and here no error.

## Related

The same kind of fault as the one `9c2d57c19b` fixes (a diagnostic that depends
on inlining). That fix is in the compiler used here and does not cover this.

## Found

2026-12-02, compiling yasvi's yasc port as one translation unit: 0 errors at
-O0, 2 at -O1, 3 at -O2. Two are this one (`editor.yc`,
`file_manager_toggle_visibility(editor->file_manager)` and a second site). The
third, at -O2, is not reduced and may be another fault: `writing through 'data',
which may hold a read-only value (a const one was stored in it)`, reported at
line 965 of `editor.yc` in one build and of `indent.yc`, which has no such line,
in the other -- so the file name in it is wrong at least once.

tinycc `188cd69702` + `9c2d57c19b` + the uncommitted `method.c` (`bool (*f)()`
member) and `lifetime.c` (`?out`) fixes, in the board-model image `yasvi-2`.
The port as separate files is not affected.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: Cause not isolated: the yasc null analysis on inlined bodies merges the callee null branch as reachable; needs a reduction, then a fix in the inliner plus null-fact analysis (borrow/lifetime code) so facts from before the call survive inlining.)
