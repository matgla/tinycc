# source/backend/arch/arm/thumb/arm-thumb-gen.h

## `thumb_cfi`

- hash: 92a54542cc
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Trivial predicate returning nonzero iff `-g` debug info is enabled and codegen is not in a dry run.

**Needs.** None beyond the types.

**Checked by.** Line 489.

**Tried.** Exercised with `// flags: -g` in `out/t12_arm_init_hardfp_cfi.c` (`same`, 2/2 lines).

**Open.** Nothing.
