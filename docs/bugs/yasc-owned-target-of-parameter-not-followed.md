# -Wlifetime does not follow `*r` of an `inout char *?owned *r` parameter

Found by `tests/formal/borrow_core.py --family target`: of 1814 small programs on `*r`, 1699 have an error and are
accepted. The same programs on a member, `inout struct S *s` and `s->p`, are answered exactly (1814 of 1814).

## Reproducer

```c
#include <stdlib.h>
static __attribute__((noinline)) void drop_it(inout char *?owned *r)
{
  free(*r);
}
int main(void)
{
  char *?owned a = malloc(8);
  drop_it(&a);
  free(a);          /* freed twice */
  return 0;
}
```

No diagnostic with `-Wall`, in yasc. Also silent, each in a function of its own:

```c
void use_after(inout char *?owned *r) { free(*r); use(*r); }
void leak(inout char *?owned *r) { use(*r); *r = nullptr; }
void twice(out char *?owned *r) { *r = malloc(1); *r = malloc(2); }
```

## What happens

`lt_vars` gets the parameter `r`, not the place `*r`: `v->inout` in `source/ir/lifetime.c` is off when
`type_pointee_owned(&sym->type)`, and no record of an owned member stands for `*r` as it does for `s->p`.

## Direction of a fix

Treat `*r` as the owned member at offset 0 of what `r` points at: the records and the rules of `s->p` then apply (owns or
null at entry, "is freed when f returns: it still owns it", the leak at an assignment). For `out` the state at entry is
"not written" instead. If that is too much, refuse it: what the checker cannot follow, it rejects (S1 in
`docs/static_analysis_todo.md`); the case is not in its inventory. Then move `target` into the families of `all`.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: lifetime.c must register *r as an owned member at offset 0 of what r points to (lt_vars setup near line 173) so the member rules apply, or else reject the shape; the inout flag for pointee-owned parameters is a new case.)
