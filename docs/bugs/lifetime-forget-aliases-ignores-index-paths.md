# -Wlifetime: a store to `e->arr[j].b` does not forget a checked `e->arr[i].b` (or `e->arr[1].b`), so a possible null dereference is not reported

**Status:** closed (fixed in `source/ir/lifetime.c`: `lt_forget_aliases` forgets same-base paths with matching member token when either index is a variable and `pidx[p] != pidx[k]`; updated `other_element_stored` in `tests/ir_tests/test_lifetime_index.py` from `MEMBER_CLEAN` to `MEMBER_ERRORS`) · **Severity:** false negative (missing error, every level the same as -O0) · **Found:** 2026-12-09 (Sonnet review of `lt_forget_aliases`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
After `if (e->arr[i].b == nullptr) return;` a store `e->arr[j].b = nullptr;` (j may equal i) leaves `e->arr[i].b`
known non-null, so the dereference `e->arr[i].b[0] = 0` is accepted. The same happens with a constant element
checked and a variable element stored: `if (e->arr[1].b == nullptr) return; e->arr[i].b = nullptr; e->arr[1].b[0] = 0;`.
The same store through a different base (`g->arr[1].b = nullptr` with `e`, `g` two parameters) is handled: the error
is given.

## Reproducer
```c
#pragma yasc
// diag: -Wlifetime
typedef struct { char *?b; int n; } Cmd;
typedef struct { int k; Cmd arr[3]; } Ed;

void f(inout Ed *e, int i, int j);
void f(inout Ed *e, int i, int j)
{
  if (e->arr[i].b == nullptr) return;
  e->arr[j].b = nullptr;
  e->arr[i].b[0] = 0; // expect-error: 'e->arr[i].b' may be null where it is dereferenced
}
```

| | diagnostics |
|---|---|
| expected (the `// expect-error` line) | `11: error: 'e->arr[i].b' may be null where it is dereferenced` |
| tcc -O0, -O1, -O2, -Os (`-Wlifetime`) | nothing, rc 0 |

Judge verdict `o0`. Second program (pack out/a2.c): `arr[1]` checked, `arr[i]` stored, `arr[1].b[0]` dereferenced:
also nothing at every level (verdict `o0`). Control (out/a3.c): the store through another parameter `g->arr[1].b`
gives the error (verdict `same`).

## Root cause
Pass: none (the -Wlifetime check, source/ir/lifetime.c).
After a store to path k the transfer function (lifetime.c:4669-4671) calls `lt_forget(c, k, 0)` (forgets only paths
whose base is k), `lt_unlink` and `lt_forget_aliases(c, k)`. lt_forget_aliases (lifetime.c:2395-2410) skips every path
with the same base: the test at lifetime.c:2402 is `c->pbase[p] != b && c->poff[p] == off && tok == tok`. A
variable-index path (`lt_path_ix`, `pidx = ix`) and another index of the same array (`arr[j]`, or the constant-index
path `arr[1]` made by `lt_path`, `pidx = -1`) share the base `e`, so neither is ever forgotten; `pidx` is never
compared. (That the two paths share the base is read from lt_path/lt_path_ix, lifetime.c:2650-2720; that the offsets
of a constant-index and a variable-index path also differ is an inference, not checked in a dump.)

Missing condition: a store to an array element's member must forget the same member of every other element of that
array (same base) whose index may be equal: a different index variable, or a constant index against a variable one.

## Regression lock
none (tests/ir_tests/test_yasc_array_member_element.py has `var_other_index`, check i then dereference j, but no
store between).

## Likely fix
In lt_forget_aliases, for a path p with `pbase[p] == b`, `p != k`, the same member name, and `pidx[p] != pidx[k]`
where either is a variable index: forget it (lt_forget(c, nvars + p, 1)). Two constant-index paths of the same base
stay distinct (different offsets).

**Fix complexity:** M
