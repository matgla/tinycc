# -Wlifetime slot check: a local's address copied to a variable or stored: not followed, and not said

**Status:** open · **Severity:** correctness (false negative: leak, use after free) · **Found:** 2026-12-03 (manual review of tcc_ir_slot_check) · **Reported by:** claude-sonnet-5-5

## Summary

The prepass marks a local untracked (`c.untracked[x] = 1`) when its address goes anywhere but an owned out-parameter or a call
parameter marked outown/dropobj/keep/vmem/dropmem. `sc_escape_said` prints "is reached in a way the lifetime check does not
follow" only when `say` is set (an element at a non-variable index). For `p = &b`, `q = &b.buf`, `q = a`, a store of the
address, or a call that returns a pointer borrowing it, `say` is 0: the local is silently dropped from the check, although
docs/static_analysis_todo.md ("What the flow checks do not follow") and tests/ir_tests/test_yasc_strict_inventory.py want
every such case reported or said. The scalar case (`char *?owned p; ... &p`) is said: "the address of 'p' goes where it may be
written: the lifetime check does not follow 'p'".

## Reproducer

`out/p01.c` (leak, silent):

```c
void f(void)
{
  struct box b = undefined;
  b.buf = malloc(4);
  struct box *p = &b;
  p->n = 1;
}
```

`out/t05.c` (`char *?owned *q = &b.buf; *q = nullptr;` overwrites the owned member: leak), `out/t06.c` (`q = a; q[1] = nullptr;`
overwrites `a[1]`), `out/u05.c` (`struct box *p = id(&b)` with `struct box *borrows(b) id(struct box *b)`; `free(b.buf); use(p->buf);`
is a use after free: only "may be null" is said).

```
$ armv8m-tcc -ccompat -Wlifetime -c -O0 out/p01.c -o /dev/null      (same for t05, t06, at every -O)
(no output)
$ armv8m-tcc -ccompat -Wlifetime -c -O0 out/u05.c -o /dev/null
u05.c:18: warning: a pointer that may be null is passed as argument 1 of 'use', which is not '?'
```
Without the `p = &b` line, `p01` says `'b.buf' leaks: it still owns memory at the end of its scope`.

## Root cause

source/ir/lifetime.c: tcc_ir_slot_check lines 12625-12715: the ASSIGN/STORE/LEA/call cases that are not followed leave `say = 0`;
12714-12715 `if (escape) SC_ESCAPE(a, say)` marks the local untracked without a word.

## Likely fix

`say = 1` for every escape of a whole local's address except the documented quiet ones (a method's `self` argument), so the
local is said once ("'b' is reached in a way the lifetime check does not follow"), as for `a[i * 2]`. Better: when the address
goes to a view pointer variable, keep following the local and treat the view's reads as uses.

Missing condition: a followed local whose address is copied or stored where the check stops following it must be said, never silently dropped.

**Fix complexity:** S (say it) | L (follow it)
