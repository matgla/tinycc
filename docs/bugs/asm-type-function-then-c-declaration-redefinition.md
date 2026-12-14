# After `.type f, %function` in asm, a later C declaration of `f` is refused: "redefinition of 'f'"

**Status:** open · **Severity:** rejects valid · **Found:** 2026-12-13 (Sonnet review of `asm_parse_directive`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A file-scope asm function typed with `.type` cannot be declared afterwards in C. Without the `.type` line, or with the declaration first, it compiles. Both orders of `.type` and the label fail.

## Reproducer
`out/n.c`:

```c
// expect: 7
#include <stdio.h>
__asm__(".syntax unified\n"
        ".thumb\n"
        ".text\n"
        ".balign 4\n"
        ".global seven\n"
        ".type seven, %function\n"
        "seven:\n"
        " movs r0, #7\n"
        " bx lr\n");
int seven(void);
int main(void)
{
  printf("%d\n", seven());
  return 0;
}
```

gcc compiles it (expected output `7`). tcc: `n.c:12: error: redefinition of 'seven'`; judge: `error`.

Pass: none (integrated assembler), so the result does not depend on the -O level.

## Root cause
`asm_parse_directive`, `case TOK_ASMDIR_type` (lines 1099-1100) sets `sym->type.t` to `VT_ASM_FUNC` in place of `VT_ASM`. `VT_ASM_FUNC` is `VT_VOID | 3 << VT_STRUCT_SHIFT` (tcc.h:3553), so `IS_ENUM_VAL(sym->type.t)` (tcc.h:3538, `== 3 << VT_STRUCT_SHIFT`) is true for it. `patch_type` (`source/frontend/gen/sym/attr_merge.c:378`) takes `IS_ENUM_VAL` as "already defined" even for an `extern` redeclaration, and the label has cleared `VT_EXTERN`, so line 389 reports the redefinition. Read from the source; consistent with the controls: without `.type` (type stays `VT_ASM`) the same code compiles, and `.type` without a label (VT_EXTERN still set) compiles too.

Missing condition: an asm-only symbol, typed or not, must be redeclarable from C.

## Regression lock
none

## Likely fix
In `patch_type`, test `IS_ENUM_VAL(sym->type.t) && !IS_ASM_SYM(sym)` (symtab.c:1184-1186 already separates the two).

**Fix complexity:** S
