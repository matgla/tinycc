# source/opt/flat/dce/uninit_ub.c

## `tcc_ir_opt_uninit_local_ub`

- hash: 677fcefaf4
- status: draft
- report: uninit-ub-read-after-longjmp.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: rewrites

**Says.** At -O2/-Os, if the entry block reads a VAR that is not written earlier and whose address is never taken, it replaces the whole function with a self-jump and returns 1.

**Needs.**
1. The read is executed on every invocation: nothing before it in the scan leaves the function, stops, or branches.
2. The IR read is a C read of an indeterminate value, not a lowering artefact (partial initialization, aggregate copy, discarded result of an inlined call).
3. Every write that can initialize the VAR before the read is seen (dest vreg, address-taken, writes by stack offset or BLOCK_COPY).
4. No unmodelled operands or targets (asm, computed goto).
5. Block boundaries are marked (is_jump_target is accurate).

**Checked by.**
1. Lines 466, 508-510 for branches, calls and returns. NOTHING for TRAP, LONGJMP, NL_LONGJMP, BUILTIN_RETURN (report). Lines 545-546 cover them only when the function is not "provably noreturn".
2. NOTHING.
3. Lines 494-504 (dest vreg), 539 with udr_prescan_addr_taken (address-taken). NOTHING for a write that carries no vreg.
4. Line 533.
5. Line 466; the flag is trusted from its producers.

**Tried.**
- 2: bitfields, _Complex parts, short-pair struct, union member, vector elements, struct copy and struct return from an inline function: the pass did not get past line 529.
- 2: inline non-void function that falls off with its result discarded (d.c): did not get past line 529.
- 3: writes through pointers to parts of long long, double, _Complex and struct (c.c, f.c): reached line 539 and was excluded there.
- 3: memcpy, va_arg, cleanup (g.c): did not get past line 529.
- 1: library longjmp (i.c) is a call, so the scan stops. __builtin_longjmp (h.c) is a hit. __builtin_trap (j.c): `irexec` at -O2 in uninit_ub (hang), same report.

**Open.** NL_LONGJMP and BUILTIN_RETURN not run (nested functions are rejected by the clang host). Conditions 2 and 3 are weakly attacked: no valid program other than h.c got to the rewrite. VAR positions at or above UNINIT_MAX_VAR_POS are skipped (conservative). The rest of the file's passes were not reviewed.

## `udr_store_is_observable`

- hash: dc95388056
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns 0 when a store's destination is the function's own stack slot or a VAR/PARAM register itself (non-lval, non-sym), else 1.

**Needs.**
1. A StackLoc destination is memory nobody else can see: the address of the slot has not escaped. An escape needs a call or a store to observable memory, and those make the function observable on their own.
2. A non-lval, non-sym VAR/PARAM destination is a write to the register itself, not a store through it.

**Checked by.**
1. NOTHING locally. The caller `udr_has_observable_side_effects` covers it: any call or observable store anywhere in the function keeps the function.
2. line 28-35: lval and sym operands fall through to `return 1`. IR dumps show `T1***DEREF*** <-- #7 [STORE]` and VAR pointers as lval.

**Tried.**  IR dumps of `*(q+k)=7`, `**pp=7` (pp=&p) before an uninit read: the stores are lval derefs of TMP and stay observable. Struct return and sret stores were not reachable (see Open). r1.c, r2.c, r3.c (2026-12-10) reach it with valid programs: the read of the uninitialised local follows `__builtin_trap()` / `__builtin_unreachable()` in a function main never calls, so the program has no UB and clang does not warn (dead code after a noreturn builtin), while tcc keeps TRAP/UNREACHABLE inside the entry block and the read after it (IR dump: `TRAP`, `T1 <-- V0 [LOAD]`); judged same, 4 of 10 lines (global stores, `*p = 1`, `p[k] = 4`: lval -> 1); the StackLoc and VAR/PARAM-register returns (27, 30-35) did not run: an array store goes through an Addr temporary, so its dest is an lval.

**Open.**  StackLoc / bare VAR destination (lines 27, 30-35) not run. An sret-buffer store as the only effect not tried. Any function that reaches it in a running program executes UB first (the entry block always runs), so only dead functions can drive it.

## `udr_get_operand`

- hash: ee3a741cc3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Fetches operand 0/1/2 of a quad if the op has that slot, else returns 0.

**Needs.**  none beyond the types.

**Checked by.**  The `irop_config` has_* tests at lines 46, 52, 58.

**Tried.**  nothing needed.

**Open.**  nothing

## `udr_instr_has_volatile_operand`

- hash: de740f4f2c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns 1 if any operand names a volatile symbol or the quad's access is marked volatile; the answer "1" only makes the caller more conservative.

**Needs.**  none beyond the types (a missed volatile would only matter in `tcc_ir_instr_access_is_volatile`, a different file).

**Checked by.**  lines 72-80. The loop calls the quad-level access test once per slot, which is redundant but harmless.

**Tried.**  r1.c, r2.c, r3.c (2026-12-10) reach it with valid programs: the read of the uninitialised local follows `__builtin_trap()` / `__builtin_unreachable()` in a function main never calls, so the program has no UB and clang does not warn (dead code after a noreturn builtin), while tcc keeps TRAP/UNREACHABLE inside the entry block and the read after it (IR dump: `TRAP`, `T1 <-- V0 [LOAD]`); judged same, 7 of 11 lines; a volatile global store (r1.c t3) is caught first by the store case, the volatile-sym / access branch (74-76) did not run.

**Open.**  The volatile-symbol branch (74-76) not run. The quad-level test looks at lval operands only; I did not review it (volatile_access.c).

## `udr_has_inline_asm_or_ijump`

- hash: 483f43f91d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if the cached function features include asm operands, inline asm or an indirect jump.

**Needs.**  The feature cache is fresh (`ir_opt_fn_features` keys it on `opt_generation`).

**Checked by.**  block_scan.c: ir_opt_fn_features. The pass is the first propagation pass, so nothing has changed the IR before it.

**Tried.**  out/p1.c (opus verify): `int u; int *p = &u; *p = k; return u + 1;` passes the first entry scan (the write through p is not a VAR write), so this guard runs: same at every level, 2 of 2 lines.

**Open.**  Whether `IR_FN_IJUMP` is also set when only a label's address is taken and no `goto *p` exists (a hidden entry would then be missed; in that case no jump enters it, so it is harmless).

## `udr_has_observable_side_effects`

- hash: 1a11fe219d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns 1 if the function has any call, asm, setjmp/longjmp, trap, VLA op, observable store or volatile access anywhere in its body.

**Needs.**
1. Every op with an effect visible after return is in the list or caught by the store/volatile test.
2. The test is order-free: an effect after the uninit read is also kept, which is conservative.

**Checked by.**
1. The case list at lines 101-121 plus the store case at 122-131 and the volatile test at line 135. Ops not in the list (PREFETCH, SET_CHAIN, INIT_CHAIN_SLOT, FUNCPARAMVAL/VOID before a call, RETURN_ADDRESS) have no effect that outlives the function, or are followed by a call.
2. By construction.

**Tried.**  r1.c, r2.c, r3.c (2026-12-10) reach it with valid programs: the read of the uninitialised local follows `__builtin_trap()` / `__builtin_unreachable()` in a function main never calls, so the program has no UB and clang does not warn (dead code after a noreturn builtin), while tcc keeps TRAP/UNREACHABLE inside the entry block and the read after it (IR dump: `TRAP`, `T1 <-- V0 [LOAD]`); judged same, 14 of 17 lines: TRAP (r1.c), observable stores (r1.c t1/t3/t4, r2.c t5/t6) and the no-effect return 0 (r1.c t2, r2.c t7, which then collapse to `b .`, correct for a function whose entry runs __builtin_unreachable).

**Open.**  The open report applies to the entry scan, not to this function. FUNCCALLVOID and the like are listed, so an effect dropped here would need a new IR op.

## `udr_nopskip_target`

- hash: 64a2b62868
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns the index of the first non-NOP quad at or after t, bounded by n.

**Needs.**  none beyond the types (t >= 0 is the caller's job: negative targets are rejected before the call).

**Checked by.**  Callers at uninit_ub.c:198 and 214 test `jt < 0` first; the UDR_NOPSKIP macro callers test `t < 0` too.

**Tried.**  r1.c, r2.c, r3.c (2026-12-10) reach it with valid programs: the read of the uninitialised local follows `__builtin_trap()` / `__builtin_unreachable()` in a function main never calls, so the program has no UB and clang does not warn (dead code after a noreturn builtin), while tcc keeps TRAP/UNREACHABLE inside the entry block and the read after it (IR dump: `TRAP`, `T1 <-- V0 [LOAD]`); judged same, 3 of 4 lines: r2.c t5 (JUMPIF in udr_observable_effect_reaches_return) and t6 (`for (;;)`: last op JUMP, udr_function_provably_noreturn); no NOP run to skip (146).

**Open.**  nothing.

## `udr_prescan_addr_taken`

- hash: 837b25db57
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sets a bit for every VAR position that appears as a local non-lval operand or as the source of a LEA, anywhere in the function.

**Needs.**
1. Every way a VAR can have its address taken is seen: address-of operand or LEA.
2. Positions at or above `max_pos` are never excluded, but `udr_entry_block_reads_uninit` ignores them too (same limit UNINIT_MAX_VAR_POS).

**Checked by.**
1. Lines 426 and 433-442. A `(void)&u` produces `T3 <-- &V2`, which is seen (IR dump t4).
2. Same constant on both sides.

**Tried.**  `(void)&u` after the read: bit is set, function is not collapsed. out/p1.c (opus verify): the address-of marks u and v, the second scan skips them: same, 24 of 25 lines.

**Open.**  Whether a VAR can be written through a pointer created from a non-VAR sym (a nested function's chain). The read would then be after a call, outside the entry scan.

## `udr_entry_block_reads_uninit`

- hash: cafecd9f72
- status: draft
- report: uninit-ub-read-after-longjmp.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if the entry block (up to the first later jump target or terminator) reads a VAR, not address-taken, before any op in the block writes it.

**Needs.**
1. Every op of the block is executed on every run of the function, so no earlier op may leave the function or stop the program.
2. Every write to a VAR in the block is seen (dest, or an implicit write).
3. A read of a VAR that is not yet written in program order is a read of an indeterminate value.
4. The block really ends at every join: `is_jump_target` is set for each label that a jump or table can enter.

**Checked by.**
1. NOTHING for LONGJMP, NL_LONGJMP, TRAP and BUILTIN_RETURN: the terminator list at lines 508-510 has none of them. This is the open report.
2. Lines 496-505 (the dest of every op, including STORE through a VAR pointer, which over-counts as a write and is safe). Calls and asm: calls end the block after their dest is applied; asm makes the pass bail in the caller (line 533).
3. Lines 483-492 (address-of is not a read; address-taken VARs are skipped).
4. Line 466 `is_jump_target`, set by the front end for labels; computed goto and asm goto are excluded by the caller.

**Tried.**  `_Generic(u,...)`, `sizeof(u+k)`, `__builtin_choose_expr(1,5,u)`, `1?5:u`, `0&&u`, `1||u`, `0?u:6`: the front end emits no read, so the scan does not fire (judge "same", lines 467 and 483-503 never ran). `k||u`, `k&&u`, `k?u:3` lower to jumps and end the block. Clang rejects `__builtin_constant_p(u)` and every program with a plain uninit read, so no judge-valid program reaches the collapse.

**Open.**  Line 1 only through the open report. Whether any frontend construct (cleanup attribute, statement expression, nested function chain) leaves a VAR written without a dest write in the entry block is not shown.
