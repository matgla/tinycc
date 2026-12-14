# -Wlifetime: use after a `drop` call says "freed" at -O0 and "moved" at -O1 and up (static inline callee)

**Status:** open · **Severity:** message quality (the use after free is reported at every level; only the wording differs) between -O levels (docs/checks.md "Same answers at every -O") · **Found:** 2026-12-03 (review of lt_instr) · **Reported by:** claude-sonnet-5-5

## Reproducer
`out/inline_drop_message.c`
```
$ armv8m-tcc -ccompat -Wlifetime -O0 -c out/inline_drop_message.c -o /tmp/x.o
inline_drop_message.c:10: warning: 'p' is used after it was freed
inline_drop_message.c:9: note: 'p' was freed here
$ armv8m-tcc -ccompat -Wlifetime -O1 -c out/inline_drop_message.c -o /tmp/x.o
inline_drop_message.c:10: warning: 'p' is used after it was moved
inline_drop_message.c:9: note: 'p' was moved here
```
Same for a double use: `'p' is freed twice` (-O0) against `'p' is used after it was moved` (-O1). Not inlined: always "freed".

## Root cause
source/ir/lifetime.c: lt_instr, line 4382 picks "freed" from `c->move_drop[ov]`, set by lt_move(c, v, drop, line) at 4589 from
`call->drop`. In an inlined body the argument is bound to the parameter by an ASSIGN/STORE (lines 5249-5262, `c->move_drop[copy] = 0`)
and the callee's `free` frees the parameter, not `p`. Missing condition: the owned move into an inlined `drop` parameter must keep
the drop flag of the call it came from (`call->drop`) for the moved-from variable.

## Likely fix
At 5257-5260 set `move_drop[copy]` from the inlined call's `drop` bit for this argument (`ir->lt_vars[v].arg_index`, `arg_callee`).

**Fix complexity:** S
