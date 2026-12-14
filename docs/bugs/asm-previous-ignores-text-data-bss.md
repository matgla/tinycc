# `.previous` does not know about `.text`/`.data`/`.bss` switches and returns to the wrong section

**Status:** ready to verify · **Severity:** correctness (miscompile) · **Found:** 2026-12-13 (Sonnet review of `asm_parse_directive`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`.previous` must swap with the section that was current before the last section switch. Only `.section`/`.pushsection` record it, so after `.data` it goes elsewhere and data lands in the wrong section.

## Reproducer
`out/d.c`:

```c
// expect: 1 2
#include <stdio.h>
__asm__(".section .data.one,\"aw\"\n"
        ".global tab_d\n"
        "tab_d:\n"
        ".long 1\n"
        ".data\n"
        ".long 100\n"
        ".previous\n"
        ".long 2\n"
        ".text\n");
extern int tab_d[];
int main(void)
{
  printf("%d %d\n", tab_d[0], tab_d[1]);
  return 0;
}
```

Expected (GNU as: `.data.one` holds `1, 2`) `1 2`; tcc prints `1 0` (the `.long 2` went to another section). Judge: `o0`. Verified on QEMU: the same wrong output at -O0, -O1, -O2 and -Os. With no earlier `.section`, `.data` + `.long 1` + `.previous` is refused: "no previous section referenced" (GNU as accepts).

Pass: none (integrated assembler), so the result does not depend on the -O level.

`.popsection` has the same gap. `.section .a,"aw"` / `.long 1` / `.pushsection .b,"aw"` / `.long 2` / `.popsection` / `.previous` /
`.long 3`: GNU as puts the 3 in `.text` (the previous section saved by the push), tcc in `.a`.

## Root cause
`asm_parse_directive`: the `.text/.data/.bss` case (line 1014, `use_section`) and `.popsection` do not set `last_text_section`; only line 1170 (`.section`/`.pushsection`) and `.previous` itself do.

Missing condition: every section switch records the section left, and `.popsection` restores the previous section that was current at its push.

## Regression lock
none

## Likely fix
Set `last_text_section = cur_text_section` in `use_section1` (or in each switching case). `.popsection` has to restore the value saved at the push, so fix it together with
asm-popsection-wrong-section-prev-pointer-not-stack.md: the push stack entry holds (section, previous section).

**Fix complexity:** S

## Fix (ready to verify)

- Problem: in `asm_parse_directive` (`source/frontend/tccasm.c`), the `.text`/`.data`/`.bss` case and `.popsection`
  switched `cur_text_section` without recording the section they left in `last_text_section`, so a later `.previous`
  returned to a stale section and the following data landed in the wrong section (the reproducer's `.long 2` went
  outside `.data.one`, printing `1 0` instead of `1 2`).
- Change: both cases now set `last_text_section = cur_text_section` before switching, like `.section`/`.pushsection`
  already did — every section switch records the section it leaves. Side effect, as GNU as: `.data` + `.long` +
  `.previous` with no earlier `.section` is no longer refused with "no previous section referenced"; the `.previous`
  returns to the initial `.text` section (verified: tcc now assembles it and places the second `.long` in `.text`,
  matching the host gas placement).
- Test: tests/ir_tests/1010_asm_previous_after_text_data_bss_switch.c — the report's reproducer (`.section .data.one`
  → `.data` → `.previous` → `.long 2`) plus a `.text`-switch variant that must keep working. Fails on the unfixed
  compiler at -O0, -O1, -O2 and -Os (`1 3` vs expected `1 2`), passes at all four after the fix.
- Code size: finish.py totals — IR suite 19834 passed / 0 failed, golden IR ok, ASan+LSan suite ok; code bytes
  +0 at -O1/-O2/-Os, no function grew (the fix only adds a pointer store in two asm-directive cases, off the hot path).
- Not covered: the Summary's `.popsection` example still does not match GNU as. With this fix `.previous` after a
  `.popsection` returns to the section the pop left (`.b`), while GNU as returns to the previous section saved at the
  push (`.text`); getting that right needs the push stack entry (section, previous section), which is the separate
  open report asm-popsection-wrong-section-prev-pointer-not-stack.md (pop_section reading `cur_text_section->prev`
  instead of the latest push's saved section). Left unfixed here by design.
