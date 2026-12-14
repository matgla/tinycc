# Inline expansion makes a `volatile` parameter a plain local

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `sym_push`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`convert_parameter_type` strips `volatile` from the parameter's type and keeps it only in `a.param_volatile`.
The inline expansion binds the parameter with `sym_push(pv, &param_sym->type, ...)` without putting it back,
so the vreg has `is_volatile = 0` (symtab.c:1453) and the accesses are plain.

## Reproducer
```c
#include <stdio.h>
#include <setjmp.h>
static jmp_buf jb;
__attribute__((noinline)) static void jump(void) { longjmp(jb, 1); }
static inline int f(volatile int x, int n)
{
  if (!setjmp(jb)) {
    for (int i = 0; i < n; i++)
      x += i;
    jump();
  }
  return x;
}
__attribute__((noinline)) int g(int a, int n) { return f(a, n) * 3; }
int main(void)
{
  printf("%d\n", g(1, 5));
  return 0;
}
```
(`out/b.c`)

| build | output |
|---|---|
| clang (ASan, UBSan), clang -O2, gcc -O2 | `33` |
| armv8m-tcc -O0, -O1 | `33` |
| armv8m-tcc -O2, -Os | `3` |

`out/f.c` (`volatile struct` and `volatile long long` parameters): expected `1016`, -O2/-Os print `16`.

Controls that are right: `f` marked noinline (`out/ctl.c`); a plain parameter copied to a `volatile int` local
inside the inline `f` (`out/e.c`).

Without setjmp (`out/c.c`: `x = 1; x = 2; return x + x;`) the -O2 IR is `RETURNVALUE #4`: all volatile accesses
are gone (verified: -O2 `g` is `movs r0, #4; bx lr`).

## Root cause
Pass: none (front end inline expansion, -O2 up). The cause is read from the source (an inference; not shown by a disabling run):
`source/frontend/gen/builtin/call.c: unary_funcall_body`, line 2944. The same line is in
`source/frontend/gen/stmt/cleanup.c: try_inline_cleanup_call`, line 160 (`out/d.c` did not break that path).
Real functions restore the qualifier (`ir/gen/params.c:418` and `:697`, `backend/generators/function.c:691`).

Missing condition: the type a parameter is bound with in an inline expansion carries `volatile` when
`param_sym->a.param_volatile` is set.

## Regression lock
none

## Likely fix
At both sites copy `param_sym->type`, OR in `VT_VOLATILE` if `param_sym->a.param_volatile`, and pass the copy to
`sym_push` (and to the argument store and frame type note that follow).

**Fix complexity:** S
