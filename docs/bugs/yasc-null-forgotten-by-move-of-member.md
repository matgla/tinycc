# -Wlifetime: a move into or out of a member forgets that the value is null

**Status:** closed (fixed in `source/ir/lifetime.c`: `sc_block` `STORE` preserves `SC_OWN`/`SC_NULL` from source item instead of forcing `SC_OWN`)

Found by `tests/formal/lifetime_core.py --shape member` against the exact oracle. False positive: a correct program is
rejected. No wrong acceptance was found in any shape.

## Reproducer

```c
#include <stdlib.h>
struct S { char *?owned p; char *?owned q; };
void f(void) { struct S s = {.p = malloc(1), .q = nullptr}; free(move(s.p)); s.p = move(s.q); }  /* 's.p' leaks */
void g(void) { char *?owned a = malloc(1); char *?owned b = nullptr; free(move(a)); a = move(b); } /* silent: right */
```

`s.q` is null and known to be; after `s.p = move(s.q)` the checker takes `s.p` for owning. Between two locals (`g`) the
null state moves with the value.

## Extent

Same for two members of one struct, elements of an array, members of nested structs, and a local and a member. Every
difference between the checker and the oracle in these shapes is explained by this one rule ("a moved null owns"): the
test counts them as `null forgotten by a move`, and fails on anything else. 29 of 1293 sampled programs a shape.

## Direction

In `source/ir/lifetime.c`, the state a move gives its destination: for a place the state is made from "the source owned",
for a local it is copied. Copy {null, owns} in both. Then remove the `FORGET` oracle from `lifetime_core.py`.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: the move handling in ir/lifetime.c (LT_MOVED state given to the destination, ~2877/3276) must copy {null, owns} for member/array places as it does for locals, touching the per-place state model that the checker and lifetime_core.py oracle share.)
