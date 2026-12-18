# `-Wconversion` false-warns on local initializations from comparisons, `& C`, and narrow arithmetic

**Status:** open · **Severity:** wrong diagnostic (false `-Wconversion` warning) · **Found:** 2026-12-16 (review of `fe_check_conversion`) · **Reported by:** Antigravity, 2026-12-16

## Summary
Local variable initializations `signed char cmp_ok = (a < b);`, `unsigned char and_ok = (unsigned int)a & 0x7fU;`, and `unsigned char add_ok = uc1 + uc2;` emit false `-Wconversion` warnings, while identical assignments (`cmp_asg = (a < b);`, `and_asg = (unsigned int)a & 0x7fU;`, `add_asg = uc1 + uc2;`) are silent.

## Reproducer
`out/fe_check_conversion_init_narrow.c` (`// diag: -Wconversion`):
```c
// diag: -Wconversion
void test(int a, int b, unsigned char uc1, unsigned char uc2)
{
    signed char cmp_ok = (a < b);
    unsigned char and_ok = (unsigned int)a & 0x7fU;
    unsigned char add_ok = uc1 + uc2;
    (void)cmp_ok; (void)and_ok; (void)add_ok;
}
```
| compiler | lines 4-6 |
|---|---|
| gcc -m32 -Wconversion | silent |
| clang -m32 -Wconversion | silent |
| armv8m-tcc -O0/-O1/-O2/-Os -Wconversion | warns on all three (`conversion from 'int' to 'signed char' may change value`, `'unsigned int' to 'unsigned char'`, `'int' to 'unsigned char'`; judge verdict: `o0`) |

## Root cause
Pass: none (front end, `-Wconversion`). When initializing a local variable, `source/frontend/gen/init/initializer.c:init_putv` evaluates the initializer expression on `vstack` (where `fe_narrow_end` / `fe_narrow_note_bool` records `r->at = vtop`), then pushes the destination variable (`vset` at line 1418) and calls `vswap()` (line 1437) before `vstore()` -> `verify_assign_cast()` -> `fe_check_conversion()`. Moving the source `SValue` up by one stack slot invalidates `n->at == at` in `fe_narrow_find_at` (`source/frontend/gen/op/op.c:572`), so `fe_narrow_fits` returns 0 (and `a < b` has already been materialized from `VT_CMP` to a register with its bool fact stored in `fe_narrow`).

Missing condition: `fe_narrow` records on `vtop` must survive `vswap()` in `init_putv` (or be updated/relocated when `vswap` swaps `vstack` slots), so `fe_narrow_fits` finds them in `fe_check_conversion`.

## Regression lock
none

## Likely fix
Update `fe_narrow` slot pointers (`at == vtop` <-> `vtop - 1`) in `vswap()` (or call a helper `fe_narrow_swap()` before/after `vswap()` in `init_putv`).

**Fix complexity:** S
