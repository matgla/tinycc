# A local named like an alias's target captures the calls of the alias

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `yasc_alias_decl`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

**Fix complexity:** M

## Summary
A token alias (mapped, `auto`, or static target) is replaced at each use by the bare target token, which is then looked up in the scope of the use. A local or parameter of that name is called instead of the target.

## Reproducer
`out/shadow.c` (mapped alias): prints 13 at -O0, expected 7.

```c
#pragma yasc
#include <stdio.h>
__attribute__((noinline)) static int sub(int a, int b) { return a - b; }
__attribute__((noinline)) static int add(int a, int b) { return a + b; }
alias int rsub(int a, int b) = sub(b, a);
__attribute__((noinline)) int run(int (*sub)(int, int), int x) { return rsub(x, 10) + 0 * sub(1, 1); }
int main(void) { printf("%d\n", run(add, 3)); return 0; }
```

`out/shadow2.c` (static target, no argument list, a local `twice`): prints -21, expected 42.
`out/param.c` (`int run(int sub) { return rsub(sub, 10); }`): valid program rejected, "function pointer expected".
| program | expected (`// expect:`) | tcc -O0 | tcc -O1 |
|---|---|---|---|
| shadow.c | `7` | `13` | `13` |
| shadow2.c | `42` | `-21` | `-21` |
| param.c | `7` | error: function pointer expected | same |

-O1 run with `tcc_run` (claude-opus-5-5).

## Root cause
Front end, no optimizer pass. `source/frontend/gen/decl/module.c:yasc_alias_decl` (lines 2905-2906) records only the target's token; `yasc_tok_alias_use` emits it (`tok = yasc_tok_alias_target[i]`, or `tok_str_add(out, target)`) and unary() resolves it where the alias is used. `yasc_tok_alias_find` guards a local hiding the alias, not one hiding the target.

Missing condition: the target of a token alias must resolve to the file-scope symbol it named at the declaration, whatever is in scope at the use.

## Regression lock
none

## Likely fix
Have the substituted target resolve to the file-scope Sym recorded at the declaration (a private token bound to it, or a lookup that skips local scopes for the substituted token).

## Second way


**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `yasc_tok_alias_use`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

An alias that is read as tokens (argument list, `static` target, `auto`) puts the bare target name at the use site.
A local or parameter of that name there is called instead of the file-scope function.

## Reproducer

`out/shadow.c` (argument list), `out/shadowst.c` (plain alias of a static function):

```c
#pragma yasc
#include <stdio.h>
static int inc(int a) { return a + 10; }
static int neg(int a) { return -a; }
alias int bump(int a) = inc;
__attribute__((noinline)) int run(int (*inc)(int), int x) { return bump(x); }
int main(void) { printf("%d\n", run(neg, 1)); return 0; }
```

| program | expected | tcc -O0 |
|---|---|---|
| shadowst.c | `11` | `-1` |
| shadow.c | `12 12` | `12 301` |

Judge: `o0` for both. shadowst.c prints `-1` at -O1 and -O2 too; shadow.c fails to link at -O1/-O2 (`sub` is
only named through the alias: yasc-alias-static-target-pruned.md).

## Root cause

`source/frontend/gen/decl/module.c:yasc_tok_alias_use`, lines 2570 and 2612: the target token is emitted and then
looked up in the use site's scope. No pass is involved (wrong at -O0).

Missing condition: the target token of an alias use must resolve to the file-scope symbol the alias declaration named.

## Regression lock

None.

## Likely fix

Bind the target at declaration (a reserved token that names the target's Sym, as the `__yasc_alias_%d_%d` typedefs do
for types), or have `unary()` look up this one token at file scope. Builtin words need nothing.

**Fix complexity:** M
