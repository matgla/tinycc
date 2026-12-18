## `ssa_opt_global_store_dse`

- hash: 4762f40c55
- status: draft
- report: global-store-dse-ignores-alias-symbol.md, dead-global-stores-split-undefined-extern.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  A 32-bit store to a global is removed when the same bytes are stored again before anything can read them.

**Needs.**

1. The later store is reached from the removed one on every path.
2. The later store covers every byte of the removed one.
3. Nothing between them reads those bytes under the same name.
4. Nothing between them reads those bytes under another name of the object.
5. No opcode that reads memory implicitly (call, return, pointer load, block copy, asm, setjmp, trap) lies between.
6. Every operand that reads a global is looked at.
7. Neither access is volatile.
8. Removing several stores in one run leaves the facts used by the pass true.

**Checked by.**

1. lines 56-75: IJUMP, SWITCH_TABLE and INLINE_ASM refuse the function; jump targets clear the list; JUMP and JUMPIF
   are caught by the default of line 111. The only caller (`guard_collapse.c:117`) also runs only without JUMPIF
   and backward JUMP (lines 75-95).
2. lines 81-86: both stores are `IROP_BTYPE_INT32` with the same `Sym *` and addend. `is_complex` is not tested.
3. line 30.
4. NOTHING for two symbols of one object (see the first report). A pointer read: line 42. A block-scope `extern`:
   `canonical_global_sym` gives one `Sym *` only when the variable has an ELF symbol (`c > 0`); NOTHING before that
   (see the second report).
5. line 111, `IR_HZ_FROM_OP` less the flag and hint classes, with LOAD resolved at lines 116-119.
6. lines 116-121: src1, src2, MLA's accumulator. SELECT's fourth operand is its condition, not a value (`dump.c:715`).
   SMLAxx, UMAAL and FMA also have one, but are made by `ra:` passes after the SSA engine (`regalloc_entry.c:3423-3434`). Line 40 for stack operands; `irop_is_llocal` is true only
   for IROP_NONE (`tccir_operand.h:219`).
7. line 84 and line 112.
8. `ssa_opt_nop_instr` removes the uses; a NOP changes no block edge, and line 74 is before the NOP skip.

**Tried.**

2. `_Complex int` in a union with an `int`: correct. Part stores are separate words and a whole copy was a `memmove`
   call in the dumps seen, so no 8-byte STORE with btype INT32 was produced. Not shown that none can be.
4. A block-scope `extern` of a `static` or external global: correct (one `Sym *`) when the variable has an ELF symbol.
   Without one the store is lost, but to `dce_dead_global_stores` (`ssa:dce`), which runs before this pass and compares
   `Sym *` too. With `ssa:dce` disabled `guard_collapse` left the program alone, so this pass was not seen to do it.
7. Stores through `*(volatile int *)&g[1]` and to a volatile struct member, in functions where the pass ran (the dump
   shows the fall-through JUMPs gone): kept. With the member, another global's dead store was removed in the same run.

**Open.**

- Whether the front end can emit a STORE of `_Complex int` or `_Complex short` to a symbol (condition 2).
- The x86_64 target was not looked at (pointer stores are not INT32 there).
- Why gcc 16.2.1 -O2 also prints the stale value on the reproducer.

- verified: Claude Opus 5.5, 2026-12-03: the report is right and reproduces (3 at -O1, -O2, -Os). Under 4 the guard for a
  block-scope `extern` was wrong: no `Sym` merge while `c <= 0`. That is a bug in plain C, found in `dce_dead_global_stores`.
  Under 6 SELECT was not named. Condition 2 (`_Complex`) and x86_64 stay open.

## `gsd_read_reset`

- hash: fd6f3c2476
- status: draft
- report: global-store-dse-ignores-alias-symbol.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Kills pending global stores in `pend` that an lvalue operand `op` may read: matching symbol entries for a symref, none for a stack slot, and all pending stores for any other dereference.

**Needs.**
1. Non-lvalue operands return immediately; unknown/pointer dereferences reset `*np = 0`.
2. Stack slot operands (`STACKOFF`, `is_local`, `is_llocal`) cannot alias global symbols (note `irop_is_llocal` is `IROP_W_IS_NONE`).
3. A symref read kills pending stores of `ref->sym` and every symbol aliasing the same object (`__attribute__((alias))` or `__asm__` label).

**Checked by.**
1. `global_store_dse.c:24-25, 42`.
2. `global_store_dse.c:40-41`.
3. `global_store_dse.c:26-39`: checks `pend[k].sym == ref->sym`, which misses symbol aliases (`global-store-dse-ignores-alias-symbol.md`).

**Tried.**  `out/gsd_cover.c` (`same`, 12/16 lines). Did not re-test open report `global-store-dse-ignores-alias-symbol.md`.

**Open.**  `global-store-dse-ignores-alias-symbol.md`.
