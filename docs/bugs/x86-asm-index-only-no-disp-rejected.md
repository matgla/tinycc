# x86_64 inline asm rejects `(,%reg,scale)` (index only, no displacement): "bad expression syntax [,]"

**Status:** open · **Severity:** correctness (valid program refused) · **Found:** 2026-12-10 (Sonnet review of `get_reg_shift`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

`lea (,%rax,8), %rdx` is valid AT&T syntax (gas, clang, gcc accept it): no base, an index and a scale, with the displacement omitted. tcc stops with `error: bad expression syntax [,]`. The form with an explicit displacement (`0(,%r9,8)`, `100(,%r9,8)`) works.

## Reproducer

```c
#include <stdio.h>
/* index-only addressing with no displacement: (,%reg,scale) */
__attribute__((noinline)) long f(long b) {
  long r;
  __asm__ volatile("lea (,%1,8), %0" : "=r"(r) : "r"(b));
  return r;
}
int main(void){ printf("%ld\n", f(5)); return 0; }
```

(out/a2.c.) Hosts (clang ASan/UBSan, clang -O2, gcc -O2): `40`. x86_64-tcc, every level: `a2.c:7: error: bad expression syntax [,]` (judge verdict `error`; out/a1.c, top-level asm, fails the same way at its `lea (,%r9,8),%rax` line and is `same` once that line is removed, out/a1b.c).

## Root cause

Pass: none (x86_64 inline assembler).
`source/backend/arch/x86_64/x86_64-asm.c: parse_operand`, lines 452-466 (the caller of `get_reg_shift`/`asm_parse_reg`). After the `(` the code takes the "bracketed offset expression" branch unless the next token is `%`. With `(,%r9,8)` the next token is `,`, so `asm_expr` is called on `,` and fails. Missing condition: the `tok == '%'` test at line 454 must also accept `tok == ','` (an empty base) so the `(` is pushed back and the register list is parsed.

## Regression lock

none

## Likely fix

`if (tok == '%' || tok == ',')` at line 454 (the `unget_tok('(')` path then handles the empty base, since `op->reg` stays -1 and `asm_parse_reg` is skipped on `,`).

**Fix complexity:** S
