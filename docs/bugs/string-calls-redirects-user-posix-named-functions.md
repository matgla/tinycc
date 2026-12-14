# string_calls redirects a program's own function that has a POSIX/BSD string name

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (function review) · **Reported by:** Sonnet 5.5 (Claude Code)

## Summary
A program may define its own external `bcopy`, `stpncpy`, `index`, ... (not ISO C names). When the definition follows
the caller (or is in another unit), the call is sent to `__tcc_*` and the program's function never runs.

## Reproducer
`out/later.c`, -O1/-O2/-Os print `4`; -O0 and hosts print `304`.

```c
#include <stdio.h>
int bcopy(int a, int b);
__attribute__((noinline)) int run(int a, int b) { return bcopy(a, b); }
__attribute__((noinline)) int bcopy(int a, int b) { return a * 100 + b; }
int main(void) { printf("%d\n", run(3, 4)); return 0; }
```

`out/arity.c` (`int stpncpy(int a)` returning `a + 7`, called with 30): -O1/-O2/-Os `31`, expected `37`.
With `TCC_DISABLE_PASS=string_calls` the difference is gone, and the call is to `bcopy` / `stpncpy` again.

Related, not in this pass: the frontend redirect (`source/frontend/gen/builtin/string.c`) does the same at -O0 when
the argument count matches (`out/idx.c`: own `index(int,int)`, -O0 prints `0`, hosts `34`; `out/stp.c`).

## Root cause
Pass `string_calls`, `source/opt/flat/scalar/const_string_calls.c:tcc_ir_opt_const_string_calls`, lines 43-75.
`ir_opt_helper_table_name` only rejects static, inline, or already-defined `__` names, and a definition not yet seen
looks like the library's. The pass compares neither the argument count nor the types.

Missing condition: the callee is the library function, i.e. its declared prototype is compatible with that function's
(or the name is one the program may not define).

## Regression lock
None.

## Likely fix
Redirect only when the declared prototype matches the library signature (here and in the frontend). A same-signature
user function with a non-ISO name still needs -fno-builtin or a "declared by a system header" test.

**Fix complexity:** M

## Second way


**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `tcc_ir_opt_const_string_calls`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A program may define its own external function named `index`, `stpcpy` (names outside ISO C). When the call has the
argument count the frontend expects, the frontend redirects it to `__tcc_strchr` / `__tcc_stpcpy` at every level,
even when the program's definition is already seen before the call, and the program's function never runs. This is
the frontend half of docs/bugs/string-calls-redirects-user-posix-named-functions.md (which covers the -O1+
`string_calls` pass and names this case only as "related, not in this pass").

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) int index(int a, int b) { return a * 10 + b; }
__attribute__((noinline)) int run(int a, int b) { return index(a, b); }
int main(void) { printf("%d\n", run(3, 4)); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `34` |
| tcc -O0 | `0` |
| tcc -O1 | `0` |

Judge verdict `o0` (out/idx.c). out/stp.c (`int stpcpy(int, int)` declared, defined after the caller as `a - b`,
called with 30, 4): hosts `26`, tcc -O0 and -O1 `32`. Both levels run on QEMU through `tcc_run`. The -O0 objects call
`__tcc_strchr` (idx.c) and `__tcc_stpcpy` (stp.c), never `index` / `stpcpy` (readelf -r).

## Root cause
Pass: none (frontend, every level).
- source/frontend/gen/builtin/call.c:1852-1854: `libcall_by_name_ok` is cleared only for a static callee or
  `-fno-builtin`. A defined (non-static) function of that name, or one whose prototype does not match the library
  function's (`int index(int, int)`), still passes.
- source/frontend/gen/builtin/string.c:655-760: the redirect checks only `nb_real_args`, not the declared types.

Missing condition: the callee is the library function: no definition in this unit, and a prototype compatible with
the library's.

## Regression lock
none

## Likely fix
In call.c, clear `libcall_by_name_ok` for string builtins when the symbol is defined in this unit or its prototype
does not match the library signature; use the same test in the `string_calls` pass
(docs/bugs/string-calls-redirects-user-posix-named-functions.md).

**Fix complexity:** M
