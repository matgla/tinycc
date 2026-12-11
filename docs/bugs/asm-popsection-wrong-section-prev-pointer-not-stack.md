# `.popsection` returns to the wrong section: the push stack is one `prev` pointer per section

**Status:** open · **Severity:** correctness (miscompile: data assembled into the wrong section; also valid assembly rejected) · **Found:** 2026-12-09 (Sonnet review of `push_section`/`pop_section`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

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
