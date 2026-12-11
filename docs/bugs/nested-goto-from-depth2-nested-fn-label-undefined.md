# `goto` to an outer function's `__label__` from a function nested two levels deep is rejected: "label used but not defined"

**Status:** open · **Severity:** correctness (rejects a valid GNU C program) · **Found:** 2026-12-11 (Sonnet review of `tcc_gen_machine_nl_longjmp_mop`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A non-local `goto` from a nested function to a `__label__` of its direct parent works. When the label belongs to
the grandparent (the goto is in a function nested two or more levels deep), tcc does not treat the goto as non-local:
it looks the label up as an ordinary label of the inner function, pushes a forward label there, and reports it
undefined when that function's labels are popped. GCC accepts and runs the program.

## Reproducer
out/b1.c (also out/a1.c, a depth-3 goto: gcc prints `11004 -1 672 0`, tcc rejects it at line 18):
```c
#include <stdio.h>
__attribute__((noinline)) int g(int k) {
  __label__ out;
  int a = 1;
  void l1(int v) {
    void l2(int w) { if (w == k) goto out; a += w; }
    l2(v);
  }
  for (int i = 0; i < 10; i++) l1(i);
  return 0;
out:
  return a;
}
int main(void) {
  printf("%d\n", g(5));
  printf("%d\n", g(50));
  return 0;
}
```

| | output |
|---|---|
| gcc -O0, gcc -O2 (clang has no nested functions) | `11` then `0` |
| tcc -O0, -O1, -O2, -Os | compile error `b1.c:6: error: label 'out' used but not defined` |

Judge verdict: `error` (tcc -O0 fails to compile) for out/b1.c and out/a1.c.

## Root cause
Pass: none (front end).
- source/frontend/gen/stmt/block.c:1416-1440: the goto is taken as non-local only when its label token is in
  `current_nested_func->nlgoto_label_tokens`; otherwise (1442-1447) `label_find` / `label_push(LABEL_FORWARD)`
  makes it a label of the inner function.
- source/frontend/gen/sym/symtab.c:1680: `label_pop` reports the forward label as undefined.
- Inference (from reading, not traced): the nlgoto list is filled by the nested-body scan in
  source/frontend/gen/nested/nested.c:1026-1051, which records a label for the nested function being scanned only
  when it is found in `local_label_stack` at that point, and adds the jmp_buf as a capture of that function only;
  for `l2` the grandparent's label and buffer are not recorded transitively. The backend side
  (`tcc_gen_machine_nl_longjmp_mop`, arm-thumb-call.c:5540-5575) addresses the buffer through `resolve_chain_base`
  with a chain index, so it looks able to handle depth > 1, but that path never ran (line 5578 not reached).

Missing condition: a goto to a `__label__` of any enclosing function, not only the direct parent, is a non-local
goto, with the jmp_buf captured through every intermediate function's static chain.

## Regression lock
none

## Likely fix
When recording nlgotos, search the declared labels of all enclosing functions and capture the jmp_buf transitively
(as captured variables of depth > 1 are), so the test at block.c:1422 matches in the inner function.

**Fix complexity:** M
