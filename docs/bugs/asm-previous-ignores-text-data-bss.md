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
tests/ir_tests/1010_asm_previous_after_text_data_bss_switch.c (the Summary reproducer plus a `.text`-switch
variant) and tests/ir_tests/1011_asm_previous_after_popsection.c (the popsection example plus the reviewer's
no-preceding-`.section` variant).

## Likely fix
Set `last_text_section = cur_text_section` in `use_section1` (or in each switching case). `.popsection` has to restore the value saved at the push, so fix it together with
asm-popsection-wrong-section-prev-pointer-not-stack.md: the push stack entry holds (section, previous section).

**Fix complexity:** S

## Fix (ready to verify)

- Problem: the report's missing condition has two halves — every section switch records the section it leaves,
  and `.popsection` restores the previous section that was current at its push. The first fix (dd17cb96) did the
  first half for `.text`/`.data`/`.bss` (correct, kept: without it the Summary reproducer's `.long 2` went outside
  `.data.one`, printing `1 0` instead of `1 2`), but for `.popsection` it recorded the section the pop *leaves*
  (`last_text_section = cur_text_section` before `pop_section()`) — the wrong half. `.previous` after a pop then
  returned to the pushed section instead of the section saved at the push: the Summary's popsection example still
  failed (the `.long 3` landed in `.b`, GNU as puts it in `.text`), and a case the base got right regressed —
  `.pushsection .b` / `.long 2` / `.popsection` / `.previous` / `.long 3` with no preceding `.section` put the
  long in `.b` instead of `.text`.
- Change (root): the push stack entry now owns (section, previous section), as the Likely fix says.
  `push_section` pushes (the section current at the push, `last_text_section` at the push) on a new file-static
  stack, then records the section it leaves like every other switch; `pop_section` pops the latest entry and
  restores both the section and the `.previous` target with it, so `.previous` after a pop returns to the section
  saved at the push (GNU as). A push made before any section switch saved no target; the restored section is then
  its own `.previous` target — the no-op swap the state before the push had, which is what the base assembled and
  GNU as places identically (GNU as warns and ignores `.previous` without a corresponding `.section` there). The
  wrong line in the `TOK_ASMDIR_popsection` case is dropped; the `.text`/`.data`/`.bss` recording stays, and with
  it the first fix's side effect: `.data` + `.long` + `.previous` with no earlier `.section` is still accepted and
  the second `.long` still lands in the initial `.text` section (re-verified). The one-`prev`-pointer-per-section
  mechanism is gone — `Section.prev` (tcc.h) removed, since `pop_section` no longer reads whatever section is
  current — and `tcc_asm_cleanup` frees the stack like `last_text_section`.
- Side effect, same root cause: the sibling open report
  asm-popsection-wrong-section-prev-pointer-not-stack.md's reproducers now assemble as GNU as does (verified
  against host gas placement: its p4 case puts `b1` back in `.sb`, gap 4 — on the unfixed base `b1` went to
  `.data` — and its p2 double-push case assembles instead of failing ".popsection without .pushsection" on the
  base's one-pointer pop). That report is left open for its own verification; only these directive-placement
  symptoms are touched, nothing in its scope about symbol handling or the rest.
- Test: tests/ir_tests/1011_asm_previous_after_popsection.c — the Summary's popsection example and the
  reviewer's no-preceding-`.section` variant; the stray `.long` is caught by labels in the section the asm
  started in. Fails on the unfixed base at -O0/-O1/-O2/-Os (`1 2 30` vs expected `1 2 3`: case 1's stray goes
  to `.a`, and case 2's stray lands on the `caught` label, since base's case 1 leaves `.text`'s offset at 0
  where both labels sit) and on the first fix (`1 2 <code word>` vs `1 2 3`: both strays land in the pushed
  sections, so nothing is written at `caught`), passes at all four after.
  The first fix's test 1010 is kept and still passes at all four levels.
- Code size: finish.py totals — IR suite 19836 passed / 0 failed, golden IR ok, ASan+LSan suite ok (no leak
  from the stack); code bytes +0 at -O1/-O2/-Os, no function grew (the change is in the assembler's directive
  handling, off the codegen path; the only new output functions are the two tests' own).
