# -Wuninitialized: an uninitialised `switch` value is reported at the line after the switch body, not at the `switch`

**Status:** open · **Severity:** diagnostic (wrong line) · **Found:** 2026-12-13 (Sonnet review of `un_check`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The warning for `switch (sw)` with `sw` never written points at the statement after the closing brace.

## Reproducer
`out/sl.c` (judge `o0`):
```c
// diag: -Wuninitialized
volatile int g;
__attribute__((noinline)) int f(void)
{
  int sw;
  switch (sw) // expect-warning: 'sw' is used uninitialized
  {
  case 1:
    g = 1;
    break;
  default:
    g = 2;
    break;
  }
  return 0;
}
int main(void) { return f(); }
```
| | line of `'sw' is used uninitialized` |
|---|---|
| expected | 6 |
| tcc -O0, -O1, -O2, -Os | 15 |

## Root cause
Pass: none (front end). The dispatch (the value copy and the compare chain or jump table) is emitted after the case
bodies (source/frontend/gen/stmt/block.c, around `block_switch_value_copy` / `gcase`), and `tcc_ir_put` stamps
`file->line_num` of that moment (source/ir/gen/put.c:377). `un_check` reports the reading instruction's `line_num`
(source/ir/lifetime.c:7740).

Missing condition: the dispatch instructions must carry the `switch` statement's line (`line0`, already known there).

## Regression lock
none

## Likely fix
Stamp the dispatch instructions with `line0` (set the line for the emission, or patch `line_num` of the instructions
from `c` on). Check what this does to -g line tables.

**Fix complexity:** S
