# dead_global_stores removes a store that a second block-scope `extern` of the same variable reads

**Status:** open · **Severity:** correctness (miscompile, plain C) · **Found:** 2026-12-03 (verifying the card of `ssa_opt_global_store_dse`) · **Reported by:** claude-opus-5-5

## Summary

Two block-scope `extern int g;` name one object. While `g` has no ELF symbol yet, each is a `Sym` of its own in the IR, and
the passes that decide "same global" by the `Sym` pointer take them for two objects.

## Reproducer

Two files. `g` is defined in the other one:

```c
#include <stdio.h>
__attribute__((noinline)) int f(int x)
{
  extern int g;
  int t;
  g = x;
  { extern int g; t = g; }
  g = 7;
  return t;
}
int main(void) { printf("%d\n", f(5)); return 0; }
```

```c
int g = 3;
```

tcc -O0 prints `5`; -O1, -O2 and -Os print `3`. clang -O0 with ASan and UBSan is silent and prints `5`, gcc -O2 prints `5`.
`TCC_IR_EXEC=200`: `f: after ssa:dce: input 0: returns 0x51841ad6, was 0x80000000 (at 5)`.

The same in one file when `f` is variadic (`int f(int x, ...)`) and `int g = 3;` follows it: `5` at -O0, `3` at -O1, -O2
and -Os, and `5` at -O2 with `TCC_DISABLE_PASS=ssa:dce`. A file-scope `extern int g;` before `f` does not help.

Before `ssa:dce` (one-file program) and after it:

```
0001: GlobalSym(1590)***DEREF*** <-- P0 [STORE]      -> NOP
0002: T2 <-- GlobalSym(1590)***DEREF*** [LOAD]
0003: GlobalSym(1590)***DEREF*** <-- #7 [STORE]
```

The dump prints the name, so both symbols look the same in it.

## Root cause

- `source/frontend/gen/sym/attr_merge.c`, `canonical_global_sym`: `sym->c <= 0` returns the block-scope `Sym` unchanged. Seen
  in gdb: in a function with three such blocks one name reached the symref pool under three pointers, all with `c == 0`.
- `source/opt/ssa/dce/dead_global_stores.c`, `gs_overlaps` and `gs_may_be_same_object`: two references without a linker address
  are compared by `Sym *`.

When it happens at -O1 and up, seen with gdb: the variable is not defined in the unit, or the function is variadic. The other
shapes tried (plain, `noipa`, constructor, section, `main`, a VLA), with the definition after the function, had one `Sym`
with `c > 0`: the body was generated after the variable had its symbol.

Missing condition: one object has one `Sym` in the IR also before it has an ELF symbol.

Not verified: the other passes that compare `Sym *`. `ssa_opt_global_store_dse` has the same comparison, but `ssa:dce` runs
before it and removed the store first; with `ssa:dce` disabled `guard_collapse` left the program alone.

## Regression lock

None.

## Likely fix

Not verified. In `canonical_global_sym`, for `c <= 0`, look for the file-scope `Sym` of the same name (`sym_scope == 0`, same
type) as well. `external_sym` always makes that `Sym` before it copies it. A `static` local also has no file-scope `Sym` of its
name and must not be merged with a global it hides; test that with the fix. Related:
[global-init-ignores-write-through-block-extern.md](global-init-ignores-write-through-block-extern.md).

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: the fix goes into canonical_global_sym (frontend/gen/sym/attr_merge.c) plus gs_may_be_same_object/gs_overlaps in opt/ssa/dce/dead_global_stores.c and the other Sym*-comparing passes (global_store_dse), with care for static locals that hide a global.)
