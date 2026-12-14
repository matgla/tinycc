# -Wlifetime: a pointer read through a view is followed only into a temp: `n = s->name; g = n;` and `g = id(s->name)` are silent

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-13 (Sonnet review of `tcc_ir_view_escape_check`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`g = s->name;` (s a view parameter) is reported. The same pointer copied to a local first (`char *n = s->name; g = n;`)
or given to a call whose result `borrows` from it (`g = id(s->name)`) escapes without a word.

## Reproducer
`out/v/load.c`, `tcc -Wlifetime -c` (judge `o0`; `out/h2.c`, `h3.c`, `h4.c`, `out/r/loadvar.c`, `loadarg.c` are parts of it):
```c
// diag: -Wlifetime
#pragma yasc
struct S
{
  char *name;
};
const char *?g;
const char *borrows(s) id(char *s);
void direct(struct S *s);
void direct(struct S *s)
{
  g = s->name; // expect-error: 's' is a view
}
void copy(struct S *s);
void copy(struct S *s)
{
  char *n = s->name;
  g = n; // expect-error: 's' is a view
}
void plain(char *p);
void plain(char *p)
{
  g = id(p); // expect-error: 'p' is a view
}
void member(struct S *s);
void member(struct S *s)
{
  g = id(s->name); // expect-error: 's' is a view
}
int main(void)
{
  return 0;
}
```
| line | 12 `g = s->name` | 18 `g = n` | 23 `g = id(p)` | 28 `g = id(s->name)` |
|---|---|---|---|---|
| expected | error | error | error | error |
| tcc -O0, -O1, -O2, -Os | error | **nothing** | error | **nothing** |

## Root cause
Pass: none (the IR lifetime check). source/ir/lifetime.c, read from the source. A load through a followed value is an
lvalue operand, for which `ve_value` gives 0; only one place makes up for it, and only for a temp destination:
- `n = s->name` is `V0 <-- T0***DEREF*** [LOAD]`. `tcc_ir_view_escape_check` line 10614 (`deref_ptr`) and `ve_block`
  line 10301 ask `lt_ptr_temp(dest)`, which is false for anything but a temp: `n` never enters `c.vars` and gets no bits.
- `id(s->name)` is `PARAM0[call_0] T0***DEREF***`. Line 10597 wants `irop_is_vreg_value(src1)` before it marks the call,
  and `ve_block` line 10206 takes `v1 & VE_SRC`, where `v1` is 0 for an lvalue.

Missing condition: a pointer loaded through a followed value carries that value's bits wherever it goes (temp, variable,
call argument).

Not the same: borrow-chain-call.md and the other "does not borrow" reports are about the owner set in `lt_instr`.

## Regression lock
none

## Likely fix
One helper for "the bits of this operand", which for an lvalue vreg that yields a pointer returns
`ve_vreg(address) & VE_SRC`, used at the load into a VAR (pointer-ness from the variable's type) and at FUNCPARAMVAL, in
the prepass and in `ve_block`.

**Fix complexity:** M
