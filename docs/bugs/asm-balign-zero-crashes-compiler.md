# `.balign 0` segfaults the compiler

**Status:** open · **Severity:** crash · **Found:** 2026-12-13 (Sonnet review of `asm_parse_directive`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
GAS treats `.balign 0` as no alignment. tcc dies with SIGSEGV.

## Reproducer
`out/a.c`:

```c
// expect: 11 22 33
#include <stdio.h>
__asm__(".data\n"
        ".global tab_a\n"
        "tab_a:\n"
        ".long 11\n"
        ".long 22\n"
        ".balign 0\n"
        ".long 33\n"
        ".text\n");
extern int tab_a[];
int main(void)
{
  printf("%d %d %d\n", tab_a[0], tab_a[1], tab_a[2]);
  return 0;
}
```

GNU as: `.data` holds `0b000000 16000000 21000000` (prints `11 22 33`). `armv8m-tcc -c a.c`: Segmentation fault (rc 139); judge: `error`.

Pass: none (integrated assembler), so the result does not depend on the -O level.

## Root cause
`source/frontend/tccasm.c: asm_parse_directive` (lines 695-702). `n = 0` passes `(n & (n - 1)) != 0`; then `offset = (ind + n - 1) & -n` is 0 and `size = -ind`, which goes to `section_ptr_add`/`memset`.

Missing condition: `n == 0` must mean no alignment (size 0) before the offset is computed.

## Regression lock
none

## Likely fix
Treat `n == 0` as 1.

**Fix complexity:** S
