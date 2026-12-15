# `__attribute__((,unused))` and `__attribute__((unused,,noinline))` are rejected: empty attribute list entries fail

**Status:** open · **Severity:** correctness (rejects valid code, every level) · **Found:** 2026-12-14 (review of `parse_attribute`) · **Reported by:** Gemini 3.1 Pro (Antigravity)

## Summary
GCC and Clang allow empty comma-separated entries inside `__attribute__((...))` (such as `__attribute__((,unused))` or `__attribute__((unused,,noinline))`). `parse_attribute` requires an attribute identifier on every loop iteration after skipping `(`, `(`, or `,`, so any leading or doubled comma fails with `error: attribute name expected`.

## Reproducer
`/tmp/tinycc-review/attr_empty.c`:
```c
#include <stdio.h>
void __attribute__((,unused)) f(void) {}
void __attribute__((unused,,noinline)) g(void) {}
int main(void) { f(); g(); printf("ok\n"); return 0; }
```
- `gcc -c` and `clang -c`: `rc=0`.
- `armv8m-tcc -ccompat -O0 -c`: fails (`rc=1`) with `error: attribute name expected` on lines 2 and 3.

## Root cause
Pass: none (front end attribute parser). `source/frontend/gen/decl/attribute.c`, `parse_attribute`, lines 647-651:
```c
while (tok != ')')
{
  if (tok < TOK_IDENT)
    expect("attribute name");
```
Unlike `parse_c23_attribute` (lines 501-505, which skips `tok == ','` with `next(); continue;`), `parse_attribute` has no check for an empty `,` entry.

Missing condition: a comma inside `__attribute__((...))` starts an empty entry that should be skipped rather than rejected.

## Regression lock
none.

## Likely fix
In `parse_attribute` (`attribute.c:649`), add `if (tok == ',') { next(); continue; }` before `if (tok < TOK_IDENT)`.

**Fix complexity:** S
