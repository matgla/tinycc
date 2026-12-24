## `tcc_ir_opt_global_sl_fwd__timed`

- hash: 296f111b35
- status: draft
- report: global-sl-fwd-misses-switch-table-targets.md, global-sl-fwd-ignores-alias-symbol.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  A read of a global is replaced by the constant or temporary that the same straight-line code stored there last.

**Needs.**
1. No path enters between the store and the read.
2. Nothing between them writes any byte of the location, under this name or another.
3. The stored temporary still has the stored value at the read.
4. Same bytes, width and extension.
5. Neither access is volatile.
6. The rewritten operand is a read of the value, not a use of the address.

**Checked by.**
1. JUMP/JUMPIF targets: lines 4189-4207; IJUMP: line 4173. SWITCH_TABLE targets: NOTHING (report). `asm goto` labels:
   `is_jump_target`, set by `tcc_ir_mark_hidden_targets` at the end of `compact_nops`, and by the sibling `sl_forward`, which
   recomputes the flag. Non-local goto labels: where it is set was not traced.
2. Calls: 4223-4228 (`sl_fwd_callee_is_pure`), which is wrong for a name in `pure_func_table` (report); STORE: 4284-4394; indexed, postinc, block copy: 4396; `ir_op_has`: 4407.
   An ALU or call result put straight into a global or through a pointer: NOTHING. A block-scope `extern` of the same
   name: `canonical_global_sym` (attr_merge.c). An `alias` symbol: NOTHING (report).
3. Lines 4410-4424, and only TEMPs are forwarded (4257). The `continue` paths skip this: NOTHING.
4. Only INT32/INT64 stores are tracked (4329), the read must match sym, addend and btype (4250); overlap kill 4300-4310 with
   `gsl_btype_bytes`, which ignores `is_complex` and the real size of a struct.
5. Lines 4242 and 4311.
6. `is_lval` test, line 4239.

**Tried.**
- 2: a `const` call stored through `&g` and into `g`; `*p = x`, `*p += x` through a parameter: right.
- 2: `extern int b __asm__("g"); g = 1; b = x; return g;` gives 1 at -O1 up (4 at -O0, clang -O0/-O2, gcc -O0), and the dump shows
  this pass forwarding the 1. gcc -O2 also gives 1, so no report: whether such a program is to be supported is not decided.
- 1: computed goto, non-local goto from a nested function, `asm goto` into a fall-through label: right.
- 4: `_Complex int`/`short`/`char` and struct assignment over a tracked element: these probes gave right results (in the dumps
  looked at, the large and 8-byte copies are calls, which clear the table). Bitfields, half of a `long long`, `memset`: right.

- 2: block-scope `extern int g;` written inside a block; a store through `**pp`, through a pointer kept in a local array; `s = t` of a
  struct: right.
- 2: `setjmp`, with the write before `longjmp`: right, the call clears the table.
- 1: `asm goto` over a store to the label, and into a label after an `if`: right at all levels.
- 3, 4: `unsigned` constants and values stored in a `long long`, `char`/`short` casts stored in an `int`, a pointer kept in a global: right,
  and the dumps show forwards in these files.

**Open.**  ALU result with a global destination at the second run (`ZZ_gslfwd`, after the memory group) was not produced.
Of the purity inference, `tcc_ir_infer_func_purity` was read but only the table was attacked. A memory operand of `asm` (`"m"(g)`) was
not settled: the probes did not assemble or were not run. The limit of 16 entries only drops facts (line 4366).
With `int g;` without initializer an `alias` is a second object at -O0 too: alias-of-tentative-variable-is-a-new-object.md, not this pass.

- verified: claude-opus-5-5, 2026-12-03: two wrong-code bugs were missing, both under condition 2: a write through an `alias` symbol, and a
  call that the purity table wrongly calls pure (a static function named like a library function; `modf`). The guards of `asm goto` and
  of block-scope `extern` were missing too.
- 2026-12-04 (Claude Opus 5.5): `purity-table-overrides-the-body-and-lists-modf.md` closed: fixed by ed35e0e094; its test bug_helper_name_own_function.c fails on the 12-03 base compiler (wt-base-20261203) at -O1/-O2/-Os and passes now at every level; the change covers the report's missing condition.

## `gsl_callee_is_pure`

- hash: 80ba021289
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when a direct callee is PURE or CONST, so global_sl_fwd keeps its tracked stores valid across the call.

**Needs.**  1. The callee writes no memory the caller tracks (globals, addr-taken locals, memory behind pointers).
2. The Sym is the callee that actually runs (weak, alias, redeclaration).
3. The verdict (attribute, library table, inferred, cached) is sound.

**Checked by.**  1. func_purity.c: tcc_ir_infer_func_purity (any STORE/STORE_INDEXED/STORE_POSTINC whose dest is not STACKOFF makes it IMPURE; asm, BLOCK_COPY, indirect call, volatile -> IMPURE); sl_forward.c:38-39.
2. NOTHING here: only a.weak is checked in inference; alias is not looked at. A `pure` attribute is trusted as written.
3. func_purity.c: tcc_ir_get_func_purity.

**Tried.**  2/3: p3-p6 (writer callee: bitfield, __atomic_store_n, struct member, plain), p1/p2 (reader callee, store before and after) all agree at every level. __sync_fetch_and_add is undefined at -O0 in this runtime (judge error).

**Open.**  Alias of an impure function declared pure; an inferred-PURE function that writes through a STACKOFF dest which is not the callee's own frame; an sret writer.

## `ir_has_stack_arg_variadic_call`

- hash: cde01928f3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when the function has a direct variadic call with more than 4 args, in which case sl_forward bails.

**Needs.**  1. A call to a variadic function through a pointer or an unknown callee is also unsafe.

**Checked by.**  1. NOTHING: an indirect variadic call (callee sym NULL) is skipped at line 397.

**Tried.**  Not tried: indirect variadic call with >4 args through a function pointer while a store is tracked. The function is a predicate whose 'no' is unsafe, so this is the one open condition.

**Open.**  Indirect variadic call with stack args; the sl_forward call-handling clears addr-taken entries anyway (calls invalidate), so the effect may be nil.

## `gsl_btype_bytes`

- hash: 4c0d0d52e0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Byte width of a global access by btype; 16 for anything unknown (STRUCT, etc.).

**Needs.**  1. The result is >= the real bytes touched, since it bounds the overlap kill at 4301/4305.

**Checked by.**  1. Scalar cases exact; default 16 covers INT128-like/vector shapes. A STRUCT-btype STORE to a global larger than 16 bytes would be under-counted (NOTHING for that shape), but struct assignment lowers to a memcpy call / BLOCK_COPY, which clear all entries (a1.c).

**Tried.**  a1.c (G.a[9]=v; G=H; struct of 40 bytes): same. e1.c: same.

**Open.**  Whether any path emits a plain STORE with STRUCT btype to a global with size > 16.

## `tcc_ir_opt_global_sl_fwd`

- hash: efc3049d21
- status: draft
- report: global-sl-fwd-ignores-alias-symbol.md, global-sl-fwd-misses-switch-table-targets.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Thin wrapper (pass switch + timing) around the BB-local global store-to-load forwarder `..._timed`, which replaces lval GlobalSym reads by the stored TEMP vreg or constant (the real deciding body; reviewed here).

**Needs.**  1. A tracked entry is dropped at every join, after JUMP/return, and at anything that may write the global: calls (unless pure), pointer stores, indexed/postinc stores, BLOCK_COPY, asm, other MEM_WRITE ops.
2. A store kills every overlapping entry whatever width/offset.
3. Entry dropped when its value vreg is redefined.
4. Volatile accesses are neither tracked nor forwarded.
5. Forwarded value has the load's btype and equals the stored bytes (btype equal, INT32/INT64 only).
6. Other names of the same object (alias) are the same entry.
7. Every label is a join (jump, switch table, computed goto).

**Checked by.**  1. lines 4206-4227, 4284-4308, 4390-4408. 2. 4298-4310 (gsl_btype_bytes). 3. 4411-4424 (but a FUNCCALLVAL to a pure callee `continue`s at 4227 before this scan: NOTHING, only matters if a TEMP is defined twice in straight line, not constructed). 4. 4242, 4311-4322. 5. 4250-4251, 4329-4331, 4357-4360. 6. NOTHING: known report global-sl-fwd-ignores-alias-symbol.md. 7. 4189-4199 and is_jump_target for JUMP/JUMPIF; switch tables: NOTHING (known report global-sl-fwd-misses-switch-table-targets.md); IJUMP functions skipped at 4173.

**Tried.**  b1.c, b2.c: static callees that write globals/arrays/through a maybe-pointer, conditional call: same. e1.c: >16 entries, pointer stores overlapping, partial-word stores through casts: same. a3.c: 64-bit unsigned/signed immediates: same. c1.c: RMW forms; no non-STORE op carries an lval global dest. a2.c (asm-label alias): unclean (hosts disagree), not retried since it is the known alias report.

**Open.**  Double definition of a stored TEMP by a pure call (4227 skips the redefinition scan); STRUCT-btype store >16 bytes; the 16-entry table full path only lightly exercised.

