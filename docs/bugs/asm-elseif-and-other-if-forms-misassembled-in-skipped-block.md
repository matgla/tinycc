# `.elseif` and unsupported `.ifXX` forms are invisible to the conditional skipper: the wrong branch is assembled, silently

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-13 (Sonnet review of `asm_parse_directive`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
In a block being skipped, `.elseif` is ignored (so `.else` is taken instead), and a nested `.ifeq`/`.ifne`/`.ifc`/... does not raise the depth (so its `.endif` closes the outer block). Outside a skipped block these directives are not implemented at all.

## Reproducer
`out/e.c`:

```c
// expect: 2 9
#include <stdio.h>
__asm__(".syntax unified\n"
        ".thumb\n"
        ".data\n"
        ".global tab_e\n"
        "tab_e:\n"
        ".if 0\n"
        ".long 1\n"
        ".elseif 1\n"
        ".long 2\n"
        ".else\n"
        ".long 3\n"
        ".endif\n"
        ".long 9\n"
        ".text\n");
extern int tab_e[];
int main(void)
{
  printf("%d %d\n", tab_e[0], tab_e[1]);
  return 0;
}
```

`out/f.c`:

```c
// expect: 9 10
#include <stdio.h>
__asm__(".syntax unified\n"
        ".thumb\n"
        ".data\n"
        ".global tab_f\n"
        "tab_f:\n"
        ".ifdef not_defined_anywhere\n"
        ".ifeq 0\n"
        ".endif\n"
        ".long 1\n"
        ".endif\n"
        ".long 9\n"
        ".long 10\n"
        ".text\n");
extern int tab_f[];
int main(void)
{
  printf("%d %d\n", tab_f[0], tab_f[1]);
  return 0;
}
```

e.c: expected (GNU as) `2 9`, tcc prints `3 9`. f.c: expected `9 10`, tcc prints `1 9`. Judge: `o0` for both. Verified on QEMU: the same wrong output at -O0, -O1, -O2 and -Os.

Pass: none (integrated assembler), so the result does not depend on the -O level.

## Root cause
`source/frontend/tccasm.c: asm_skip_conditional` (lines 649-657) counts only `.if/.ifdef/.ifndef`, and `asm_parse_directive` has no `.elseif` or other `.ifXX` cases (no tokens in tcctok.h).

Missing condition: every GAS conditional opener and `.elseif` must be recognised while skipping.

## Regression lock
none

## Likely fix
Add the tokens; implement them, or at least count every `.if*` in the skipper and reject `.elseif` with an error.

**Fix complexity:** M
