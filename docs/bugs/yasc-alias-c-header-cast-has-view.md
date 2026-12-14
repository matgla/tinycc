# The C header macro of a builtin alias casts to a type that contains `view`: C cannot compile it

**Status:** open · **Severity:** correctness (rejects valid) · **Found:** 2026-12-13 (Sonnet review of `yasc_alias_decl`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
For a builtin without a declaration, the exported alias's macro converts each argument with `(T)(x)`. `T` is printed
by `type_to_str`, which includes the yasc pointer word `view` (and the inferred `const`).

## Reproducer
`out/hc2.yc`:

```c
module hc2;
export public {
  alias bool addo(int a, int b, inout int *r) = __builtin_add_overflow;
}
```

`-fmodule-header=inc` writes:

```c
#define addo(a, b, r) __builtin_add_overflow((int)(a), (int)(b), (int *view)(r))
```

`out/hcu2.c` includes it and calls `addo(1, 2, &r)`: gcc says `expected ')' before 'view'`, `armv8m-tcc -ccompat` says
`')' expected (got "view")`. (Plain armv8m-tcc imports the module and does not read the macro.)

`out/hc.yc` shows the same for `alias void pf(void *view p) = __builtin_prefetch;`
(`(const void *view)(p)`). Every pointer parameter of such an alias is affected: a plain `const char *p` is printed as
`(const char *view)(p)` too.

## Root cause
`source/frontend/gen/decl/module.c:yasc_alias_decl`, lines 2961-2969: `type_to_str(tb, sizeof tb, &ps->type, NULL)`
output goes into C text unchanged.

Not tried: parameter types of anonymous structs, and types longer than the 256-byte `tb`.

Missing condition: the cast's type text in the C header must be valid C (no yasc words).

## Regression lock
None.

## Likely fix
Print the type for C (without ownership and view words), as the header's own declarations are written.

**Fix complexity:** S
