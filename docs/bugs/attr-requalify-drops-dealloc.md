# `__attribute__((malloc))` on a declaration with `owned(dealloc)` drops the deallocator

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-11 (Sonnet review of `attr_requalify`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
In a yasc unit, `attr_apply_pointer_facts` requalifies the result pointer of a function declared with
`__attribute__((malloc))` through `attr_requalify`. `attr_requalify` looks up a new shared pointer node with
`sym_pointer_node_q`, which passes `borrows = -1`, so the old node's `vreg` (the dealloc token of `owned(fclose)`,
or a `borrows(...)` source) is lost. With no `malloc(dealloc, i)` argument nothing puts it back, and passing the
result to the wrong deallocator is no longer diagnosed.

## Reproducer
```c
// diag: -Wlifetime
#pragma yasc
typedef struct FILE FILE;
void free(drop void *?owned p);
int fclose(drop FILE *owned(fclose) f);
FILE *?owned(fclose) mk(void) __attribute__((malloc));
FILE *?owned(fclose) mk2(void);

static __attribute__((noinline)) void f1(void)
{
  free(mk2()); // expect-error: released by fclose
}
static __attribute__((noinline)) void f2(void)
{
  free(mk()); // expect-error: released by fclose
}
int main(void) { f1(); f2(); return 0; }
```

| | diagnostics |
|---|---|
| expected (stated) | line 11 and line 15: "a pointer released by fclose is passed to free" |
| tcc (every level; front end) | line 11 only; line 15 gets nothing |
| tcc, same program without `__attribute__((malloc))` | lines 11 and 15 |

Judge verdict `o0` (out/attr_requalify_drops_dealloc.c). Removing only the attribute from `mk` restores the line 15
diagnostic (checked with `armv8m-tcc -Wlifetime -c`).

## Root cause
Pass: none (front end, declaration attributes).
- source/frontend/gen/decl/attribute.c:944-947 `attr_requalify`:
  `ptr->ref = sym_pointer_node_q(&ptr->ref->type, (type_yasc(ptr) & ~YASC_UNCHECKED) | add);`
- source/frontend/gen/sym/symtab.c:706-709: `sym_pointer_node_q` calls `sym_pointer_node_b(type, yasc, -1)`; the
  node's `vreg` holds the dealloc token / borrows source (symtab.c:734 `s->vreg = borrows`).
- Caller: attribute.c:1002 (result of a `malloc` function); the token is set again only at 1004-1005 when
  `ad->attr_dealloc` is present. The same call at 1019 (deallocator parameter) is followed by a
  `sym_pointer_node_b` with the token, so it is not affected; 972 (member facts) also drops `vreg`.

Missing condition: requalifying a pointer node must keep the old node's `vreg` (dealloc token / borrows) and change
only the yasc bits.

## Regression lock
none

## Likely fix
`ptr->ref = sym_pointer_node_b(&ptr->ref->type, newq, ptr->ref->vreg);` in `attr_requalify`. Separate question
(inference, not shown by a program): the 1002 and 1019 callers do not test `type_yasc(...) & YASC_UNCHECKED`
(only `attr_apply_member_facts`, line 971, does), so a declared `view` result is requalified to `owned` by
`malloc`.

**Fix complexity:** S
