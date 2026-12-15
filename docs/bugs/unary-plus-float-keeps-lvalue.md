# Unary `+` on a floating expression stays an lvalue and keeps `const`: `+a = 5.0f` accepted, `__typeof__(+cf)` warns read-only

**Status:** open · **Severity:** correctness (accepts invalid code / spurious read-only diagnostic, every level) · **Found:** 2026-12-14 (review of `unary`) · **Reported by:** Gemini 3.1 Pro (Antigravity)

## Summary
In `unary`, `case '+':` skips `gen_op('+')` whenever `is_float(vtop->type.t)` is true so that signed `-0.0` is preserved, leaving the operand's `SValue` untouched on `vtop`. Consequently, unary `+` on a floating operand preserves `VT_LVAL` and top-level qualifiers (`const`): assignments like `+a = 5.0f;` and address-of `&(+a)` compile without error, and assigning to a variable declared with `__typeof__(+cf)` emits a spurious `warning: assignment of read-only location`.

## Reproducer
Accepts invalid (`/tmp/tinycc-review/unary/plus1.c`):
```c
void f(float a) {
    +a = 5.0f;
    float *p = &(+a);
    (void)p;
}
```
- `gcc -fsyntax-only` and `clang -fsyntax-only`: reject both lines (`lvalue required as left operand of assignment` / `expression is not assignable`, `lvalue required as unary '&' operand` / `cannot take the address of an rvalue`).
- `armv8m-tcc -ccompat -O0 -c`: compiles with `rc=0` and zero diagnostics.

Spurious read-only diagnostic (`/tmp/tinycc-review/unary/plus_qual.c`):
```c
int main(void) {
    const float cf = 1.0f;
    __typeof__(+cf) y = 2.0f;
    y = 3.0f;
    return (int)y;
}
```
- `gcc -c` and `clang -c`: `rc=0`, no warnings.
- `armv8m-tcc -ccompat -O0 -c` and `-O2 -c`: emits `warning: assignment of read-only location` on `y = 3.0f;`.

## Root cause
Pass: none (front end). `source/frontend/gen/expr/unary.c`, `unary`, lines 1428-1439 (`case '+':`):
```c
if (!is_float(vtop->type.t))
{
  vpushi_of(vtop->type.t, 0);
  gen_op('+');
}
```
For floating operands (`float`, `double`, `_Complex float`/`double`), no lvalue-to-rvalue conversion or qualifier stripping is performed, leaving `vtop->r & VT_LVAL` and `vtop->type.t & (VT_CONSTANT | VT_VOLATILE)` intact. (Distinct from `neg-plus-float-vector-half-lose-signed-zero.md`, which covers `-0.0` loss on floating vectors and `_Float16`.)

Missing condition: unary `+` must yield an unqualified rvalue on all types (convert lvalue to rvalue and strip qualifiers without arithmetic that would drop `-0.0`).

## Regression lock
none.

## Likely fix
On the floating branch of `case '+':` in `unary` (`unary.c:1433`), materialize lvalues (`if (vtop->r & VT_LVAL) gv(RC_TYPE(vtop->type.t));`) and strip top-level type qualifiers (`vtop->type.t &= ~(VT_CONSTANT | VT_VOLATILE);`).

**Fix complexity:** S
