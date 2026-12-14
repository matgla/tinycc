# A const array makes its `__attribute__((section))` section writable; on a linker script with `.data AT > FLASH` it reads as zero

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `layout_sections`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
For an array, `const` sits on the element type, so `type->t & VT_CONSTANT` is false and the section gets `SHF_WRITE`.
The linker then treats it as a writable-data orphan: it goes after `.data` in RAM with its load image in FLASH, past
`__data_end__`, so the startup copy never copies it.

## Reproducer
```c
#include <stdio.h>
__attribute__((section("mytab"))) const int tab[4] = {11, 22, 33, 44};
__attribute__((noinline)) int get(const int *t, int i) { return t[i]; }
int main(void) {
  printf("%d\n", get(tab, 0));
  printf("%d\n", get(tab, 3));
  return 0;
}
```
`out/constscalar.c` (an array, despite the name), mps2-an505 script.

| build | output |
|---|---|
| hosts | `11 44` |
| tcc -O0 (judge, o0), -O1, -O2, -Os | `0 0` |

`out/orphro.c` (same array, read before and after a 20000-byte malloc fill): hosts `33 255 33`, tcc -O0 `0 255 0`.
`readelf -S` shows `mytab` as `WA`; arm-none-eabi-gcc marks it `A` and places it in FLASH.

## Root cause
source/frontend/gen/init/alloc.c:999-1001 (`decl_initializer_alloc`). Pass: none (front end, all levels).
Missing condition: the object is not const after stripping array types.

## Regression lock
none

## Likely fix
Walk `VT_ARRAY` types to the element type before testing `VT_CONSTANT` (as the `!sec` branch below does for pointer
arrays). Orphan placement is a separate matter: a read-only orphan still lands in RAM after `.bss` (layout_sections
keeps the previous region), where gcc's linker puts it in FLASH.

**Fix complexity:** S

## Second way


**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `sort_sections`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)
**Fix complexity:** S

## Summary
`const int a[4]` (or a const array of structs) in a named section gets flags `WA`; gcc gives `A`. A const scalar or
const struct is correct (`A`). The linker then treats the section as writable data: with the mps2-an505 script it is
placed in RAM after `.data` (`sort_sections`, the writable-orphan rule, source/obj/tccelf_layout.c:586), with its load
address in FLASH, outside `__data_start__..__data_end__`, so startup never copies it and the array reads as zero.

## Reproducer
out/const_array_section.c, judged `o0`:
```c
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
__attribute__((section("myro"), used)) const int r1[4] = {22, 23, 24, 25};
static void *keep[64];
__attribute__((noinline)) int sum(const volatile int *p, int n) { int s = 0; while (n--) s += *p++; return s; }
__attribute__((noinline)) void fill(int n) {
  int i; for (i = 0; i < n; i++) { keep[i] = malloc(256); if (!keep[i]) return; memset(keep[i], 0x01, 256); }
}
__attribute__((noinline)) void drop(int n) { int i; for (i = 0; i < n; i++) free(keep[i]); }
int main(void) {
  printf("%d\n", sum(r1, 4));
  fill(64);
  printf("%d\n", sum(r1, 4));
  drop(64);
  return 0;
}
```
| build | output |
|---|---|
| hosts | `94 94` |
| tcc -O0 (judge, o0) | `0 0` |
| tcc -O1, -O2, -Os | `0 0` (shown with the same array in `tccelf_layout__layout_sections/out/constscalar.c`) |

`out/d.c` is the same program (judged o0, same output). A const scalar or const struct in a named section gets `A`.
`armv8m-tcc -c` + `readelf -S`: `myro ... WA`.

## Root cause
Pass: none (front end, all levels). source/frontend/gen/init/alloc.c:999 (`decl_initializer_alloc`) tests
`!(type->t & VT_CONSTANT)`. For an array, `const` is on the element type, not on the array type, so the test passes and
sets `SHF_WRITE`. A few lines below, the default-section path walks `tp` down the array levels before testing the same bit.

Missing condition: the element type of an array (all levels) is not `const` before the named section is made writable.

## Regression lock
none

## Likely fix
Do the existing `tp` walk before line 999 and test `tp->t & VT_CONSTANT`.

## Second way


**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `ld_update_symbol_values`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`__attribute__((section("x"))) const int a[N]` gets a section with flags `WA` (gcc: `A`). A const scalar or const
struct gets `A`. Under the judge's mps2-an505 script the writable section is a writable orphan: the linker puts it in
RAM after `.data`, with its load address in FLASH, past `__data_end__`, so the startup copy never fills it and the
array reads as zero.

## Reproducer
`out/orphan.c`:
```c
#include <stdio.h>
__attribute__((section("mytable"))) const int table[8] = {11, 22, 33, 44, 55, 66, 77, 88};
int data[8] = {1, 2, 3, 4, 5, 6, 7, 8};
__attribute__((noinline)) int sum(const int *p, int n)
{ int s = 0; for (int i = 0; i < n; i++) s = s * 3 + p[i]; return s; }
int main(void) { printf("%d\n", sum(table, 8)); printf("%d\n", sum(data, 8)); return 0; }
```

| build | output |
|---|---|
| hosts | `54076 4916` |
| tcc -O0 (judge, o0) | `0 4916` |

`armv8m-tcc -c` + `readelf -S` of `section("sa") const int arr[2]`, `section("ss") const int sc`,
`section("st") const struct S cs`: `sa` is `WA`, `ss` and `st` are `A`; arm-none-eabi-gcc gives `A` for all three.
The same bug, every level -O0/-O1/-O2/-Os: `tccelf_layout__layout_sections/out/constscalar.c` prints `0 0` (hosts `11 44`).

A non-const array (`out/orphanw.c`) also prints 0, but that is the test script, not tcc: GNU ld with the same script
also places a writable orphan (`rwset`) at 0x80000000 outside `__data_start__..__data_end__` (seen in its section and
program headers), and boot.S copies only that range.

## Root cause
Pass: none (front end, all levels). source/frontend/gen/init/alloc.c:999-1001 (`decl_initializer_alloc`): the named
section gets `SHF_WRITE` when `!(type->t & VT_CONSTANT)`. For an array, `const` is on the element type, so the test
passes. The `!sec` branch right below walks the array levels (`tp`) before its `VT_CONSTANT` test.
ld_update_symbol_values only follows from this: `__data_end__` (first pass, lines 984-1002) correctly ends at the
`.data` inputs; the orphan lies past it.

Missing condition: the element type of an array (all levels) is not `const` before the named section is made writable.

## Regression lock
none

## Likely fix
Walk `VT_ARRAY` levels to the element type before testing `VT_CONSTANT` at alloc.c:999 (mind the
`while ((tp->t & (VT_BTYPE | VT_ARRAY)) == (VT_PTR | VT_ARRAY))` form used below).

**Fix complexity:** S
