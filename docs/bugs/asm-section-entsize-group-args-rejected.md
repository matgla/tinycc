# `.section name,"aMS",%progbits,1` (and `"axG",%progbits,grp,comdat`) is refused

**Status:** ready to verify · **Severity:** rejects valid · **Found:** 2026-12-13 (Sonnet review of `asm_parse_directive`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
Arguments after the section type are not consumed. Compiler-generated assembly uses them for mergeable strings and COMDAT groups.

## Reproducer
`out/i.c`:

```c
// expect: 120
#include <stdio.h>
__asm__(".syntax unified\n"
        ".thumb\n"
        ".section .rodata.str1.1,\"aMS\",%progbits,1\n"
        ".global tab\n"
        "tab: .asciz \"x\"\n"
        ".text\n");
extern unsigned char tab[];
int main(void)
{
  printf("%d\n", tab[0]);
  return 0;
}
```

GNU as accepts it (expected `120`). tcc: `error: end of line expected`; judge: `error`.

Pass: none (integrated assembler), so the result does not depend on the -O level.

## Root cause
`asm_parse_directive`, `case TOK_ASMDIR_section` (lines 1162-1168): after `%type` nothing else is read.

Missing condition: entsize, group name and linkage arguments must be consumed.

## Regression lock
none

## Likely fix
Skip (or honour) the remaining arguments.

**Fix complexity:** S

## Fix (ready to verify)

- Problem: `asm_parse_directive`, `case TOK_ASMDIR_section` / `TOK_ASMDIR_pushsection`
  (`source/frontend/tccasm.c`): after the section type (`@`/`%` + type) the parser stopped, so any further
  arguments — an entsize (`,1`), a COMDAT group name and linkage (`,grp,comdat`) — were left unread and the
  end-of-line check (`expect("end of line")`) refused the directive.
- Change: after the type token, skip the remaining `,`-separated arguments up to the end of the line
  (`;` / linefeed / EOF), so `.section name,"aMS",%progbits,1` and `.section name,"axG",%progbits,grp,comdat`
  parse. tcc has no COMDAT groups, so the arguments are skipped, not honoured; the section flags already read
  from the flags string are all the section needs. The 2-arg and 3-arg forms are untouched (the skip loop only
  runs when a `,` follows the type).
- Test: `tests/ir_tests/1010_asm_section_entsize_group_args.c` — the report's reproducer, unchanged (case 1),
  plus neighbouring forms: the 3-arg `%progbits` form (case 2), the COMDAT group form (case 3), and the same
  extra arguments through `.pushsection`/`.popsection` (case 4). On the unfixed compiler the build fails at
  **every** level (-O0/-O1/-O2/-Os) with `error: end of line expected` (this is an integrated-assembler / front
  end defect, so it is -O independent); on the fixed compiler it builds and prints the expected `120 7 9 121`
  at all four levels. Note: `bench/basecheck.py` reports the base as `ERROR`, not `FAIL`, because it compares
  runtime stdout and a failed compile produces none — the base genuinely cannot compile the file (shown directly:
  base `armv8m-tcc -c` returns rc=1 with `error: end of line expected` at the three extra-arg directives, fixed
  compiler rc=0). That build failure is the bug, and is the failure mode `bench/TESTS.md` prescribes for a
  "rejects valid code" defect.
- Code size: `python3 bench/finish.py` — totals unchanged at every level (-O1 7293692 -> 7293692, -O2
  6218454 -> 6218454, -Os 6057684 -> 6057684, each +0 / +0.000%), 0 functions smaller, **0 functions bigger,
  "no function grew"**. The fix is in the assembler front end's token skipping and does not touch codegen, so no
  existing function's size can change; the two "new" functions optdiff lists are `main` and the `com` data label
  in `.text.grp` from the added test file itself (absent from the base CSV), not a codegen change.
- Not covered: the sibling shape `.section name,"aS",@progbits` is still refused. On ARM `@` starts a line
  comment, so the type never arrives as a token and the parser then swallows the next directive — a different
  missing check (a trailing `,` whose type is absent), not the one this report describes. Filed as
  `docs/bugs/asm-section-dot-type-after-comment-rejected.md` (open) and deliberately not fixed here.
