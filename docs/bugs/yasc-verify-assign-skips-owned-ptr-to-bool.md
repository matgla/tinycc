# `yasc_verify_assign` skips `_Bool` (and non-pointer) targets when storing a fresh `owned` pointer result

**Status:** open · **Severity:** correctness (missing diagnostic; owned pointer silently leaked) · **Found:** 2026-12-16 (review of `yasc_verify_assign`) · **Reported by:** Antigravity, 2026-12-16

## Summary
Storing, returning, or passing a fresh `owned` pointer result (`YASC_FRESH`, e.g. `char *owned make_str(void)`) into a `_Bool` (`bool`) target is silently accepted with no diagnostic and leaks the owned pointer. For an `int owned(...)` handle, `yasc_verify_assign` emits `error: an owned result is stored in an int that owns nothing: it is never released`, whereas for a pointer it exits early at the `VT_PTR` check before reaching the `YASC_FRESH` leak check.

## Reproducer
`out/t_yasc_assign_bool.c` (`// diag: -Wlifetime`, verdict `o0`):
```c
// diag: -Wlifetime
#pragma yasc
#include <stdlib.h>
#include <stdbool.h>

char *owned make_str(void);
int owned(close_fd) open_fd(void);
void close_fd(drop int owned(close_fd) fd);

static bool leak_via_bool(void)
{
    return make_str(); // expect-error: never freed
}

static void take_bool(bool b) { (void)b; }

static void leak_bool_local_arg(void)
{
    bool b = make_str(); // expect-error: never freed
    (void)b;
    take_bool(make_str()); // expect-error: never freed
}

static bool leak_handle_via_bool(void)
{
    return open_fd(); // expect-error: never released
}
```
- Expected: errors on lines 12, 19, 21 (`never freed`) and 26 (`never released`).
- `tcc -O0` (with `-Wlifetime`): only emits line 26 (`error: an owned result is stored in an int that owns nothing: it is never released`); lines 12, 19, and 21 produce no diagnostic.

## Root cause
Pass: none (front end). `source/frontend/gen/type/assign_check.c:449` (`yasc_verify_assign`):
```c
if ((dt->t & VT_BTYPE) != VT_PTR || (vtop->type.t & VT_BTYPE) != VT_PTR)
    return;
```
Because `_Bool` accepts any pointer in C without `-Wint-conversion`, nothing else diagnoses the conversion, and the `YASC_FRESH` check at lines 486-487 is never reached.

Missing condition: `yasc_verify_assign` must still reject storing an un-lvalued `YASC_FRESH` owned pointer into any non-owned non-`YASC_UNCHECKED` destination (such as `_Bool`), matching the `type_is_handle` branch at lines 444-445.

## Regression lock
None.

## Likely fix
Before the early return at `assign_check.c:449`, if `(vtop->type.t & VT_BTYPE) == VT_PTR` and `!(sq & YASC_UNCHECKED) && (sq & YASC_FRESH) && !(vtop->r & VT_LVAL)`, emit `tcc_yasc_rule("an owned result is stored in a type that owns nothing: it is never freed")` (unless `yasc_argument && yasc_argument_c`, which calls `yasc_owned_to_unchecked(sq)`).

**Fix complexity:** S
