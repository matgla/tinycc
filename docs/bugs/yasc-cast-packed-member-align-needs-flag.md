# `cast<align(N)>(&packed->member)` is rejected unless `-Waddress-of-packed-member` is on

**Status:** open · **Severity:** correctness (valid program rejected; error depends on warning flag) · **Found:** 2026-12-16 (review of `yc_need`) · **Reported by:** Antigravity, 2026-12-16

## Summary
Taking the address of a member of a `__attribute__((packed))` struct and writing `cast<align(4)>(&pk->x)` (or `cast<ptr(T *), align>(&pk->x)`) fails under default compiler flags with `error: cast<>: align is not needed: the operand is already 4-aligned`, because `-Waddress-of-packed-member` is off by default and `unary.c` only tracks `packed_member_last` / `vtop->packed_addr` when that warning is enabled. With `-Waddress-of-packed-member` enabled, the same program builds and runs. (Exact parallel of `docs/bugs/yasc-cast-align-member-needs-wcast-align.md`.)

## Reproducer
`out/t_yasc_cast_packed_align.c` (default flags, verdict `error`) vs `out/t_yasc_cast_packed_align_flag.c` (`// flags: -Waddress-of-packed-member`, verdict `same`):
```c
#pragma yasc
#include <stdio.h>

struct __attribute__((packed)) P { char c; int x; };

static __attribute__((noinline)) int read_packed_x(struct P *pk)
{
    int *p = cast<align(4)>(&pk->x);
    return *p;
}

int main(void)
{
    _Alignas(4) char buf[8] = { 0 };
    struct P *pk = cast<ptr(struct P *)>(buf + 3);
    pk->x = 77;
    printf("%d\n", read_packed_x(pk));
    return 0;
}
// expect: 77
```
- `tcc -O0` (default flags): `error: cast<>: align is not needed: the operand is already 4-aligned`.
- `tcc` with `// flags: -Waddress-of-packed-member`: compiles at every `-O` level and prints `77`.

## Root cause
Pass: none (front end). `source/frontend/gen/expr/unary.c:1109` (`packed_member_note`), `:859`, and `:1454` (`vtop->packed_addr`) are gated on `tcc_warn_wanted(warn_address_of_packed_member)`. When the warning flag is off, `vtop->packed_addr` remains `0`, so `yc_need:294` and `yc_known_align:209` treat `&pk->x` as having natural alignment (4) and `yc_apply:725` rejects `cast<align(4)>`.

Missing condition: `unary.c` must record `packed_member_last` and `vtop->packed_addr` whenever `tcc_warn_wanted(warn_address_of_packed_member) || tcc_state->yasc`.

## Regression lock
None.

## Likely fix
Gate `packed_member_note` (`unary.c:1109`), the nested-member propagation (`unary.c:859`), and `vtop->packed_addr` (`unary.c:1454`) on `tcc_warn_wanted(warn_address_of_packed_member) || tcc_state->yasc` (while keeping the warning emission in `packed_conversion_check` gated on `tcc_warn_wanted(warn_address_of_packed_member)`).

**Fix complexity:** S
