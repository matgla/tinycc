# Static user `__fprintf_chk` is rewritten as `fwrite` by the by-name printf-family lowering

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-10 (local review pipeline) · **Reported by:** qwen4-35b-a3b (report, reproducer) + qwen3.8-flash-next (analysis)

## Summary
At `-O1`, `-O2` and `-Os`, a translation unit that defines its own `static int __fprintf_chk(...)` has the call lowered through the printf-family helper path instead of calling the user function. The user’s `fchk_calls++` is lost, so the program prints the literal `AB` and then `0` instead of `1`.

The relevant reviewer claim is Path 1. The shown code computes `libcall_by_name_ok` and clears it for a non-`__builtin_` name when the callee is `VT_STATIC` (lines 1852–1854), and `printf_family_lookup` matches only by token name (lines 812–817). But the printf-family rewrite gate at line 2389 does not test `libcall_by_name_ok`.

This is not shown as an IR-pass regression: disabling gated passes does not fix `-O1`, and `irexec` blames no pass.

## Reproducer
```c
// target: unary_funcall_body - condition 1 - a user __fprintf_chk is rewritten as fwrite
#include <stdio.h>

static int fchk_calls;

static int __fprintf_chk(FILE *f, int flag, const char *fmt, ...)
{
    (void)f;
    (void)flag;
    (void)fmt;
    fchk_calls++;
    return 2;
}

__attribute__((noinline)) int run(void)
{
    __fprintf_chk(stdout, 1, "AB");
    return fchk_calls;
}

int main(void)
{
    printf("%d\n", run());     /* expected: 3 ; miscompiled: "AB" then 0 */
    return 0;
}
```

Correct output, measured: gcc, clang with ASan/UBSan, and `tcc -O0` all print:

```text
1
```

The inline source comment says `3`, but the recorded correct outputs are `1
`; this report uses the recorded output.

Wrong output:

```text
tcc -O1  -> AB0
tcc -O2  -> AB0
tcc -Os  -> AB0
```

Relevant frontend IR shown for `run`:

```text
0003: PARAM0[call_1] GlobalSym(268435458)
0004: PARAM1[call_1] #1
0005: PARAM2[call_1] #2
0006: PARAM3[call_1] GlobalSym(1483)***DEREF***
0007: CALL GlobalSym(1551) CALL #65540
0008: T0 <-- GlobalSym(1601)***DEREF*** [LOAD]
0009: RETURNVALUE T0
```

What the dumps leave: no post-pass section is supplied. `irexec` reports the first differing pass as `None`, and `-dump-ir-passes=all` says the suspect pass changed nothing visible or has no dump. The supplied dumps therefore do not expose the rewritten IR shape; the behavioural evidence is the wrong `AB0` output at `-O1/-O2/-Os`.

Pass-disable runs:

```text
TCC_DISABLE_PASS=call                    -O1 -> still AB0
TCC_DISABLE_PASS=ra:call                 -O1 -> still AB0
TCC_DISABLE_PASS=ssa:call                -O1 -> still AB0
TCC_DISABLE_PASS=flat:call               -O1 -> still AB0
TCC_DISABLE_PASS=<every gated pass>      -O1 -> still AB0
```

No gated pass name makes `-O1` correct.

## Root cause
`source/frontend/gen/builtin/call.c:function unary_funcall_body`, line 2389: the `pf` printf-family optimization gate accepts any `printf_family_lookup(func_name)` match, while `libcall_by_name_ok` is the guard already computed at lines 1852–1854 and used for other by-name lowerings.

Missing condition: the by-name printf-family rewrite must run only when the callee is the library function, i.e. `libcall_by_name_ok` is still true, so a static/TU user function named `__fprintf_chk` is not replaced by `fwrite`.

The same name-only pattern is visible for the related `sprintf` gate at line 2327 and the `fputs` gate at line 2400, but this reproducer hits the `pf` gate at line 2389.

Caveat: the body of `funcall_printf_family` and the `printf_family[]` table are not included in the supplied pack, and the dumps do not show the post-rewrite IR. Those are the places to check for the exact `fwrite` replacement instructions and for any additional symbol-identity filtering inside the helper.

## Regression lock
None.

## Likely fix
1. Add `libcall_by_name_ok &&` to the printf-family gate at line 2389, and apply the same guard to the analogous by-name `sprintf`/`fputs` rewrites at lines 2327 and 2400. Cost: S as a local guard, but it needs tests for fortified variants, `__builtin_` spellings, and `-fno-builtin`; it may decline optimizations for user functions intentionally named like library functions.

2. Make the printf-family recognition itself require library symbol identity, not only the token name: reject `VT_STATIC`/user symbols and consider `asm_label`/alias identity before selecting `printf_family` or emitting helper calls. Cost: M, because it touches recognition plus `funcall_printf_family`/table handling and needs an alias/asm-label audit.

Not verified (no compiler change made).

**Fix complexity:** S

## Missing evidence
Needed but not supplied:

- The full body of `funcall_printf_family` and the `printf_family[]` table, to confirm exactly which helper shape is emitted for `__fprintf_chk` and whether it performs any extra identity check beyond the shown gate.
- IR after the frontend rewrite. `irexec` blames `None`; `-dump-ir` already shows only the frontend IR for `run`; `-dump-ir-passes=all` has no visible changed section for this suspect rewrite. No listed tool provides more here: `TCC_IR_VERIFY` checks well-formedness only, the ARM unit-test helpers do not interpret calls, memory or globals, and the pass-disable runs only show that no gated IR pass is the cause.

## Full program
```c
// target: unary_funcall_body - condition 1 - a user __fprintf_chk is rewritten as fwrite
#include <stdio.h>

static int fchk_calls;

static int __fprintf_chk(FILE *f, int flag, const char *fmt, ...)
{
    (void)f;
    (void)flag;
    (void)fmt;
    fchk_calls++;
    return 2;
}

__attribute__((noinline)) int run(void)
{
    __fprintf_chk(stdout, 1, "AB");
    return fchk_calls;
}

int main(void)
{
    printf("%d\n", run());     /* expected: 3 ; miscompiled: "AB" then 0 */
    return 0;
}
```

## Second way

(for docs/bugs/static-fprintf-chk-rewritten-as-fwrite-by-name.md; found 2026-12-13, Sonnet review of
`unary_funcall_body`; reported by Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification))

The fputs lowering has the same missing test, shown here by a program, and it is active at -O0 too. A `static` function
of the unit named `fputs` (no `<stdio.h>`) whose result is dropped is replaced by `strlen` + `fwrite` and never called.

```c
#include <stddef.h>
int printf(const char *, ...);
static int calls;
static int fputs(const char *s, int fd) { calls += fd; return 0; }
__attribute__((noinline)) void go(const char *s) { fputs(s, 5); }
int main(void)
{
  go("abc");
  printf("%d\n", calls);
  return 0;
}
```

| build | output |
|---|---|
| gcc, clang (hosts) | `5` |
| tcc -O0, -O1, -O2, -Os | `0` (judge verdict `o0`; every level run on QEMU) |

Cause: source/frontend/gen/builtin/call.c: `unary_funcall_body`, lines 2418-2420: no `libcall_by_name_ok` (cleared for
a static callee at 1870-1872, tested only at 2260 and 2503). The sprintf lowering at lines 2345-2346 lacks it as well
(by reading; no program). Fix with the printf-family gate (line 2407): add `libcall_by_name_ok` to all three.
