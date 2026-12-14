# An always_inline body that writes or takes the address of a parenthesised parameter, `(x) = 7`, `++(x)`, `&(x)`, keeps the constant argument for inline-asm operands

**Status:** open · **Severity:** correctness (miscompile, wrong code at -O1 up) · **Found:** 2026-12-08 (Sonnet review of `inline_body_writes_ident`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`inline_body_writes_ident` (source/frontend/gen/inline/analysis.c:1432) decides whether an always_inline body writes
a parameter by looking at the one token before and the one after each occurrence of the name: `=`/`op=`/`++`/`--`
after it, `++`/`--`/`&` before it. With the name in parentheses the neighbours are `(` and `)`, so the write is not
seen. The caller (source/frontend/gen/builtin/call.c:2977) then records the constant argument in
`tcc_state->inline_const_args`, and an inline-asm operand naming the parameter reads the original constant instead of
the value the body stored.

## Reproducer
`out/paren_write.c` (tcc builds the ARM asm; the output is stated with `// expect:` lines):
```c
#include <stdio.h>
#ifdef __TINYC__
#define ASM(r, x) __asm__ volatile("mov %0, %1" : "=r"(r) : "r"(x))
#else
#define ASM(r, x) ((r) = (x))
#endif
static inline __attribute__((always_inline)) int w_assign(int x) { int r; (x) = 7; ASM(r, x); return r; }
static inline __attribute__((always_inline)) int w_ctrl(int x) { int r; ASM(r, x); return r; }
static inline __attribute__((always_inline)) int w_inc(int x) { int r; ++(x); ASM(r, x); return r; }
static inline __attribute__((always_inline)) int w_addr(int x) { int r; int *p = &(x); *p = 3; ASM(r, x); return r; }
int main(void)
{
  printf("%d\n", w_assign(1));
  printf("%d\n", w_ctrl(5));
  printf("%d\n", w_inc(8));
  printf("%d\n", w_addr(2));
  return 0;
}
```

| | output |
|---|---|
| expected (`// expect:`), tcc -O0 | `7 5 9 3` |
| tcc -O1, -O2, -Os | `1 5 8 2` |

Judge verdict `hit`; -O0 and -O1 rerun with `tcc_run` (QEMU). The same three writes without parentheses (`x = 7`,
`++x`, `&x`, pack program `out/ctl.c`) print the right values at every level, so the miss is the parentheses.

## Root cause
Pass: none (front end, always_inline constant-argument substitution; no TCC_DISABLE_PASS gate).
source/frontend/gen/inline/analysis.c:1455-1465: one-token look-around; `(x) = e`, `(x)++`, `++(x)`, `&(x)` are not
matched. (The path through call.c:2977 and the substitution in tccasm.c:1889 is from reading the source; the
parenthesised/unparenthesised pair above is the run that isolates the look-around.)

Missing condition: a parameter name wrapped in parentheses is looked through before the neighbour tokens are tested.

## Regression lock
none

## Likely fix
Skip `(` tokens before and `)` tokens after the identifier when computing `prev` and `next_tv`, or treat any
parenthesised occurrence of the name as a write.

**Fix complexity:** S

## Second way: the parameter is written by an inline-asm output operand, `"=r"(x)` / `"+r"(x)`

Found 2026-12-10 (Sonnet review of `inline_body_writes_ident`) · Reported by: Sonnet 5.5 (Claude Code) (program),
claude-opus-5-5 (verification).

An asm output or in/out operand names the parameter as `"=r"(x)` / `"+r"(x)`: the neighbours of `x` are `(` and `)`,
so the one-token look-around of `inline_body_writes_ident` (source/frontend/gen/inline/analysis.c:1455-1465) sees no
write, call.c:2977 records the constant argument in `inline_const_args`, and a later asm input operand naming `x` gets
the original constant (tccasm.c `maybe_substitute_inline_const_arg`, line 1880). Note for the fix: skipping the
parentheses alone does not cover this way (the neighbours are then the constraint string and `)`/`:`); an asm output
operand must count as a write.

`out/asm_out.c` (tcc builds the ARM asm; the hosts build the plain C equivalents in the `#else` branch):
```c
#include <stdio.h>
#ifdef __TINYC__
#define ASM(r, x) __asm__ volatile("mov %0, %1" : "=r"(r) : "r"(x))
#define SET(x) __asm__ volatile("movs %0, #9" : "=r"(x))
#define INC(x) __asm__ volatile("adds %0, %0, #1" : "+r"(x))
#else
#define ASM(r, x) ((r) = (x))
#define SET(x) ((x) = 9)
#define INC(x) ((x) += 1)
#endif
static inline __attribute__((always_inline)) int w_set(int x) { int r; SET(x); ASM(r, x); return r; }
static inline __attribute__((always_inline)) int w_inc(int x) { int r; INC(x); ASM(r, x); return r; }
static inline __attribute__((always_inline)) int w_ctrl(int x) { int r; ASM(r, x); return r; }
int main(void) { printf("%d\n", w_set(1)); printf("%d\n", w_inc(4)); printf("%d\n", w_ctrl(5)); return 0; }
```

| | output |
|---|---|
| hosts (C equivalent), tcc -O0 | `9 5 5` |
| tcc -O1, -O2, -Os | `1 4 5` |

Judge verdict `hit`; -O0 and -O1 rerun with `tcc_run` (QEMU). The path through call.c:2977 and tccasm.c is from
reading the source (no TCC_DISABLE_PASS gate: front end).

Missing condition: a parameter named as an inline-asm output or in/out operand counts as written.
