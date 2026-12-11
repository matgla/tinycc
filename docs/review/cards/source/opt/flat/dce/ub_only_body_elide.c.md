# source/opt/flat/dce/ub_only_body_elide.c

## `tcc_ir_opt_ub_only_body_elide`

- hash: e5b53fb0bd
- status: draft
- report: ub-only-body-elide-one-path.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  At -O2 and above, empties the whole function body (all instructions to NOP, bare prologue and `bx lr`) when
every store in it goes through an address derived from an uninitialised read, and nothing else in it has an effect.

**Needs.**
1. Nothing in the body has an effect other than stores: no call, asm, return value, volatile access, longjmp, VLA, block
   copy; and the body is not a nested function reading its parent's slots.
2. Every STORE / STORE_INDEXED / STORE_POSTINC has an address whose use is undefined behaviour on every path that reaches
   the store (so that the store never executes in a valid run).
3. "Tainted TEMP" means every definition of the TEMP reads an uninitialised value (after phi resolution a TEMP has one
   definition per incoming edge), not any one of them.
4. A VAR counted as uninitialised has no write anywhere and no address taken; a stack slot counted as uninitialised is not
   overlapped by any direct write nor reachable through any taken address, and is not incoming parameter memory.
5. Reading the uninitialised value really happens before the store on the path (a definition inside a branch not taken
   does not make a later store on another path undefined).
6. The function terminates (an endless loop is also an effect); a conditional-move style definition (SELECT / BOOL_OR)
   does not evaluate an operand the source program does not evaluate.
7. Stores through an index operand, a global, or a local slot are not mistaken for tainted: only the base address is looked at.

**Checked by.**
1. ub_only_body_elide.c lines 58 (static chain), 72-101 (calls, asm, RETURNVALUE, trap, jumps, VLA, BLOCK_COPY...), 112-127
   (volatile symbol or volatile access on any operand).
2. Lines 322-350: every store must be tainted, else return 0. Untainted covers globals (dest vreg -1), local slots, params,
   plain VARs, TEMPs without a definition.
3. NOTHING. Lines 273-319 taint a TEMP when any definition has a tainted source (least fixpoint). Known bug:
   docs/bugs/ub-only-body-elide-one-path.md.
4. Lines 150-225 (var_written, var_addr_taken, stack_blocked ranges with frame_object_at, overflow switch), 228-257
   (is_param, unknown width and overflow never uninit).
5. NOTHING beyond the single-dominating-definition argument; for a TEMP with several definitions it fails (same known bug).
6. NOTHING for non-termination (see Open). SELECT: lines 298-309 look at both sources.
7. Lines 329-346 (dest operand only; a tainted index with an untainted base returns 0 here, which is safe).

**Tried.**
3, 5. out/d1.c, e1.c, f1.c, f2.c, f3.c: "hit" (-O2 and -Os print 0, want 1): p or the index is uninitialised on the arm
  not taken, the TEMP has two definitions after phi resolution. All are the known ub-only-body-elide-one-path.md, not new.
  f1 (pointer plus conditional index) and f3 (`c & 1`, `c > 3u` conditions) are the same fault.
1. out/a4.c, e2.c: a global store or a store through a pointer to a global in the same function: the function is kept.
4. out/a1.c, a2.c (varargs), a3.c, c1-c4.c (struct by value split between registers and stack, unions, 64-bit
  parameters, parameter address taken): "same", params arrive as P vregs or StackLoc is_param, never classed uninit.
4. out/g1-g3.c: slot classification ran (lines 169-188); the slot write is a STORE, so the function is kept. g1: a
  TEMP with no definition at all stays untainted.
6. SELECT with an uninitialised arm (out/f2.c) never produces a SELECT: the uninitialised arm is a [LOAD] of V0 in a
  branch diamond, so the shape cannot be reached. d2-d4 (indexed store with a tainted index only) "same".

**Open.**  Non-termination: a body of `for(;;)`-style loop plus a tainted store would be emptied (the loop is an effect), but
the judge cannot run a program that never returns, so this is untested. Stack-slot taint (lines 241-255) never fired
on a valid program: slot writes are STOREs and block the whole pass, so only ASSIGN-form slot writes matter; not reached.
Whether SELECT/BOOL_OR with an uninitialised operand can reach the pass was not shown. Lines 134-148 macros and 362-366 were
only reached through the hits above.
