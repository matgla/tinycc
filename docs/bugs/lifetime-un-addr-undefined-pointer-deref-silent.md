# `-Wlifetime` (`un_addr_insn`): `= undefined` variable read through a pointer (`int *p = &x; return *p;`) is silently accepted

**Status:** open · **Severity:** correctness (missing diagnostic: yasc enforced initialization) · **Found:** 2026-12-16 (review of `un_addr_insn`) · **Reported by:** Antigravity, 2026-12-16

## Summary
When a variable `x` is declared `= undefined` and its address is taken for a pointer variable or direct dereference (`int *p = &x; return *p;`), `un_addr_insn` sees `c->tuse[t] & 2` and calls `un_addr`. Because `un_addr` skips its warning whenever `var->yundef` is set and clears `c->u &= ~bit`, `x` is silently marked initialized and reading `*p` (or `x`) produces no error.

## Reproducer
`out/l3_un_addr.c` (judge verdict `o0`):
```c
// diag: -Wlifetime
#pragma yasc
void set_out(out int *p);
void maybe_out(?out int *p);
int read_in(int *p);
int f_undef_ptr_deref(void);
int f_undef_controls(void);

__attribute__((noinline)) int f_undef_ptr_deref(void)
{
  int x = undefined;
  int *p = &x;
  return *p; // expect-error: uninitialized
}
```
`armv8m-tcc -Wlifetime -c`:

| compiler / level | line 13 (`return *p;`) |
|---|---|
| expected | error (uninitialized read / address of `x` taken before set) |
| tcc -O0, -O1, -O2, -Os | nothing |

## Root cause
Pass: none (diagnostic, `-Wlifetime` on raw IR).
- `source/ir/lifetime.c:un_addr_insn` (line 7647): for `t = &x`, checks `(c->tuse[t] & (c->ir->un_vars[v].yundef ? 2 : ~(1 | 8)))` and calls `un_addr(c, bit, v, q->line_num)`.
- `source/ir/lifetime.c:un_addr` (lines 7500-7505): skips warning when `var->yundef` is set (`if (c->report && !var->silent && !var->yundef)`) and unconditionally clears `c->u &= ~bit; c->s |= bit;`.
- Thus `yundef` suppresses `un_addr` even when `&x` does NOT go to a yasc parameter (`tuse & 2` — pointer copy, dereference, etc.), while still marking `x` initialized.

Missing condition: taking the address of an `= undefined` variable for any use other than a yasc `out`/`?out`/`in`/`inout` parameter (or direct `*t = val` store) must report an uninitialized-address error (just like non-`undefined` variables) instead of silently marking the variable set.

## Regression lock
none

## Likely fix
In `un_addr_insn` line 7647-7648 (or in `un_addr`), when `var->yundef` is set and `c->tuse[t] & 2` (address escapes to a pointer variable, dereference load, or untracked target), emit an uninitialized-use error unless the address only reaches `out`/`?out`/`STORE` or is checked at `un_param_kind == 2`.

**Fix complexity:** S
