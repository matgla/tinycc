# string_calls drops the asm label of a redirected string function

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (function review) · **Reported by:** Sonnet 5.5 (Claude Code)

## Summary
A declaration such as `mempcpy(...) __asm__("my_copy")` names the symbol to call. The pass replaces the callee by
`__tcc_mempcpy`, so `my_copy` is never called.

## Reproducer
`out/asmmp.c`, -O1/-O2/-Os print `2`; -O0 and hosts print `3`.

```c
#include <stdio.h>
#include <stddef.h>
extern void *mempcpy(void *, const void *, size_t) __asm__("my_copy");
void *my_copy(void *d, const void *s, size_t n);
char buf[8];
__attribute__((noinline)) int run(const char *s, size_t n) { char *e = mempcpy(buf, s, n); return (int)(e - buf); }
__attribute__((noinline)) void *my_copy(void *d, const void *s, size_t n) { (void)s; return (char *)d + n + 1; }
int main(void) { printf("%d\n", run("abc", 2)); return 0; }
```

With `TCC_DISABLE_PASS=string_calls` the judge finds no difference.

Related, not in this pass: the frontend redirect ignores the label too, already at -O0 (`out/asm2.c`: `strcmp` labelled
`my_cmp`, tcc -O0 prints `-1`, hosts `195`).

## Root cause
Pass `string_calls`, `source/opt/flat/scalar/const_string_calls.c:tcc_ir_opt_const_string_calls`, lines 43-45 (the id
comes from the C name, `sym->v`); neither it nor `ir_opt_helper_table_name` looks at `sym->asm_label`.

Missing condition: the callee has no asm label (or the label is the library function's own name).

## Regression lock
None.

## Likely fix
Return NULL from `ir_opt_helper_table_name` (or STRBI_UNKNOWN here) for a symbol with a different asm label, and apply
the same test in the frontend redirect.

**Fix complexity:** M

## Second way


**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `tcc_ir_opt_const_string_calls`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A declaration `extern int strcmp(const char *, const char *) __asm__("my_cmp");` names `my_cmp` as the symbol to
call. The frontend picks the string builtin by the C name and emits a call to `__tcc_strcmp` instead, already at -O0,
so `my_cmp` never runs. This is the frontend half of docs/bugs/string-calls-ignores-asm-label.md (which covers the
-O1+ `string_calls` pass and names this case only as "related, not in this pass").

## Reproducer
```c
#include <stdio.h>
extern int strcmp(const char *, const char *) __asm__("my_cmp");
__attribute__((noinline)) int my_cmp(const char *a, const char *b) { return a[0] + b[0]; }
__attribute__((noinline)) int run(const char *a, const char *b) { return strcmp(a, b); }
int main(int c, char **v) { printf("%d\n", run("a", "b")); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `195` |
| tcc -O0 | `-1` |
| tcc -O1 | `-1` |

Judge verdict `o0` (out/asmlab.c; out/asm2.c, the same with `my_cmp` defined after `run`, gives the same). Both
levels run on QEMU through `tcc_run`. The -O0 object's only call relocation in `run` is `R_ARM_THM_JUMP24
__tcc_strcmp` (readelf -r).

## Root cause
Pass: none (frontend, every level).
- source/frontend/gen/builtin/call.c:1852-1854: `libcall_by_name_ok` is cleared only for a static callee or
  `-fno-builtin`; the callee's `asm_label` is not consulted.
- source/frontend/gen/builtin/call.c:1876 and source/frontend/gen/builtin/string.c:445: `resolve_str_builtin_id`
  maps the C name token to `STRBI_STRCMP`; string.c:655-760 then redirects to `__tcc_strcmp`.

Missing condition: the callee has no asm label, or its label is the library function's own name.

## Regression lock
none

## Likely fix
Clear `libcall_by_name_ok` (call.c:1852) when `call_func_sym->asm_label` names a symbol other than the C name; fix the
`string_calls` pass the same way (docs/bugs/string-calls-ignores-asm-label.md).

**Fix complexity:** S

## Second way

(for docs/bugs/string-calls-ignores-asm-label.md; found 2026-12-10, Sonnet review of purity.c `ir_opt_helper_table_name`;
reported by Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification))

The same missing asm-label test in `ir_opt_helper_table_name` (source/opt/util/purity.c:105-108, through
`ir_opt_sym_is_library_helper`, lines 81-99, which look at `sym->v` only) is reached by the GVN pure-call CSE, not only
by string_calls. A function declared `extern int __isnan(double) __asm__("side");` calls the symbol `side`, but the
lookup returns "__isnan", `ir_opt_is_pure_helper_name` says it is a const helper, and `ssa:gvn`
(source/opt/ssa/scalar/gvn.c:505-519 `gvn_pure_callee`, used by `gvn_try_pure_call`) merges two calls with the same
argument, so `side` (which increments a counter) runs once too few.

```c
#include <stdio.h>
int counter;
__attribute__((noinline)) int side(double x) { counter += 1; return x > 0; }
extern int __isnan(double) __asm__("side");
__attribute__((noinline)) int f(double x)
{
  __isnan(x);
  int a = __isnan(x);
  int b = __isnan(x);
  return counter * 10 + a + b;
}
int main(void) { printf("%d\n", f(2.0)); return 0; }
```

| build | output |
|---|---|
| gcc, clang (hosts) | `32` |
| tcc -O0 | `32` |
| tcc -O1, -O2, -Os | `22` |
| tcc -O1, `TCC_DISABLE_PASS=ssa:gvn` | `32` |

The -O1 code keeps two `bl side` and uses the second result for both `a` and `b` (disassembly): `b` was CSE'd with `a`.
`TCC_DISABLE_PASS=ssa:pure_call_cse`, `dce` or `pure_forward` alone do not change the output. With only discarded calls
(`__isnan(x); __isnan(x); return counter;`) every level prints `2`.

The same lookup also feeds dse.c, temp_worklist.c, jump_thread.c, body_essential.c, func_purity.c and expr_equal.c
(inference: not run here). The fix proposed in the report (return NULL from `ir_opt_helper_table_name` for a symbol whose
asm label differs from its name) covers this way too. Note: `__isnan` is a reserved name (C11 7.1.3); the asm label is
the GNU extension that gives it a user symbol, and both hosts honour it (with `isnan` instead, gcc folds the builtin and
prints `0`, so the hosts disagree).
