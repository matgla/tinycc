# TCC_IR_SAVE writes a const table of addresses as zero bytes: the IR file compiled back loads `*t[1]` from address 0

**Status:** open · **Severity:** correctness (IR file round trip gives wrong code, -O1 up) · **Found:** 2026-12-10 (Sonnet review of `tir_write_inits`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`tir_write_inits` writes the bytes of every data object the function uses as `.init NAME { ... }`, and the
declaration it writes for a static is `static T NAME __attribute__((used)) = {0};`. Where the object holds addresses
(relocations), the bytes are the zero addends: the writer only adds a comment `/* tir: t holds addresses: they are
not written */`, and does not count it among the "things it cannot write" (`tir: f: N things`). Compiled back, the
file's unit really has a const object of zeros, so `global_init` (`tcc_ir_opt_global_init_prop`) folds a load of a
pointer out of it to 0. The documented promise (docs/ir_checks.md: "compiling that file again gives the same machine
code") breaks silently: the round trip reports `differs`, not `unwritten`, and the code dereferences NULL.

## Reproducer
```c
// judge: tir
#include <stdio.h>
static int a = 5, b = 6;
static int *const t[2] = {&a, &b};
__attribute__((noinline)) int f(int k) { return *t[1] + k; }
int main(void) { printf("%d\n", f(5)); return 0; }
```

The IR file the writer gives at -O1 (`TCC_IR_SAVE=DIR`, `DIR/f.c`):
```
static int *const t[2] __attribute__((used)) = {0};
__attribute__((tcc_ir)) int f(int p0)
{
  .init t {
   0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00
  };
  /* tir: t holds addresses: they are not written */
  .written t;
  ...
  0: ASSIGN [line=5] T0:i32, *sym(t+4):i32!nv!a4!ap!sf(1);
  1: ADD [line=5] T1:i32, *T0:i32!nv!a4, P0:i32!p;
```

| | code of `f` |
|---|---|
| C unit, -O1/-O2/-Os | `ldr r3,=b(GOTOFF); add r3,r9; ldr r1,[r3]; adds r0,r1,r0` (loads `b`) |
| IR file compiled back, -O0 | `ldr r3,=t; ldr r1,[r3,#4]; ldr r3,[r1]; ...` (same as C) |
| IR file compiled back, -O1, -O2, -Os | `movs r1,#0; ldr r2,[r1,#0]; adds r0,r2,r0` (load from address 0) |
| IR file, -O1 with `TCC_DISABLE_PASS=global_init` | `ldr r3,=t; ldr r1,[r3,#4]; ldr r2,[r1]` (loads through `t`) |

Judge verdict: `tirdiff` at -O1, -O2, -Os. `out/e1.c` in the same pack shows more of it: `t[0] == &a`, `t[1] != 0`
and `s.p == &b` (a const struct with a pointer member) are folded the wrong way in the file's code.

## Root cause
Pass: `global_init` (source/opt/flat/scalar/global_init_prop.c) does the fold; it is right for the unit it is given.
The defect is the writer: source/ir/tir.c, `tir_write_inits` (lines 847-870) writes the section bytes through
`tir_write_bytes` and, at line 866, only a comment when a relocation lies inside the object. The `.written t` line
(`tir_write_written`) does not help: global_init_prop.c:73-74 ignores `possibly_written` for a const object.
Missing condition: an object whose bytes include a relocation must not be written as a const object with known
bytes (or it must count as a thing the writer cannot write).

## Regression lock
none

## Likely fix
In `tir_write_inits` (and the declaration writer), when a relocation lies in the object: write the declaration
without its initializer as an `extern` (so nothing folds), or write the initializer with the symbols (`{&a, &b}`, the
relocation's symbol plus the addend), or at least count it in the `tir: f: N things it cannot write` line so the round
trip calls the function `unwritten`.

**Fix complexity:** S
