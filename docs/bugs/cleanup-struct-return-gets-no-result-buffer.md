# A `cleanup` function that returns a large struct is called without a result buffer

**Status:** open · **Severity:** correctness (miscompile, crash) · **Found:** 2026-12-08 (Sonnet review of `try_call_scope_cleanup`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
GCC and clang allow a cleanup function with any return type and discard the value. tcc emits a one-argument
FUNCCALLVOID, so for a struct returned in memory `&var` lands in r0, where the callee expects the result pointer.
The callee reads its parameter from r1 (garbage) and writes the struct over the variable and what follows.

## Reproducer
```c
#include <stdio.h>
struct R { int a, b, c; };
static int seen;
__attribute__((noinline)) struct R done(int *p) { seen += *p; struct R r = {1,2,3}; return r; }
__attribute__((noinline)) void run(int v) { int x __attribute__((cleanup(done))) = v; x++; }
int main(void) { run(41); printf("%d\n", seen); return 0; }
```

| | output |
|---|---|
| gcc, clang | `42`, rc 0 |
| tcc -O0, -O1, -O2, -Os | no output, rc 1, `HardFault: PC=0x0000015A` (judge `o0`, out/sret.c; levels run with `tcc_run`) |

-O2 disassembly: `run` passes only r0 = `add r0, sp, #4` (`&x`) to `done`; `done` reads its parameter as `ldr r0, [r1]`
and stores the 12-byte result through r0 (`strd r1, r2, [r0]`; `str r1, [r0, #8]`), i.e. over `x` and the 8 bytes above it.

## Root cause
Pass: none (front end). source/frontend/gen/stmt/cleanup.c:308-327, `try_call_scope_cleanup`: the call is built by
hand and never looks at the return type. (The inline path refuses non-void, line 76.)
Missing condition: a callee that returns in memory gets a result buffer as its hidden first argument.

## Regression lock
none

## Likely fix
Emit the call through the normal call path and drop the result, or allocate a temporary and pass it as `gfunc_call`
does for struct returns.

**Fix complexity:** S
