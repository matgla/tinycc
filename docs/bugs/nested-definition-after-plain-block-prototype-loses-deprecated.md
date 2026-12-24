# A nested function defined after a plain block-scope prototype with `deprecated` is not deprecated

**Status:** closed (fixed 2026-12-24: nested function definition path in `decl.c` copies `deprecated*` facts from an existing block prototype `prev_proto` when `!nf->sym->a.attr_facts`) · **Severity:** low (a missing -Wdeprecated-declarations warning) · **Found:** 2026-12-23 (while closing nested-auto-proto-drops-deprecated-and-attr-facts) · **Reported by:** Claude Sonnet 5.5

## Summary
`int f(int) __attribute__((deprecated));` in a block (no `auto`) followed by the nested definition `int f(int x) { ... }` makes the facts land on the extern symbol of the prototype; the definition creates a new symbol (`nested_func_sym`) that has none, so a call to `f` is not reported. gcc warns at each use.

## Reproducer
```c
int main(void) {
    int f(int x) __attribute__((deprecated));
    int f(int x) { return x + 1; }
    return f(4);
}
```
`armv8m-tcc -c -Wdeprecated-declarations a.c`: no warning (gcc: `deprecated` at line 4).

## Root cause
`source/frontend/gen/decl/decl.c` nested function definition path (`nested_func_sym`, `nested_note_block_proto`): the block prototype's SymLocalFacts are keyed by the prototype's Sym, which the definition does not adopt (the `auto` path does, via `nested_auto_adopt`).

## Likely fix
Carry the prototype's facts onto the nested function's Sym when the definition is made.

**Fix complexity:** S
