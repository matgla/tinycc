# `.macro` does not substitute `\arg` inside a string: the literal text is assembled

**Status:** ready to verify · **Severity:** correctness (miscompile, silent wrong data at every level) · **Found:** 2026-12-08 (Sonnet review of `tcc_assemble_internal`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
GAS substitutes `\arg` inside a quoted string of a macro body. tcc substitutes whole tokens only, so the string keeps
`\val`, and its escape processing then turns `\v` into a vertical tab. No diagnostic.

## Reproducer
```c
#include <stdio.h>
#ifdef __arm__
__asm__(".data\n"
        ".global tab\n"
        ".macro name val\n"
        ".asciz \"\\val\"\n"
        ".endm\n"
        "tab:\n"
        "name abc\n"
        ".text\n");
extern char tab[];
#else
char tab[] = "abc";
#endif
int main(void)
{
  printf("%s\n", tab);
  return 0;
}
```

| | output |
|---|---|
| hosts (the expected text; GNU `arm-none-eabi-as` assembles `61 62 63 00` for this macro) | `abc` |
| tcc -O0, -O1, -Os | `\x0bal` |

Judge verdict `o0` (out/str.c). -O1 and -Os run with `tcc_run` give the same. Verified with `arm-none-eabi-as -mcpu=cortex-m33`: `.data` holds `61 62 63 00`.

## Root cause
Pass: none (integrated assembler).
`source/frontend/tccasm.c:tcc_assemble_internal`, lines 1546-1579: an argument is replaced only where a body token
equals `m->args[i]` (line 1559). A string token is one token, copied unchanged at line 1578. The body is collected in
`asm_parse_directive` (`.macro`) as tokens too.
Missing condition: every `\arg` written in the body, including one inside a string literal, must be replaced.

Same expansion loop as asm-macro-substitutes-bare-identifier.md (which replaces too much: a bare identifier); this
one replaces too little, and a fix of that report (keeping the `\` marker on body tokens) does not reach string tokens.

## Regression lock
None.

## Likely fix
At expansion, rewrite string tokens that contain `\name` of an argument with the argument's spelling (before escape
processing), or keep the macro body as text and substitute textually as GAS does.

**Fix complexity:** M

## Fix (ready to verify)

- Problem: `source/frontend/tccasm.c` collected a `.macro` body as tokens with the strings already parsed
  (`PARSE_FLAG_TOK_STR` on), and the expansion replaced only a body *token* equal to an argument's name. A string is
  one token, so `.asciz "\val"` was copied unchanged — and its escape processing had already folded `\v` into a
  vertical tab, so no `\arg` was left to find.
- Change: the body is collected with `PARSE_FLAG_TOK_STR` cleared, so a string of the body is kept as its raw text
  (`TOK_PPSTR`, quotes included). At expansion such a token goes through `asm_macro_subst_string`, which replaces every
  `\name` naming an argument with the argument's text (`asm_macro_arg_text`: the spelling of the tokens the call
  wrote), and keeps the result a raw token — `next()` parses the expanded body's PPSTR back into a string token, so
  the substitution happens before the string's escapes. A `\name` of no argument, and a bare argument name in a
  string, stay the text they are; `\arg` outside a string is substituted as before.
- Test: tests/ir_tests/1008_asm_macro_arg_in_string.c (fails on the unfixed compiler at -O0, -O1, -O2 and -Os: the
  reproducer prints a vertical tab and `al` instead of `abc`). It keeps the neighbouring cases the fix must not
  break: `\arg` in a normal operand position, a bare argument name inside a string, a body string with no `\arg`
  reference and its escapes, and a numeric argument substituted into a string. Nested macros that pass `\arg` on
  (`outer zz` → `inner \w` → `.asciz "\w"`) were checked by hand against the object file.
- Code size: finish.py — `-O1 7291260 -> 7291260 (+0)`, `-O2 6215960 -> 6215960 (+0)`, `-Os 6055194 -> 6055194 (+0)`;
  no function smaller, no function bigger, no function grew. (`new 2` at each level: `main` and `prbytes` of the new
  test file, which the base has no object for.)
- Not covered: the fix moves the diagnostic of a *malformed* escape inside a `.macro` body string (e.g. `\x` with no
  hex digits) to the line where the macro is invoked, and says nothing for a macro never invoked — reported as
  docs/bugs/asm-macro-body-string-bad-escape-diagnosed-at-invocation.md. `.macro` default arguments
  (`.macro m a, b=2`) remain another open report: docs/bugs/asm-macro-default-arguments-rejected.md.
