# `cast<as(int owned(...))>(plain_int)` manufactures an owned handle without `unsafe(...)`

**Status:** open · **Severity:** correctness (missing diagnostic; forged ownership) · **Found:** 2026-12-16 (review of `yc_need` / `yc_apply`) · **Reported by:** Antigravity, 2026-12-16

## Summary
Casting a plain `int` (or `int view`) to `int owned(close_h)` via `cast<as(int owned(close_h))>(x + 1)` silently manufactures an owned handle without `unsafe(...)` and without any `-Wunchecked` diagnostic. When the operand is a local variable (`cast<as(int owned(close_h))>(x)`), the resulting `SValue` keeps `vtop->r & VT_LVAL` with `s->type.ref != vtop->type.ref`, causing `yasc_verify_move` to emit a spurious `"ownership moves out of a member or through a pointer here: write move(...)"` error instead of rejecting the un-owned source.

## Reproducer
1. `out/t_yasc_cast_handle_rval.c` (`// diag: -Wlifetime`, verdict `o0`):
```c
// diag: -Wlifetime
#pragma yasc

void close_h(drop int owned(close_h) fd);

static void test_h_rval(int x)
{
    int owned(close_h) fd = cast<as(int owned(close_h))>(x + 1); // expect-error: owns nothing
    close_h(fd);
}

int main(void) { test_h_rval(3); return 0; }
```
- `tcc -O0`: compiles with zero diagnostics.

2. `out/t_yasc_cast_handle.c` (`// diag: -Wlifetime`, verdict `o0`):
`return cast<as(int owned(close))>(x);` emits `error: ownership moves out of a member or through a pointer here: write move(...)`.

## Root cause
Pass: none (front end). `source/frontend/gen/type/yasc_cast.c:759` (`yc_apply`) only calls `yc_yasc_quals` when `yc_is_ptr(&dt) && yc_is_ptr(&s)`, and `yc_yasc_quals:458` explicitly skips `type_is_handle(t)`. Meanwhile `yc_need` treats `int` and `int owned(...)` identically via `yc_is_int`, and after `gen_cast(&dt)` the result already has `YASC_OWNED`, bypassing `yasc_verify_assign`'s owned-handle check.

Missing condition: `yc_apply:759` and `yc_yasc_quals` must also enforce yasc ownership/nullability checks when `type_is_handle(&dt) || type_is_handle(&s)` (requiring `unsafe(...)` when a plain `int` or `int view` becomes `int owned(...)`, or when dropping `YASC_MAYBE` on a handle).

## Regression lock
None.

## Likely fix
In `yasc_cast.c:759`, call `yc_yasc_quals(&s, &dt)` when `(yc_is_ptr(&dt) && yc_is_ptr(&s)) || type_is_handle(&dt) || type_is_handle(&s)`, and in `yc_yasc_quals` handle `type_is_handle(t)` by warning under `warn_unchecked` when `(dq & YASC_OWNED) && !(sq & YASC_OWNED)` (unless `yc_const_operand()`), `(sq & YASC_MAYBE) && !(dq & YASC_MAYBE)`, or `!(dq & YASC_OWNED) && (sq & YASC_OWNED)`.

**Fix complexity:** S
