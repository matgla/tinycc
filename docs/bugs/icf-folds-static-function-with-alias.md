# ICF folds two identical static functions although an `alias` makes both addresses visible

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (function review of gen_function_body, judge "hit") · **Reported by:** claude-sonnet-5-5

## Summary

`gen_function_body` calls `tcc_icf_try_fold` for each finished body. It only folds a static function whose "address is not taken"
(`icf_address_may_be_taken`). A function that is exported under a second name by `__attribute__((alias("f")))` has its address
taken for anybody who names the alias (an external symbol, `T`), but neither `sym->a.addrtaken`, nor a relocation against the
function symbol, nor a token in a body mentions the static function. Two identical static functions that each have an alias are folded
to one body; their alias addresses then compare equal.

## Reproducer

-O1, -O2, -Os (-O0 does not fold):

```c
#include <stdio.h>
static int f1(int x){ return x+1; }
static int g1(int x){ return x+1; }
int g1alias(int) __attribute__((alias("g1")));
extern int f1w(int) __attribute__((alias("f1")));
__attribute__((noinline)) int cmp(int (*a)(int), int (*b)(int)){ return a==b; }
int main(void){
  printf("%d %d\n", cmp(f1w, g1alias), f1(3)+g1(4));
  return 0; }
```

Expected (clang, gcc -O2, tcc -O0): `0 9`. tcc -O1/-O2/-Os: `1 9`. `nm` shows f1, f1w, g1, g1alias all at 0x1.
File: out/b1.c.

## Root cause

source/backend/generators/function.c: gen_function_body line 1798 calls `tcc_icf_try_fold`, whose guard
(source/backend/generators/icf.c: `tcc_icf_try_fold` lines ~398-402, `icf_address_may_be_taken`) never asks whether another symbol is an alias of
`sym`. Missing condition: the function has no alias symbol (the alias is a global that other units, or `&alias == &other`, can see).

## Regression lock

none

## Likely fix

In `tcc_icf_try_fold` return 0 when the symbol is the target of an alias (the alias sym points at the same ELF symbol value / `sym->a.alias_target`
set on definition of the alias), for both the folded function and the survivor.

**Fix complexity:** S
