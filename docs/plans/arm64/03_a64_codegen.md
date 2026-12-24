# 3. A64 code generator

[Plan index](README.md)

## Goal

`source/backend/arch/arm64/arm64-gen.c` replaces the stubs: every IR op at
-O0, then the hooks -O1+ needs.  Calls are the minimum here (integer and FP
scalars in registers, plain stack arguments); the full AAPCS64 is step 4.
Sub-gate: IR programs at `-O0` pass under qemu, then -O1/-O2/-Os.

## Registers

| Registers | Role here |
|---|---|
| x0-x7 | arguments / results, caller-saved, allocatable |
| x8 | indirect result (sret) at calls, else caller-saved allocatable |
| x9-x15 | caller-saved, allocatable |
| x16, x17 | backend scratch (IP0/IP1), never allocated (as r10/r11 on x86_64) |
| x18 | never used (platform register on macOS; one allocator for both; static chain on Linux, step 4) |
| x19-x28 | callee-saved, allocatable |
| x29 | frame pointer, always set up |
| x30 | LR; saved with x29 by `stp x29, x30, [sp, #-N]!` |
| sp | 16-aligned at all times |
| v0-v7 | FP arguments / results, caller-saved |
| v8-v15 | callee-saved (low 64 bits only: saved as d8-d15) |
| v16-v31 | caller-saved |

Allocation order: caller-saved first (x9-x15, x0-x8, then x19-x28; v16-v31,
v0-v7, then v8-v15), as the x86_64 order after step 0 made orders per target.
26 GPRs and 32 FP registers: `RA_NUM_INT_REGS` 32 with the reserved ones
masked; check the bitmasks in `regalloc*` for 32-bit `int` masks that
overflow (x86_64 had 16 GPRs).

## Encoding

One function per instruction class returning the 32-bit word, `o32(w)`
appending it; tables from the Arm ARM (DDI 0487) and upstream's `arm64-gen.c`
(commit before `d1dae41877`) for checking.

- Immediates: `add`/`sub` imm12 with optional `lsl #12`; logical bitmask
  immediates (`encode_bitmask(uint64, is64, &N, &immr, &imms)`, exhaustive
  unit test against a brute-force decoder); `movz`/`movn`/`movk` sequences
  choosing the shortest (`movn` for mostly-ones, `orr` with a bitmask
  immediate for one-insn patterns).
- Loads/stores: scaled unsigned imm12, unscaled `ldur`/`stur` (-256..255),
  register offset with `lsl #size` / `sxtw` / `uxtw`, pre/post-index;
  anything else through x16.
- Every encoder has a unit test in `tests/unit/` comparing words with
  `llvm-mc --triple=aarch64 -show-encoding` output recorded once (no runtime
  dependency on llvm).

## Op by op

- [ ] **Frame.**  Prologue `stp x29, x30, [sp, #-16]!; mov x29, sp; sub sp,
      sp, #frame` (`sub` through x16 past 4095), callee-saved pairs with
      `stp`; epilogue mirrors with `ldp`; leaf functions without calls still
      set up x29 (simpler unwinding; drop later in step 8 if it pays).
      Frame slots addressed from x29 (negative) or sp (positive): pick sp
      when the frame has no VLA, as scaled offsets are positive only.
- [ ] **Moves and constants.**  ASSIGN, constants of every width, `fmov`
      imm8 floats, other FP constants via `adrp` + `ldr` from `.rodata`
      (a per-unit pool, as x86_64's rip-relative pool).
- [ ] **Integer ALU.**  add/sub/and/orr/eor/bic/orn with register,
      shifted-register and immediate operands; `neg`, `mvn`; `lsl`/`lsr`/`asr`/`ror`
      by immediate and by register (A64 masks the count to the width:
      `TARGET_SHIFT_COUNT` = mask, as x86_64); 32-bit ops on `w` registers
      zero the top half (the known_ext model: a 32-bit result is
      zero-extended, unlike x86's `mov r32` -- same in effect).
- [ ] **Multiply / divide.**  `mul`, `madd`/`msub` (MLA fusions),
      `smull`/`umull` for 32x32->64, `smulh`/`umulh`, `sdiv`/`udiv`; remainder
      `msub`.  Division by zero gives 0 (no trap): `-ftrapv`-like checks, if
      any, are the frontend's.
- [ ] **Extensions and fields.**  `sxtb`/`sxth`/`sxtw`/`uxtb`/`uxth`
      (aliases of `sbfm`/`ubfm`), UBFX/SBFX/BFI from the IR directly (the ARM
      fusions apply), ZEXT 32->64 as `mov w, w`.
- [ ] **Compare and flags.**  `cmp`/`cmn`/`tst` with immediates and shifted
      registers; SETIF -> `cset`; SELECT -> `csel` (also `csinc`/`csinv`/`csneg`
      for `c ? x : x+1` shapes, step 8); the fused `_flags` ALU ops as
      `adds`/`subs`/`ands`.  A64 non-`S` ops keep the flags: no x86_64-style
      flag saving.
- [ ] **Loads and stores.**  Every width and signedness (`ldrb`, `ldrsb`,
      `ldrh`, `ldrsh`, `ldr w`, `ldrsw`, `ldr x`, `ldr s/d/q`), LOAD_INDEXED /
      STORE_INDEXED with scaled register offsets, POSTINC forms (the hook from
      step 0 answers yes), `ldp`/`stp` through the ARM `try_ldrd_*` /
      `try_strd_*` hooks.
- [ ] **Globals and addresses.**  `adrp x, sym; add x, x, :lo12:sym`, loads
      folded as `ldr x, [x, :lo12:sym]`; external data and weak undefined
      functions through the GOT (`adrp` + `ldr :got_lo12:`), as on x86_64
      after its "external data" round; frame addresses `add x, x29, #off`.
- [ ] **Branches.**  `b`, `b.cond`, `cbz`/`cbnz` (the ARM `cbz_*` hooks),
      `tbz`/`tbnz` for single-bit tests; a relaxation pass after layout: a
      `b.cond`/`cbz` beyond ±1 MB, or `tbz` beyond ±32 KB, becomes the inverted
      branch over a `b`.  Generic backpatching through
      `TCC_FUNC_ADDR_BIAS` = 0.
- [ ] **Calls (minimal).**  `bl sym` (R_AARCH64_CALL26), `blr x16` for
      indirect; scalar int/pointer arguments in x0-x7, float/double in v0-v7,
      the rest on the stack in 8-byte slots; results in x0 / v0.
- [ ] **Floating point.**  `fadd`/`fsub`/`fmul`/`fdiv`/`fneg`/`fabs`/`fsqrt`
      on s/d; `fcvt` float<->double; `scvtf`/`ucvtf`/`fcvtzs`/`fcvtzu` with
      w/x sources; FCMP as `fcmp` with the unordered mapping
      (`TCC_HW_FCMP`: LT -> `mi`, LE -> `ls`, GT -> `gt`, GE -> `ge`, EQ -> `eq`,
      NE -> `ne`; check each against `918_fp_compare_chains`); `fcmp #0.0`.
      `fmadd` only under `-ffp-contract=fast` (off by default here, although
      gcc's GNU C default is `fast`: revisit if the torture suite or the
      benchmarks need it).
- [ ] **Switch.**  SWITCH_TABLE as `adr x16, table; ldrsw x17, [x16, xIdx,
      lsl #2]; add x16, x16, x17; br x16`, 32-bit offsets after the code;
      SWITCH_LOAD from `.rodata` (x86_64's model).
- [ ] **Computed goto, VLA.**  `br xN`; VLA_ALLOC `sub sp, sp, size` rounded
      to 16, SP save/restore through x16.
- [ ] **Tail calls.**  `b sym` after the epilogue, `br x16` indirect: the
      tail-call-only bodies and the pure-forward fold (both off on x86_64)
      stay on for aarch64.
- [ ] **Atomics.**  LSE: `ldadd`/`ldclr`/`ldeor`/`ldset`/`swp`/`cas` with
      `a`/`l`/`al` orderings, `ldar`/`stlr`, `dmb ish`; LDXR/STXR loops only
      when `-march=armv8-a` (no LSE).
- [ ] **Misc builtins.**  `__builtin_return_address(0)` (`[x29, #8]`),
      `__builtin_frame_address`, `__builtin_prefetch` (`prfm pldl1keep`),
      `__builtin_trap` (`brk #1000`, as gcc), `__builtin_unreachable`,
      `__builtin_clz`/`ctz`/`popcount` (`clz`, `rbit`+`clz`, `cnt` on v + `addv`),
      `__builtin_bswap` (`rev`/`rev16`), `__builtin_parity`.
- [ ] **Spills, block copies.**  RA_GPR_SLOT 8-byte spill slots; `ldp`/`stp`
      for block copies, q registers past 32 bytes.

## Sub-gates

- [ ] `-O0`: every IR program not excluded passes under qemu.
- [ ] `-O0` on the rig Pi: same set (catches what qemu hides).
- [ ] Torture execute + compile at `-O0`.
- [ ] `-O1`, then `-O2`/`-Os`: the hooks the optimised pipeline calls
      (`alu_takes_imm`, `mul_const_add_fused_mop`, `can_predicate_alu` -> no,
      ...), each turned on with a test.

## Done when

The aarch64 baseline holds every non-excluded IR program at -O0..-Os and the
torture execute tests at -O0..-O2 that do not need step 4's ABI (struct
arguments, varargs) -- those are counted in step 4.
