# `.macro m a:vararg` is refused: the `vararg` attribute is not implemented

**Status:** open · **Severity:** rejects valid · **Found:** 2026-12-14 (while fixing `asm-macro-default-arguments-rejected.md`, whose parameter list now parses GAS attributes) · **Reported by:** qwen3.8-flash-next-iq3_xxs

## Summary

`.macro` accepts `:req`, `:!req` and `:novar` on a parameter, but `:vararg` — the
attribute that makes the last parameter collect the rest of the call — is named
in an error, so a macro written for it cannot be defined at all.

## Reproducer

`va.c` (every -O level; the integrated assembler, so the result does not depend
on the level):

```c
__asm__(".data\n"
        ".macro va a:vararg\n"
        ".byte \\a\n"
        ".endm\n"
        "va 1, 2, 3\n"
        ".text\n");
int main(void){return 0;}
```

GNU as collects `1, 2, 3` into `a` and emits `01 02 03`. tcc:
`error: unsupported macro argument attribute 'vararg'`.

## Root cause

`asm_parse_directive`, `case TOK_ASMDIR_macro`: the attribute check accepts
`req` (with its `!` negation) and `:novar` and errors on any other name.
`vararg` is not stored in `AsmMacro`, and the argument collection in
`tcc_assemble_internal` splits the call at every `,`, so it has no way to hand
one parameter the whole rest of the line either.

## Regression lock

none

## Likely fix

Keep a per-parameter `vararg` flag in `AsmMacro` and, at the call, let the last
parameter keep the commas that follow it (one token string instead of one per
comma).
