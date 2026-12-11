# `__attribute__((__naked__))` is ignored: only the `naked` spelling is known

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `parse_attribute`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`parse_attribute` knows `naked` (TOK_NAKED1) but has no `__naked__` token, so the double-underscore spelling falls
into the "unknown attribute, skip" path. The function then gets a normal prologue, and an asm body that relies on the
entry state (arguments on the stack at `[sp]`, `lr`) reads the wrong data. Every other handled attribute accepts both
spellings.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline, __naked__)) int f(int a, int b, int c, int d, int e) { __asm__("ldr r0, [sp]\n bx lr"); }
int main(void) { printf("%d\n", f(1, 2, 3, 4, 55)); return 0; }
```
(`out/nk4.c` is this function with unrelated padding declarations and a C fallback for the x86 hosts; arm-none-eabi-gcc
honours `__naked__` and returns the 5th argument.)

| | output |
|---|---|
| hosts (C fallback `return e`) | `55` |
| tcc -O0 | `-2147482092` |
| tcc -O1, -O2, -Os | `55` (no frame is set up, so the body happens to work) |
| tcc -O0 with `naked` instead of `__naked__` | `55` |

## Root cause
Pass: none (front end).
source/frontend/tcctok.h:190 defines only `DEF(TOK_NAKED1, "naked")`; source/frontend/gen/decl/attribute.c:748
(`parse_attribute`) and :595 (`__has_attribute`) test only TOK_NAKED1.
Missing condition: `__naked__` must set `ad->a.naked` like `naked`.

## Regression lock
none

## Likely fix
Add `DEF(TOK_NAKED2, "__naked__")` and `case TOK_NAKED2:` next to TOK_NAKED1 at attribute.c:595 and :748.

**Fix complexity:** S
