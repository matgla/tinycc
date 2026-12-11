# C23 `[[gnu::aligned(N)]]` and `[[gnu::packed]]` are silently ignored: wrong alignment and layout

**Status:** open · **Severity:** correctness (miscompile: wrong layout, no diagnostic) · **Found:** 2026-12-10 (Sonnet review of `parse_decl_attributes`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`parse_c23_attribute` hands a `gnu::`-prefixed name only to `parse_checked_attribute`, which knows the checked
attributes (malloc, nonnull, format, access, deprecated, ...) but none of the attributes that only `parse_attribute`
implements (`aligned`, `packed`, `section`, `noinline`, ...). Such an attribute is skipped with its arguments and no
warning, so the object or struct gets the default alignment / layout. The same attributes spelled
`__attribute__((...))` work (`parse_attribute` has the cases).

## Reproducer
```c
#include <stdio.h>
struct [[gnu::packed]] P { char c; int i; };
struct [[gnu::aligned(16)]] A { char c; };
int g3 [[gnu::aligned(512)]] = 7;
int main(void) {
  printf("%d\n", (int)sizeof(struct P));
  printf("%d\n", (int)sizeof(struct A));
  printf("%d\n", (int)__alignof__(g3));
  return 0;
}
```

| | sizeof P | sizeof A | alignof g3 |
|---|---|---|---|
| gcc -O2, clang -O2 (host) | `5` | `16` | `512` |
| tcc -O0, -O1 (QEMU, `tcc_run`) | `8` | `1` | `4` |

Judged programs: out/c1.c (the two structs, `o0`: hosts `5 16`, tcc -O0 `8 1`); out/a4.c and out/a3.c (`g3`'s address
tested `% 512`, `o0`: hosts `1`, tcc -O0 `0`). The address test depends on where `g3` happens to land (out/a2.c, the
same declaration alone, judged `same`), so the reproducer prints `__alignof__` instead; with the address test in
place of `__alignof__` this program printed `8 1 1` at -O0, -O1, -O2 and -Os (the address happened to be 512-aligned).

## Root cause
Pass: none (front end, every level).
- source/frontend/gen/decl/attribute.c:532-533 (`parse_c23_attribute`):
  `else if (prefix && attr_named(prefix, "gnu")) done = parse_checked_attribute(ad, name);` returns 0 for every name
  that `parse_checked_attribute` (attribute.c:220) does not list.
- attribute.c:537-551: the `!done` branch skips the arguments; `warn_unchecked_attribute` (attribute.c:157) stays
  silent because only `counted_by` is in `unchecked_attributes` (attribute.c:155).

Missing condition: a `gnu::NAME` attribute that `__attribute__((NAME))` implements must be applied (or at least
warned about), not dropped.

## Regression lock
none

## Likely fix
Move the switch of `parse_attribute` into a function that takes the name token (the token after `gnu::` here) and
call it for the `gnu::` prefix; at the least emit `-Wignored-attributes` for a gnu:: name that is skipped.

**Fix complexity:** M
