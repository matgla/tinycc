# `.popsection` returns to the wrong section: the push stack is one `prev` pointer per section

**Status:** ready to verify · **Severity:** correctness (miscompile: data assembled into the wrong section; also valid assembly rejected) · **Found:** 2026-12-09 (Sonnet review of `push_section`/`pop_section`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
GNU as keeps a stack of pushed sections: `.popsection` goes back to the section saved by the latest
`.pushsection`. tcc stores the saved section in `Section.prev` of the section pushed, and `.popsection` reads the
`prev` of whatever section is current. After a `.section` switch between push and pop, or when the same section is
pushed twice, the pop goes to the wrong section (wrong code) or finds no `prev` and fails.

## Reproducer
`out/p4.c` (judge: `o0`):
```c
#include <stdio.h>
#include <stdint.h>
__asm__(".data\n"
        ".pushsection .sa,\"aw\"\n"
        ".section .sb,\"aw\"\n"
        ".global b0\n.balign 4\nb0: .long 10\n"
        ".pushsection .sc,\"aw\"\n"
        ".long 99\n"
        ".section .sa,\"aw\"\n"
        ".popsection\n"                     /* GNU as: back to .sb */
        ".global b1\nb1: .long 11\n"
        ".text\n");
extern int b0, b1;
__attribute__((noinline)) int gap(int *a, int *b)
{
  return (int)((uintptr_t)b - (uintptr_t)a);
}
int main(void)
{
  printf("%d\n", gap(&b0, &b1));
  printf("%d\n", b1);
  return 0;
}
```
| | output |
|---|---|
| hosts (gcc, clang) | `4` `11` |
| tcc -O0 | `-760` `11` |
| tcc -O2 | `-760` `11` |

`arm-none-eabi-objdump -t` of the tcc object: `b0` in `.sb`, `b1` in `.data` (the pop read `.sa->prev`, which is
`.data`, saved by the first push; the top of the stack is `.sb`).

Second symptom, `out/p2.c` (judge: `error`): pushing the same section twice,
`.text / .pushsection .mydata / ... / .pushsection .mydata / ... / .popsection / ... / .popsection`, which gcc
assembles (output `1 2 3 4`), fails in tcc with `error: .popsection without .pushsection`: the second push sets
`.mydata->prev = .mydata`, the first pop clears it, the second finds NULL.

## Root cause
Pass: none (integrated assembler). `source/frontend/tccasm.c:push_section` line 620 `sec->prev = cur_text_section;`
saves into the pushed section; `pop_section` lines 626-629 reads and clears `cur_text_section->prev`, the current
section's, not the latest push's.
Missing condition: the pop has to take the section saved by the most recent push, whatever section is current.

## Regression lock
none

## Likely fix
Keep a real stack of saved sections (a dynarray in TCCState, pushed by `.pushsection`, popped by `.popsection`,
reset per assembly unit) instead of `Section.prev`; `.previous` handling is separate (`last_text_section`).

**Fix complexity:** M

## Fix (ready to verify)

- Problem: `push_section` saved the section it left into `Section.prev` of the section being pushed, and
  `pop_section` read and cleared `cur_text_section->prev` — the field of whatever section is current. A `.section`
  between a push and its pop leaves that field in a section the pop does not read, so the pop went to an older saved
  section (reproducer 1: `.sa->prev`, i.e. `.data`, instead of `.sb`). Pushing the same section twice wrote
  `.mydata->prev = .mydata`, the first pop cleared it and the second found NULL, so valid assembly was refused
  (reproducer 2).
- Change: `.pushsection`/`.popsection` now use a real stack, as GNU as does. `source/frontend/tccasm.c` keeps a
  `PushedSection` chain (newest first): the push records the section that was current, the pop takes the top of the
  chain whatever section is current, and the error for an empty chain is unchanged. The chain is freed with the unit in
  `tcc_asm_cleanup`, next to the asm macros and `last_text_section`, so an unbalanced `.pushsection` cannot dangle
  into the next unit. `Section.prev` is removed from `tcc.h` — nothing else read it. `.previous`
  (`last_text_section`) is untouched. `tests/unit/arm/armv8m/test_tccasm.c:test_asm_parse_directive_push_and_popsection`
  asserted the `prev` field; it now asserts the pop target after a `.section` switch and the two pops of a section
  pushed twice.
- Test: `tests/ir_tests/1010_asm_popsection_returns_to_last_pushed_section.c` — the reproducer unchanged, plus a
  three-push/`.section`-switch case and the balanced two-section case the fix must keep. basecheck on the unfixed
  compiler: FAIL at -O0, -O1, -O2 and -Os (line 1: got `-776`, expected `4`); on the fixed one: PASS at all four.
  `tests/ir_tests/1011_asm_pushsection_same_section_twice.c` — reproducer 2: the unfixed compiler does not assemble
  it at any level (`error: .popsection without .pushsection`, rc 1), the fixed one prints `1 2 3 4` with the two
  gaps `4` and `4`, at -O0/-O1/-O2/-Os. basecheck reports a failed compile as `ERROR`, not as a wrong-output `FAIL`,
  so finish.py lists 1011 under "NOT FAILING ON THE BASE"; the transcript in the previous sentence is what it means.
  Suite: 19836 passed / 201 skipped / 2 xfailed, golden IR ok, ASan + LSan 19761 passed / 265 skipped / 2 xfailed —
  no new failure.
- Code size: finish.py totals `-O1 7293692 -> 7293692 (+0, +0.000%)`, `-O2 6218454 -> 6218454 (+0)`,
  `-Os 6057684 -> 6057684 (+0)`; smaller 0, bigger 0 — no function grew. The fix is in the integrated assembler: it
  moves data between sections and changes no generated function.
- Not covered: `.previous` still ignores the `.text`/`.data`/`.bss` switches and `.popsection`
  (docs/bugs/asm-previous-ignores-text-data-bss.md, which names this report as its precondition — its "the push
  stack entry holds (section, previous section)" is not done here). A `.popsection` with nothing pushed is still a
  hard error where GNU as warns and assembles on; that is now its own report,
  docs/bugs/asm-popsection-without-pushsection-is-a-hard-error.md.
