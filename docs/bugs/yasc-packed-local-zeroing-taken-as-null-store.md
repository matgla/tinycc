# yasc: a packed local struct with a pointer member is rejected, its byte-wise zeroing is taken as a null store

**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-08 (Sonnet review of `init_putz`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
An automatic object is zeroed by `init_putz` before its initializer runs. On the word path (size a multiple of 4,
at most 32) the zeroing stores are recorded with `tcc_ir_lt_note_init_store(..., -1)`, so the yasc lifetime checker
does not take them for a null stored into a member that is not `?`. The byte path (size not a multiple of 4, at
most 16: packed structs, odd char arrays) emits the same zeroing as byte stores and records nothing. In yasc
(`-Wlifetime` is an error there and cannot be lowered) every such local whose struct has a non-`?` pointer member is
rejected, even when the initializer sets that member.

## Reproducer
`out/y2n.c`:

```c
#pragma yasc
#pragma comment(option, "-Wlifetime")
#pragma comment(option, "-Werror")
#include <stdio.h>
// expect: 7 0
struct __attribute__((packed)) S { int *p; char n; };
int g = 7;
__attribute__((noinline)) static void f(void){ struct S s = { &g, 0 }; @discard(printf("%d %d\n", *s.p, s.n)); }
int main(void){ f(); return 0; }
```

| build | result |
|---|---|
| expected (`// expect:`) | `7 0` |
| tcc -O0 (judge); `out/y2l.c` at -O0, -O1, -O2 | `error: a null pointer is stored in 's.p', which is not '?'` |
| same struct with `aligned(4)` in place of `packed` (8 bytes, word path) | compiles |
| `out/y1l.c` (unpacked `{int *p; int n;}`, word path) | `7 0` |
| packed struct grown to 34 bytes (memset path) | `7 0` |

Judge verdict `error` (also `out/y2l.c`, the designated form `{ .p = &g }`). A direct `armv8m-tcc -O0 -c` of the
same struct without the two pragmas and without `stdio.h` also fails (with `-Wno-lifetime` too: "-Wlifetime is an
error in yasc and cannot be lowered"). The judge passes `out/y2.c` (no pragmas); inference, not checked: its build
lowers the diagnostic.

IR before optimization: `0000-0004: StackLoc[-8..-4] <-- #0 [STORE]` (five byte stores from init_putz), then
`0005: StackLoc[-8] <-- GlobalSym(g) [STORE]`.

## Root cause
Pass: none (yasc lifetime checker, front end). `source/frontend/gen/init/initializer.c:init_putz`: the word path
(lines 357-387) calls `tcc_ir_lt_note_init_store(ir, clear_from, next, -1)` at line 386; the byte path (lines
388-419) does not. `source/ir/lifetime.c:4661` then reports the byte stores of `#0` into `s.p`, because
`lt_in_clear` (3993) finds no clear record for them. Missing condition: the byte-path zeroing is recorded as a clear
like the word path.

## Regression lock
none

## Likely fix
In the byte branch take `clear_from = tcc_state->ir->next_instruction_index` before the loop and, after it, call
`tcc_ir_lt_note_init_store(tcc_state->ir, clear_from, tcc_state->ir->next_instruction_index, -1)` under the same
`tcc_state->yasc && tcc_state->ir->lt_on` test.

**Fix complexity:** S
