# x86_64 asm: `"+m"(*p)` with `p` in a clobbered register is refused ("could not be satisfied") when the free registers hold live values

**Status:** open · **Severity:** rejects valid code (compile error) · **Found:** 2026-12-10 (Sonnet review of `asm_llocal_slot`, rework) · **Reported by:** Sonnet 5.5 (Claude Code) (review), claude-opus-5-5 (programs, verification)

## Summary
For a memory operand whose pointer is spilled (VT_LLOCAL) or sits in a register the asm clobbers, x86_64-tcc moves the
address to another register before the asm (x86_64-asm.c:1508-1523). That register must be neither an input nor
`reserved_regs` (a register holding a live value that is not an operand, codegen.c:1305-1370). When every register the
asm does not clobber holds such a live value, the search fails and tcc stops with `asm constraint 0 ('+m') could not
be satisfied`. gcc and clang compile the program (they spill a live value). The explicit-register constraints
(`a`, `b`, ... at 1445-1452) already take a register that holds a live value, since the asm saves it; this path does not.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) long *pick(long *a, long *b, int k) { return k ? a : b; }
__attribute__((noinline)) long r1(long *a, long *b, int k, long x)
{
  long *q = pick(a, b, k);
  long v0 = x + 1, v1 = x * 3;
  __asm__ volatile("addq $5, %0" : "+m"(*q) : : "rax", "rcx", "rdx", "rsi", "rdi", "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15");
  return v0 + v1;
}
int main(void)
{
  long a = 10, b = 100;
  long r = r1(&a, &b, 1, 2);
  printf("%ld %ld %ld\n", r, a, b);
  return 0;
}
```

| | output |
|---|---|
| gcc -O2, clang -O2, clang ASan/UBSan | `9 15 100` |
| x86_64-tcc -O0 | `rw4.c:9: error: asm constraint 0 ('+m') could not be satisfied` |
| x86_64-tcc -O1, -O2, -Os | `9 15 100` |

Judge verdict: `error` (out/rw4.c). The same shape fails at -O1, -O2, -Os instead of -O0 when sixteen values are live
across the asm: out/rw1.c (`r1`, clobbers all but rbx/rbp/rsp), judge `hit` with "compile error" at -O1 up
(`rw1.c:12: error: asm constraint 0 ('+m') could not be satisfied`) while -O0 prints the hosts' output. Without the
r15 clobber (one register more), -O0 compiles and runs the program right (the address goes to r15).

## Root cause
Pass: none (x86_64 inline-asm constraint solver). source/backend/arch/x86_64/x86_64-asm.c:1512-1520 (`case 'm'` of
`asm_compute_constraints`): the address register is searched with `!(reserved_regs && reserved_regs[reg])`, and
`goto try_next` -> the `default:` error at 1525 when none is left. Inference (not traced by a disabling run): at -O0
rbx holds `v0`/`v1` (reserved) and every other allocatable register is clobbered; the error names the function's
closing line because the asm is assembled at code generation.

Missing condition: when no unreserved register is left, a register holding a live non-operand value may be used for
the address if the asm saves and restores it (as for the clobbers), instead of failing.

## Regression lock
none

## Likely fix
In the 'm' branch, fall back to a reserved (live) register that is not an operand and not clobbered: mark it in
`clobber_regs` so `asm_gen_code` pushes it before the address load and pops it after the asm, the same save the
explicit-register constraints rely on.

**Fix complexity:** M
