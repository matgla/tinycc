# A designated-initializer store through an anonymous-union member is alias-marked, against the union_member contract

**Status:** closed (fixed 2026-12-23: `ovr_find_field` passes `&via_anon_union` to `find_field`, `decl_designator` propagates `union_member` in `init_params` mirroring `sso_be`, and `init_putv` marks the destination SValue before `vstore()`) · **Severity:** hardening (latent contract violation, not currently a miscompile) · **Found:** 2026-12-10 (sibling check while fixing anon-union-member-not-marked-union.md) · **Reported by:** claude-sonnet-5-5

## Summary

`tcc_ir_put`'s alias-class marking (ir/gen/put.c, `ir_put_lvalue_writes_nonpointer` / `ir_put_lvalue_reads_pointer`) leaves the
`IROP_AUX_ALIAS_PTR` bit **clear** for any access whose SValue carries `union_member`, per the contract in its comment: "Union-member
accesses are never marked — reading a union member other than the one last written is legal, so type-based disambiguation must not
cross them." The two consumers — `ssa:licm_field_ptr` (opt/flat/loop/licm.c) and `ssa:load_cse` (opt/ssa/memory/load_cse.c) — rely on
this: a marked store of a non-pointer scalar is treated as unable to modify a marked pointer read, and a marked pointer read is a
hoist/CSE candidate.

The member-access path (frontend/gen/expr/unary.c, `unary_member`) sets `union_member` correctly, including for members reached
through an anonymous union (after the fix in anon-union-member-not-marked-union.md). The **designated-initializer** path does not:
`ovr_find_field` (frontend/gen/init/initializer.c:730) calls `find_field(type, v, cumofs, NULL)` — it drops the anonymous-union
report — and the store it eventually emits builds its destination SValue with `vset(&dtype, VT_LOCAL | VT_LVAL, c)` + `vstore()`
(initializer.c:1418/1438), which never sets `union_member`. So `struct A x = { .u = ... };` where `u` is a member of an anonymous
union emits a store that `ir_put_lvalue_writes_nonpointer` marks as a non-pointer write, exactly the access the contract says must
stay unmarked.

## Why it is not a miscompile today

For the mark to cause wrong code, a **marked** read must be wrongly preserved (LICM) or wrongly spared (load_cse) across such a
store. The marked reads are pointer loads through **non-union** lvalues (`reads_pointer` requires `!union_member`):

- A punning load — reading the union's *other* member, e.g. `x.p` after `x = { .u = ... }` — goes through `unary_member`, so it
  carries `union_member` and is **unmarked**: it is never an LICM hoist candidate and never a load_cse `ptr_obj` read, so it is
  killed/reloaded across the designator store, not preserved.
- The only marked reads are pointer loads through plain (non-union) struct members, which live at offsets **disjoint** from the
  anonymous union's storage, so the designator store cannot modify them anyway; sparing them is correct.

Verified empirically: designated-initializer punning shapes (local re-init in a loop, global re-init, a load_cse-shaped read-store-read)
all print the correct value at -O0/-O1/-O2/-Os with the current compiler.

## What would make it exploitable

Any change that lets a punning load carry the mark while the designator store stays unmarked — e.g. a new pass that treats an
unmarked store as non-aliasing and an unmarked union load as hoistable, or a frontend path that reads a union member without going
through `unary_member` (and so never sets `union_member`) while a designator store writes the sibling member. The contract gap is
real; only the consumers' current conservatism hides it.

## Likely fix

Thread the anonymous-union report through the designator path and mark the emitted store's SValue: give `ovr_find_field` a non-null
`via_anon_union` out-param (as `unary_member` now does), propagate it out of `decl_designator`, and set `union_member` on the
destination SValue before `vstore()`/`init_putv` when the designator crossed an anonymous union (and, for consistency, a named
union). Low risk: it only ever clears the mark, which per the put.c comment "only declines the hoist".

**Fix complexity:** S