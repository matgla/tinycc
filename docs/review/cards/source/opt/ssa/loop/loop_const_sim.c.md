# source/opt/ssa/loop/loop_const_sim.c

## `lcs_operand_is_memory`

- hash: 1f2de1fb3a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if the operand is real memory or an address-of (anything but a VAR-vreg local lval or a non-local non-lval).

**Needs.**  1. sym/llocal operands: any lval or local form counts as memory.
2. a non-VAR vreg lval (pointer deref, TEMP) counts as memory.
3. only `VAR && local && lval` is treated as a register scalar.
4. local non-lval (address-of) counts as memory.

**Checked by.**  1. line 28-29.
2. line 32-33 (is_var false -> returns 1).
3. line 33.
4. line 34.

**Tried.**  Nothing needed (no NOTHING). a1.c/a2.c/a3.c (global, address-taken local, local array, struct, volatile local, volatile global in loops) all `same`: regions with memory are rejected.

**Open.**  A VAR vreg whose address was taken elsewhere is not checked here; the address-of operand itself (line 34) keeps it out only if it lies in the span; a store through a pointer made outside the span is a deref lval (line 33) so caught.

## `lcs_operand_is_volatile`

- hash: fd2b603e70
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Trivial: wrapper, true when the operand names a volatile variable.

**Needs.**  none beyond the types

**Checked by.**  line 42

**Tried.**  n/a

**Open.**  nothing

## `lcs_span_has_memory`

- hash: e25dc75041
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if any non-NOP instruction in [start,end] touches volatile data, memory, or a memory-form op; the region is then not simulated.

**Needs.**  1. volatile instruction/operand anywhere in span is detected.
2. indexed/postinc/block-copy ops counted as memory.
3. every operand slot incl. MLA accum is tested.
4. ops that are neither (asm, calls, other) are left to lcs_fold_region's op whitelist.

**Checked by.**  1. lines 51-56.
2. lines 57-60.
3. lines 61-68.
4. const_sim.c: lcs_op_supported (default: 0) and lcs_fold_region softcall-only calls; INLINE_ASM is not whitelisted.

**Tried.**  Programs a1-a3 (global, pointer-to-local, array, struct, volatile local/global): all `same`, no miscompile.

**Open.**  Did not read lcs_fold_region in full; the no-asm/no-user-call guarantee rests on lcs_op_supported.

## `lcs_try_candidate`

- hash: 07c8bec865
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Trivial: gets span, rejects it if it has memory, else runs lcs_fold_region.

**Needs.**  none beyond the types

**Checked by.**  lines 77-82

**Tried.**  n/a

**Open.**  nothing

## `ssa_opt_loop_const_sim`

- hash: 87055ee949
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Trivial: runs lcs_try_candidate over outermost loops.

**Needs.**  none beyond the types

**Checked by.**  line 87

**Tried.**  n/a

**Open.**  nothing
