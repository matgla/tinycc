# `__builtin___*_chk` passes its fixed arguments and size in their own type, not the parameter type

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `chk_call`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A direct `__builtin___memset_chk` / `__builtin___strncpy_chk` (any `_chk` builtin) does not convert its fixed
arguments, nor the object-size argument, to the parameter types of the library function. A `long long` value for
`int c` or `size_t n` is passed as a 64-bit pair and every later argument is read from the wrong register/slot.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) void f(char *d, long long c, unsigned n){ __builtin___memset_chk(d,c,n,(__SIZE_TYPE__)-1); }
int main(void){ char b[16]="..........."; f(b,65,4); printf("%s\n",b); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `AAAA.......` |
| tcc -O0, -O1, -O2, -Os | exit 1, HardFault (BFAR=0x81000000) |

`out/g_ncpy.c` (`long long` object size of `__builtin___strncpy_chk`, `long long` value of `__builtin___memset_chk`):
hosts `xyz........` / `BBB........`; tcc -O0/-O1: `*** buffer overflow detected ***`, exit 1.

## Root cause
Pass: none (front end).
- source/frontend/gen/builtin/chk.c:85-90: `chk_arg_conv` with `ftype == NULL` (every direct builtin) only calls
  `convert_parameter_type` (array/function decay), keeping the argument's own type; called for the prefix arguments
  at chk.c:145.
- chk.c:175: the written object-size argument gets `convert_parameter_type` only, not a cast to `size_t`.
- chk.c:447: the callee is pushed with `vpush_helper_func` (unprototyped), so the call does not convert either.
Missing condition: each fixed argument and the size must be cast to the builtin's parameter type (`int`, `size_t`,
`void *`, ...).

## Regression lock
none

## Likely fix
Give `struct chk_desc` the parameter types (or look up the builtin's prototype) and `gen_assign_cast` each prefix
argument and the dropped flag/size before saving it.

**Fix complexity:** M

## Second way


**Status:** open · **Severity:** correctness (miscompile / ABI mismatch, every level) · **Found:** 2026-12-07 (Sonnet review of `unary_builtin_chk`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
For an explicit `__builtin___*_chk` call `chk_call` runs with `implicit == NULL`, so `chk_arg_conv` gets
`ftype == NULL` and only calls `convert_parameter_type(&vtop->type)`: that strips qualifiers and decays arrays, it
does not convert the value to the library parameter type. A `long long` fill value for `memset` (an `int`
parameter) is passed as a 64-bit argument in r1:r2, so `n` and the object size land one register off. With a
constant object size the shifted size makes `__memset_chk` report an overflow; with a large one it writes far
outside the buffer.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) void f(char *d, long long c, unsigned n)
{
  __builtin___memset_chk(d, c, n, 16);
  d[n] = 0;
  puts(d);
}
int main(void) { char b[16]; f(b, 'A', 5); return 0; }
```

| | output |
|---|---|
| gcc, clang | `AAAAA` |
| tcc -O0, -O1, -O2, -Os | exit 1, `*** buffer overflow detected ***: terminated` |

Run on QEMU (mps2-an505, `tcc_run`). The pack's `out/ms.c` (object size `(unsigned)-1`) and `out/wide.c` HardFault
(BFAR 0x81000000) at -O0 and -O1; judge verdict `o0`.

## Root cause
Pass: none (front end).
- source/frontend/gen/builtin/chk.c:85-90: `chk_arg_conv` with `ftype == NULL` does only `convert_parameter_type`.
- chk.c:145 (fixed prefix arguments) and chk.c:175 (the flag / size arguments) use that path for every builtin call.
Missing condition: the fixed arguments of a `_chk` builtin must be converted (`gen_assign_cast`) to the parameter
types of the base function (`memset(void *, int, size_t)` etc.), as a prototyped call would.

## Regression lock
none

## Likely fix
Give `chk_call` the prototype of the `_chk` function (or a per-descriptor list of parameter types) for the builtin
spelling as well, and call `gfunc_param_typed` with it, as the implicit path already does.

**Fix complexity:** M
