# `yasc_maybe` alone on a non-pointer struct member is reported as "yasc_view on '...', which is not a pointer"

**Status:** open · **Severity:** diagnostic (wrong warning text) · **Found:** 2026-12-11 (Sonnet review of `attr_apply_member_facts`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`attr_apply_member_facts` warns about any yasc member attribute on a non-pointer member with the fixed text
"yasc_view on '%s', which is not a pointer: ignored". When the member carries only `yasc_maybe`, the warning names an
attribute that was never written. The attribute is ignored either way; only the text is wrong.

## Reproducer
`out/f2.c` (judge verdict `o0`, `// diag: -Wignored-attributes`), reduced:
```c
// diag: -Wignored-attributes
struct t {
  int q __attribute__((yasc_maybe)); // expect-warning: yasc_maybe
};
int main(void) { return 0; }
```

| | output |
|---|---|
| expected | a warning naming `yasc_maybe` on `q` |
| tcc -O0, -O1, -O2, -Os | `3: warning: yasc_view on 'q', which is not a pointer: ignored` |

Front-end text, the same at every level. `int n __attribute__((yasc_maybe, yasc_view))` gets the same text, which is
right there.

## Root cause
Pass: none (front end).
source/frontend/gen/decl/attribute.c:963 (`attr_apply_member_facts`): the not-a-pointer warning hard-codes
`yasc_view`. Missing condition: the text must follow `q` (`ad->attr_yasc_ptr`): `yasc_maybe` when `q` has no
`YASC_VIEW` bit.

## Regression lock
none

## Likely fix
`(q & YASC_VIEW) ? "yasc_view" : "yasc_maybe"` as the attribute name in the warning at line 963.

**Fix complexity:** S
