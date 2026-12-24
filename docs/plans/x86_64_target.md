# x86_64 target

## Goal

A native `x86_64-tcc` (Linux, SysV ABI, glibc) built from this tree, so yasc and
our C can be compiled and run on the host like with any other compiler -- no
emulation. The ARM cross and the device `tcc` must not change.

## Principles

- **The IR stays target-dependent.** The frontend fixes `sizeof`, alignment and
  ABI before the IR exists (as in GCC/LLVM). The IR is parameterised by the
  target (pointer width, register width, pairing), not made portable.
- **The target is fixed at build time**, one binary per target (as upstream tcc).
  No runtime target checks and no wider `IROperand` in the ARM build: device
  compile time and memory are not traded for x86_64.
- **ARM output is byte-identical** before and after every IR change: the
  corpus compiles (`tests/ir_tests`) and the self-host fixpoint are the guard.

## Where the fork is ARM32-shaped today (2026-11-24)

| Layer | State |
|---|---|
| Frontend | Upstream `TCC_TARGET_X86_64` / LP64 branches kept (`source/include/tcc.h`, ~37 `PTR_SIZE == 8` paths). ABI/varargs coupling in `frontend/gen/builtin/call.c`, `frontend/gen/expr/primary.c`, `ir/gen/params.c`. yasc checks are frontend + raw-IR and target-neutral. |
| IR operand | `VT_PTR` -> `IROP_BTYPE_INT32` (`ir/tccir_operand.h`), 715 uses of `IROP_BTYPE_INT32`. `long double` is mapped to double on ARM; x86_64 has x87 80-bit since 2026-11-26 (below). |
| Register allocation | `INT64` lives in a register pair (`ir/regalloc*.c`, `regalloc_scan.c` alone 57 refs). |
| Optimizer | 116 of 231 pass files touch 64-bit halves/pairs; several are ARM pair tricks (`shift64_dead_half`, `zero_half64`, `cmp_hi_only`, `shift_pair_ubfx`, `barrel_shift`). |
| Backend | 132 `tcc_gen_machine_*` hooks called from generic code; some ARM-only (literal pools, `cbz`, r9 reload, push-count dry run). ARM backend ~42K lines. |
| History | The commit before `d1dae41877` has `x86_64-gen.c`, `x86_64-link.c`, `i386-asm.c`: mine for encodings, SysV classification, relocations, inline asm. Not reusable directly (value-stack codegen, replaced by the IR). |

## Steps

### 1. Spike: LP64 frontend + IR, no backend

Build an `x86_64-tcc` configuration with x86_64 Linux predefines, glibc include
paths and a stub backend; run `-dump-ir` over `tests/ir_tests` and the yasc
examples. Output: the list of places where 32-bit pointers / pairs are assumed
(asserts, wrong btypes, wrong offsets). This sizes step 3.

Includes the build plumbing: `x86_64-tcc` next to `armv8m-tcc` in the
Makefile/configure; the unity groups in `source/unity/` are ARM-only today.

**Done 2026-11-24** (branch `feat/x86_64-target`). `make x86_64-tcc AR=ar
UNITY=no` builds it; the code generator is `source/backend/arch/x86_64/`
(`x86_64-stubs.c`: every code-generation hook aborts with its name,
`x86_64-neutral.c`: "not done" answers to the ARM-only optimisation hooks).
ARM output stays byte-identical (`scripts/corpus_identity.py`, 4720 compiles).

Measured over `tests/ir_tests` (1180 files; ARM accepts ~1170):

| Run | x86_64 result where ARM succeeds |
|---|---|
| `-fsyntax-only` (frontend, raw IR, yasc checks) | 1095 ok; 56 inline asm, 15 varargs |
| `-c -O0` | 1140 reach code generation (831 at `prolog`, 309 at `thumb_call_layout_abi_flags`); 28 asm/varargs/`.ymi` |
| `-c -O2` | 1132 reach code generation; the optimizer never crashes on LP64 IR |

Whether that IR is *correct* for LP64 only execution can tell (step 2).

What was ARM32-shaped and is fixed (commits `8406832dd1` and after): ELF class
taken from `PTR_SIZE` before the target header was read; float-ABI questions
asked as `tcc_state->float_abi == ARM_HARD_FLOAT` in generic code
(`TCC_FP_ARGS_IN_FP_REGS`); `TREG_R0` as the builtins' result register;
`gen_opl`/casts splitting 64-bit values into 32-bit halves in the frontend
(x86_64 now emits one 64-bit IR op; ZEXT + SHL/SAR for int->long, an ASSIGN
for long->int); `ArchitectureConfig.stack_align` 4 bits; the regalloc target
reached as `arm_get_regalloc_target()` (now `tcc_gen_machine_regalloc_target`);
call-layout storage inside `arm_aapcs.c`.

**Found, still open -- the step 3 list:**
- *Parameters are AAPCS in the IR.* `ir/gen/params.c` uses the argument index
  as the physical register (`incoming_reg0 = reg_base + w`), 4-byte argument
  words (`reg_base * 4`), `LS_VFP_REG_BASE + reg_base`; `ir/codegen.c` builds
  `reg_arg_mask` from `reg_base`.  Needs an argument-register -> physical-register
  hook and `reg_size` words.  SysV's rdi rsi rdx rcx r8 r9 are 7 6 2 1 8 9.
- *TCCAbiArgLoc is AAPCS-shaped*: `reg_base`+`reg_count` consecutive registers
  cannot say "eightbyte 0 in rdi, eightbyte 1 in xmm0" (SysV structs <= 16
  bytes).  **Done 2026-11-24** without changing it: x86_64 puts eightbyte e's
  register in byte e of `stack_size` (`X86_LOC_EB`, unused for register
  arguments) and the classes in the desc's HFA fields
  (`x86_64_struct_eightbytes`).
- *Pointers are INT32 in the IR operand* (`IROP_BTYPE_INT32` for `VT_PTR`):
  x86_64's `gen_opl` marks pointer-arithmetic results 64-bit, but loads,
  parameters and returns of pointers are still 32-bit vregs.
- `ir/codegen.c:3952` calls `thumb_call_layout_abi_flags` directly;
  `ir/codegen.c:1955` hard-codes ARM's allocatable mask (`0x1F7F`).
- Generic code living in the ARM backend: `ggoto` (pure IR), the spill cache
  (`tcc_ir_spill_cache_*`).
- `long double` was 8 bytes for every target; x86_64 now has `LDOUBLE_SIZE 16` (x87, 2026-11-26).
- Module interfaces (`.ymi`) are per target: the ABI check correctly refuses
  the ARM-built ones in `tests/ir_tests` -- the harness must build them per target.

### 2. Test gate: every IR test and the GCC torture suite on x86_64

Wire the harness first, so the pass count drives the rest and defines done.

**Harness** (`tests/ir_tests/qemu_run.py`, `tests/gcctestsuite/`):
- a target option (`--target=x86_64`, next to `--compiler`) and a
  `host-x86_64` runner beside `qemu/mps2-an505`: compile with `x86_64-tcc`, link
  with the host `cc` until step 5 has a linker, execute directly with a
  timeout, compare stdout + exit code with the same `.expect` files;
- `make test-x86_64` and `make test-gcc-torture-x86_64`.

**IR tests**: all 1180 `.c` at every level the ARM run uses
(`-O0 -O1 -O2 -Os`), plus the yasc pytest files (compile/diagnostic tests run
unchanged with the x86_64 compiler; their runtime tests execute natively).

**GCC torture**: compile tests, and the execute tests **actually executed**
(exit 0 = pass, `abort()` = fail) at `-O0 -O1 -O2`. On ARM the execute tests
are only compiled and linked today (`run_execute_test` TODO); native execution
makes x86_64 the stricter gate. The existing skip/xfail lists in
`tests/gcctestsuite/conftest.py` apply; x86_64-only additions go in their own
list.

**Exclusions** -- one list, each entry with a reason, may only shrink:
- Thumb inline asm (37 files), `__ARM`/`__thumb` predefine checks (6);
- `long double` (5) until x87 `long double` is decided;
- codegen-shape tests (19 `test_*codegen*.py`, Thumb instruction checks) and the
  ARM FPU matrices (hard-float/softfp, DCP) -- x86_64 shape tests are new work;
- newlib-vs-glibc output differences (`%p`, `nan` sign) get a per-target
  `.expect` only where the C is correct on both.

The ABI tests that link against `arm-none-eabi-gcc` objects get an x86_64
counterpart against the host gcc: that cross-checks our SysV implementation.

**Progress**: pass counts per suite and level stored as a baseline that may only
go up (as `scripts/safe_mode_ratchet.py`). Sub-gates: all `-O0` green, then
`-O1`, then `-O2`/`-Os`.

**Done 2026-11-24.** `make test-x86_64` (or `scripts/x86_64_gate.py`; about
80 s at -j32):

- `--target=x86_64` (pytest; exported as `TCC_TEST_TARGET`):
  `tests/ir_tests/tcc_target.py` picks `x86_64-tcc`, `qemu_run.compile_testcase`
  compiles AND links with it (no gcc), `prepare_test` runs the binary itself
  through the same `SubprocessSUT`, so every test that goes through `run_test`
  -- `test_qemu.py`, the torture execute tests -- runs unchanged.
  `cross_includes.py` gives host includes; torture compile tests use the
  target compiler.
- `tests/ir_tests/x86_64_exclusions.txt`: 50 entries, ARM by design (gcc-ARM
  interop, R9 PIC, LDREX inline atomics, Thumb inline asm).  Backend gaps are
  not excluded.
- `tests/ir_tests/x86_64_baseline.txt`: the passing set; the gate fails when
  one of them stops passing, `make test-x86_64-update` keeps new passes and
  refuses when the exclusions grew.  First baseline: 2663 passing of 16966
  (IR programs O0/O1/O2/Os 51/103/116/116, torture execute 39/129/135,
  torture compile 441/526/606).
- Per-target output: `<test>.x86_64.expect` replaces `<test>.expect` where
  the C is correct but its output differs by target -- only plain `char`
  signedness so far (signed on x86_64, unsigned on ARM); the x86_64 file is
  the host gcc's output.
- 2026-11-24 (later): 13950 passing.  Found on the way, all generic: the
  zero-fill before a local aggregate initializer passed `__aeabi_memset`'s
  (dest, n, c) order to plain `memset` (wrote 0 bytes; mem_inline then
  deleted it); late reopt / ICF / function-section code cleared bit 0 of
  every code symbol as the Thumb bit (`TCC_CODE_ADDR_MASK` now: x86 code
  starts at odd addresses, and a function after an erased body kept its old
  address).
- Varargs (SysV) done 2026-11-24, 14161 passing: the prologue parks the
  argument registers in the register save area's layout (GPRs at +0..47,
  xmm at +48+16n); `va_start(ap)` is an opaque IR call to
  `__tcc_va_start(ap)` that the backend expands into the four va_list stores
  (counts from `ir/gen/params.c`: `named_arg_reg_bytes` = gp_offset,
  `named_arg_fp_regs`, `named_arg_stack_bytes`); `va_arg` calls `__va_arg`
  (`lib/va_list.c`, in x86_64-libtcc1.a).  Checked against gcc both ways
  (gcc callers of tcc variadic functions, tcc callers of gcc ones, a va_list
  handed to glibc's vprintf).  Structs in va_arg come from the overflow area,
  as the caller passes them today (not SysV for <= 16 bytes, see step 4).
  C23's `va_start(ap)` / `f(...)` is a frontend gap on every target.
- SysV structs done 2026-11-24, 14218 passing: arguments of <= 16 bytes per
  eightbyte in GPRs/xmm (both all free, else the whole struct on the stack),
  callee homes one PARAM vreg per eightbyte (`ir/gen/params.c`); returns of
  <= 8 bytes in rax or xmm0 (`gfunc_sret`), 9-16 bytes in two registers
  through ARM hard-float's result-buffer path (`gfunc_sret_vfp_words` ->
  `__tcc_vfp_ret_ld/st`, expanded by `x86_64-gen.c`; the byte carries flag,
  SSE mask, size); `va_arg` of such a struct from the register save area
  (`lib/va_list.c` class 3).  `tests/ir_tests/test_x86_64_abi.py` (in the
  gate) builds generated struct-argument/return and varargs programs half
  gcc, half tcc at -O0..-O2: 36/36.  Found on the way: an xmm precolor of a
  GPR-class double freed `1 << (LS_VFP_REG_BASE + n)` = GPR n into the pool
  (x86-gated in `ir/regalloc.c`; ARM hard-float precolors doubles through the
  same lines -- unverified there); `.eh_frame` FDEs written per body went
  stale under late reopt / ICF (now from the final symbols, `tccdbg.c`).
  `ipa:pure_via_sret` skips result-buffer returns: two nested-function tests
  that passed through it now wait for nested functions.
- Switch tables done 2026-11-24, 14349 passing: SWITCH_TABLE is
  `lea r10,[rip+table]; movsxd r11,[r10+idx*4]; add r10,r11; jmp r10`, padded
  with int3 to a fixed 32 bytes, and the table of 32-bit offsets follows it in
  .text (the generic backpatch in `ir/codegen.c` now ORs `TCC_FUNC_ADDR_BIAS`
  instead of a literal Thumb bit).  SWITCH_LOAD reads the .rodata word table
  and extends it by the dest's signedness; `switch_to_data` keeps 64-bit
  results (long, pointers, FUNC) and symbol addresses off its 32-bit tables
  on LP64.  `911_switch_table_values.c` covers both.  The allocator still
  keeps values crossing a dispatch off caller-saved registers (the Thumb R12
  clobber); x86 does not need that.
- Computed goto and VLAs done 2026-11-24, 14669 passing: `jmp r11` through
  the loaded target; VLA_ALLOC is `sub rsp, size; and rsp, -align` (at least
  16, the SysV call alignment; arguments are pushed at the call, so no
  outgoing area sits under the top), SP save/restore through r11.  `&&label`
  symbols carried a literal Thumb bit (`frontend/gen/sym/symtab.c`, now
  `TCC_FUNC_ADDR_BIAS`).  Found on the way: x86 `lea_mop` took the address of
  a SPILL source; LEA of a vreg is its value (global_addr_hoist hands
  global_base_share's LEA the vreg holding &G), as ARM's lea_mop does --
  `912_lea_of_hoisted_global.c`, -O2 crash.
- Nested functions done 2026-11-24, 15353 passing: the chain is the
  parent's rbp, passed in r10 at the call (gcc's register) and parked by the
  callee's prologue at frame offset -8; captures (MACH_OP_CHAIN_REL) and
  further calls read it from that slot, so r10 stays the backend scratch.  A
  call with no SET_CHAIN in a function with a chain passes its own (ARM keeps
  it in R10 all along).  Trampolines are ARM's static kind: `mov r10,
  [rip+__chain_f]; jmp f` in .text, the chain slot in .data written by
  INIT_CHAIN_SLOT (no executable stack).  Non-local goto: NL_SETJMP stores rbx
  rbp r12-r15 rsp and the resume address, NL_LONGJMP reloads them and jumps.
  Generic LP64 fixes: chain slot -4 -> -PTR_SIZE (`ir/gen/params.c`,
  `backend/generators/regalloc.c`), the .data chain slot and the __label__
  jmp_buf sized by PTR_SIZE (`nested.c`, `stmt/block.c`), pointer params and
  locals typed 64-bit from their declaration (`sym/symtab.c`: a pointer only a
  nested function used kept a 4-byte home), FUNC btype is 64-bit (a function
  pointer parameter was truncated before every indirect call).  Backend: an
  indirect callee is held in rax (r10 was overwritten by a small struct
  argument's address), stack parameters with a frame home are copied in.
  A goto two nesting levels up is a frontend gap on every target ("label used
  but not defined").
- Inline asm done 2026-11-25, 15747 passing: upstream tinycc's AT&T
  assembler is back (`source/backend/arch/x86_64/x86_64-asm.c`, with
  `i386-asm.h`, `x86_64-asm.h`, `i386-tok.h` from before d1dae41877); its
  operand side is rewritten after arm-thumb-asm.c for the IR: the constraint
  solver honours reserved_regs (live IR values only steer "r" picks;
  "a".."D" may name a callee-saved live register, which the statement saves),
  never hands out r10/r11 (the backend's scratch), and asm_gen_code loads the
  inputs as a parallel move (cycles through push/pop) and stores the outputs
  through the backend's operand helpers.  Frame slots print as `off(%rbp)`
  (+16 for stack parameters), r8-r15 by name at every width, byte registers
  4-7 as spl..dil.  A spilled pointer (VT_LLOCAL) is read from its final
  slot directly.  Shared fixes: the builtin token table is sized from
  NB_BUILTIN_TOKS (x86's tokens pass 1024; tccpp.c), a spelling defined twice
  lexes as its first token (gen_kw_index.c: yasc `out` and C `fabs` beside
  the instructions; the assembler maps them back), `#pragma push/pop` reuse
  the assembler's tokens, tcc_assemble calls arm_init only on ARM.
  `test_x86_64_abi.py` gained asmfn.c/asmmain.c (gcc both ways).  Left: x87
  constraints ("t", "u"), "x" (xmm) operands; ARM-syntax asm in some IR tests.
- __builtin_setjmp/longjmp done 2026-11-25, 15819 passing: GCC's 5-word
  buffer holds rbp, the resume address, rsp and the address of a hidden save
  area (8 words in the frame, `8 * PTR_SIZE` in primary.c, 32 bytes on ARM as
  before) with rbx r12-r15; longjmp reloads them and jumps.
- __builtin_prefetch and __builtin_apply done 2026-11-25: prefetch is
  `prefetcht0` through the pointer (reads and writes alike).  The apply_args
  block is 120 bytes on x86_64 (fp.c): the stack arguments' address, rdi..r9,
  the low halves of xmm0-7, filled by the prologue; __builtin_apply reloads
  them, sets %al = 8 and calls through r10 (register arguments only, as ARM);
  the result block is the 64-bit rax on LP64.  Found on the way:
  ra:dead_frame_store (`ir/regalloc_post.c`) took a store for dead on the
  straight line to a RETURNVALUE that returned the slot itself
  (`__builtin_return(__builtin_apply(...))`), test 915.
- Runtime and condition flags 2026-11-25, 15944 passing: x86_64-libtcc1.a
  gained upstream's atomics (stdatomic.c's lock cmpxchg, atomic.S), yasc.o
  (error_name) and the unsigned __aeabi_ conversions.  The IR puts work
  between a compare and its reader (SELECT, SETIF, JUMPIF) -- free on ARM,
  where a plain ADD keeps the flags, but x86's ALU ops rewrite them: while
  codegen_flags_live is set and a reader follows before the next producer,
  label or control flow, a flag-clobbering hook runs inside pushfq/popfq
  (VLA_ALLOC parks the flags below the old rsp instead).  The producers
  (CMP, TEST_ZERO -- routed through muldiv_mop --, FCMP, the fused _flags
  ALU op) are never wrapped, and only they reset x86_fcmp_flags.
- External data and target expects 2026-11-25, 16108 passing: data defined
  outside the file (stdout, stderr, any extern still undefined when the code
  is generated) is reached through its GOT entry (`mov sym@GOTPCREL(%rip)`):
  the executables are PIE and this linker gives a library object no copy
  relocation, so `fputs(s, stdout)` crashed (JUMP_SLOT on a data symbol).
  The ssa bitop fold treated `ffsl`/`__builtin_clrsbl` as 32-bit; `long` is
  PTR_SIZE wide.  35 IR tests whose .expect encodes ILP32 (fuzz checksums over
  `long`, widths) got `<test>.x86_64.expect` from host gcc -- written only
  where gcc -O0 and -O2 agree, gcc exits 0 and tcc -O0 already matches.
  ILP32-only by design: 431, bug_cmp_narrow_64_deref_pointer_def (pointers
  from `unsigned`), 662 (writes a variable in a code section).
- Label-difference initializers and overflow compares 2026-11-25, 16117
  passing: the LP64 `int`/`long`/pointer stores of a static initializer
  dropped the `&&l1 - &&l0` fixup (only ARM's 32-bit path recorded it; the
  fixup gained size 8).  __builtin_*_overflow kept a 64-bit compare in the
  flags while emitting the next one -- free on ARM, where a 64-bit compare is
  lowered to a value -- so `(a == 0) + 2 * (a == -1)` read the second result
  twice and divided by zero; those compares are materialized on LP64
  (ovf_cmp_keep, ARM unchanged).  ILP32-only by design as well:
  bug_inline_few_callers_static, bug_scratch_area_fixed_insns (32-bit
  bitsets over uintptr_t: ctz of a zero low word), 611 (32-bit addresses in
  uint32_t slots).
- LP64 builtins 2026-11-25: __builtin_malloc/calloc/realloc were pushed as
  unprototyped helpers returning int, truncating the heap pointer (the
  torture suite's `__builtin_malloc` users crashed); they return void *.  The
  `l` bit builtins (clzl, ctzl, popcountl, parityl, ffsl) use the 64-bit
  helpers and argument on LP64.  builtin_abs_decl_matches spelled `long` as
  ARM's int, so `long labs(long)` was not recognised and never inlined.  The
  overflow builtins re-read an LP64 long operand after storing the result
  through a pointer to it (gcc PR64006).  Tests that encode ILP32 longs and
  now fail exactly as gcc's x86_64 build does: 368_native_bit_builtins,
  bug_bit_builtins_ll_arg_conversion.  Left: long double (`*l` libm calls
  take 80-bit values), __int128, variably sized structs through va_arg,
  offsetof into a VLA member.
- Narrow values follow ARM's register-image model 2026-11-25, 16175
  passing: ra:known_ext computes, per TEMP, the bits its register image may
  hold from what ARM emits -- copies pass the image through, a narrow LOAD is
  LDRB/LDRSB or MOV+UXTB (extended by the access type), a STORE into a
  narrow TEMP extends by the destination's type, a spilled TEMP's slot holds
  the image as a word.  x86 re-extended every narrow write into a vreg's
  home by the destination's signedness and read TEMP slots by type, so an
  unsigned byte copied into a signed-typed TEMP became 0xffffff81 once
  known_ext turned the `AND #255` into a copy (8 IR tests at -O1+).  Now:
  store_value writes the image as a word, load_mop and a STORE into a vreg's
  home extend, a TEMP's slot is read as a word (variables and parameters by
  type: they can be written through memory at their own width).  Test 916.
- ssa:gvn and inlined pointer results 2026-11-25: GVN numbered frontend
  temporary slots (VR_TEMP_LOCAL, reused, not in SSA) as stable values; the
  overflow builtins park their 64-bit operands in such slots on LP64, so the
  second __builtin_mul_overflow's `x SAR #63` was replaced by the first's.
  They are never numbered now (ssa/scalar/gvn.c) -- generic: ARM's output
  changes for bug_overflow_builtins_mixed_operand_types -O1/-O2/-Os only,
  which still passes on QEMU.  The inliner's result vreg for a pointer return
  was not typed 64-bit on LP64 (nor m3_local's), so the 8-byte value overran
  a 4-byte home: mibench_stringsearch's inlined run_search wrote over the
  checksum beside it.
- Four LP64 optimizer bugs 2026-11-25, 16207 passing: ssa:strength took the
  sign-extended IMM32 of a 64-bit MUL/UDIV/UMOD for a power of two
  (`x * (-0x7fffffffL - 1)` became x << 31, divconst-2); sl_forward looked for
  entries a store overlaps from below only within `4 - width` bytes, so an
  unaligned word store (packed bit-fields, PR57344) left the word entry one
  byte below forwardable (identical on ARM); const_prop_tmp recorded the
  source bits of a float<->double CVT_FTOF of a constant (a float printf
  argument arrived as raw float bits); load_mop took the access width from
  the destination even where known_ext had narrowed the source to a byte
  (pr19005, 580_known_ext_joins).
- Optimised-only failures 2026-11-25, 16230 passing:
  - A char/short widened to long long went through ZEXT from a short-typed
    source. known_bits reads ZEXT as zero-extending from the source width,
    so it treated the sign as zero: `((long long)s >> 56) & 1` folded to 0
    (pr59747, 917_narrow_to_llong_sign). The cast now retypes the
    int-promoted register to int first.
  - Tail calls: a tail-call-only body (no epilogue, ends in its call) relies
    on the backend emitting that call as a branch. x86_64 emits a CALL, which
    then ran into ud2 (pr43835, pr49886). The pure-forward fold dropped
    arguments that the CALL would then not push (test_pure_forward). Both are
    off on x86_64 for now; a `leave; jmp` tail call would bring them back.
  - ssa:narrow's floor -> floorf demotion only matched the soft-float
    `__aeabi_f2d`/`__aeabi_d2f` calls. It now also matches hard-float
    CVT_FTOF on both sides; when the result stays double it inserts the
    widening CVT after the call (20030125-1, which defines a weak floor that
    aborts).
- Optimised-only failures, second round 2026-11-25, 16251 passing:
  - Floating-point branch chains: after a branch on a compare of (a, b),
    the outcomes still possible (LT/EQ/GT/unordered) narrow at each later
    branch on the same pair, in either operand order, until one branch is
    decided. `__aeabi_[fd]cmpun` facts count too (isunordered). This now
    replaces the soft-float pairwise fold, which read swapped operands
    without unordered. That was an ARM miscompile at -O1+:
    `!(x<y) && !(y<=x)` folded to 0 and `x>=y || y>x` to 1, both wrong when
    one operand is a NaN (918_fp_compare_chains; existing ARM corpus output
    unchanged). The __aeabi helpers and x86 ucomis share one token
    convention. On x86 the same walk covers FCMP (ieee/compare-fp-3).
  - ssa:branch's fabs(x) < 0.0 fold accepts x86 FCMP, float and double
    (20020720-1).
  - VRP: a ZEXT carries a non-negative int32 range, and a 64-bit compare
    against a 64-bit constant is decided exactly over such a range
    (20041114-1, 919_zext_compare_ranges).
  - imaxabs/umaxabs are inlined when declared with intmax_t, which is long
    on LP64 (builtins/abs-2, uabs-2).
  - A 64-bit MLA (fused 64-bit MUL + ADD) or the SMLAL/UMLAL shape lowers to
    imul + add (20001108-1 at -O2).
  - builtins/*-chk, 16267 passing: a 64-bit integer store now records the
    bounds the _chk folds read, as a 32-bit store does. size_t is long long
    on LP64, so `l` bounded by a loop's assignments kept its runtime check
    (memmove, mempcpy, memset, strncpy, stpncpy; 920_chk_size_t_bound).
    mem_inline on x86_64 inlines a constant memcpy of up to 32 bytes as
    8/4/2/1-byte loads then stores, a used result becoming `dest = dst`. It
    stays a call for stack-slot address bases and when argument evaluation
    sits between the PARAMs (memcpy-chk requires it under `__x86_64__`).
- Backend operand gaps and no-IR 64-bit ops 2026-11-25, 16375 passing:
  - An access through an absolute address (`*(volatile unsigned *)8000`, an
    IMM operand with a dereference) loads the address into the scratch
    register; it was "operand not implemented" in 19 torture tests.
  - A VLA parameter's bound is computed while the parameters are declared,
    with no IR: the 64-bit ops and int<->size_t casts used to stop there
    ("gen_opl outside IR mode", or a crash in gen_cast). With no IR they
    now only retype the value, as the 32-bit ops do.
  - GNU `cond ?: b`, where cond is a compare or a `||` chain, duplicated the
    unmaterialized chain; the copy named no symbol (pr68249). This was wrong
    on ARM as well: 921_gnu_cond_omitted_middle failed at every level there.
  - Left at -O0: _Complex (18), wrong output (20, several ILP32-only by
    design), arrays past 2^31 elements (991014-1, needs 64-bit type sizes),
    ARM inline asm in a few IR tests, x87 constraints.
- _Complex 2026-11-25, 16461 passing:
  - Arithmetic. Add, subtract and multiply are inline: a complex float in one
    GPR or an 8-byte slot, a complex double in memory, using xmm12-15 as
    scratch (xmm12/13 are now kept out of the allocator). A real times a
    complex is componentwise. Division with a complex divisor calls
    __divsc3/__divdc3 (lib/x86_64_libgcc.c: Smith's algorithm plus the
    Annex G recovery). The allocator models calls per opcode and doesn't see
    this one, so the backend saves the caller-saved registers around it.
  - Copies: LOAD, STORE and ASSIGN of a complex double move 16 bytes.
  - SysV ABI: float/double complex arguments and results take SSE eightbytes
    (xmm0, or xmm0+xmm1), integer complex takes INTEGER ones; a
    _Complex char/short result comes back in an int. x86_64_abi/cx*.c check
    this against gcc in both directions.
  - Constants: complex constants live in .rodata. A MachineOperand
    immediate holds one value, so a complex double's imaginary half never
    reached the code generator. global_init leaves complex operands alone.
  - CVT_ITOF extends a narrow source by its own width before the 64-bit
    convert.
  - Shared bugs, all also wrong on ARM (922_complex_calls_and_compares):
    - a small complex result returned in a register was stored as if the
      value were the address of one (it is now parked in a temporary, as the
      wider ones were);
    - a complex compare used 4-byte elements for every integer complex;
    - an untagged temporary from a complex conversion was not pinned for its
      call, so the next argument's conversion reused the slot;
    - sl_forward ignored a call returning into a stack slot (a soft-float
      helper's result into one part of a complex temporary);
    - dead_temp_local let an instruction's write hide its own read
      (`slot <- slot + x`).
  - Left: long double complex (glibc's is x87; this tcc's long double is 8
    bytes), builtins/complex-1's conjl/cimagl.
- -O0 leftovers 2026-11-25, 16515 passing:
  - Complex division uses gcc 12+ libgcc's scaling: halve near DBL_MAX,
    scale tiny operands by 1/DBL_EPSILON, and a separate order for a
    subnormal ratio (ieee/cdivchk[d,f,ld]).
  - __builtin_return_address(0) uses the RETURN_ADDRESS op, as on ARM,
    reading [rbp+8] (eeprof-1). A frame-slot load looked pure.
  - A -ffunction-sections link merges .text.<fn> into .text. The merge
    moved relocations without their RELA addends (the code assumed REL), so
    every rip-relative reference ended up 4 bytes off.
  - -freverse-funcargs: the call takes each argument's slot from the order
    its FUNCPARAMVAL was pushed, rather than assuming argument order.
  - yasc `!T` on LP64: the error takes the top 16 bits and a pointer payload
    the low 48 (it was a 32/32 split, so a pointer payload was truncated).
    Plain C sees the same unsigned long long; yasc_errors+abi.c decodes it by
    pointer size.
  - Lifetime index tracking sees through LP64's widening of an int index,
    `(zext i SHL 32) SAR 32` (yasc tutorial 10).
  - The yasc module tests build their .ymi with the target's compiler (it
    records the ABI).
  - New expect files: 834 (sizeof of 8-byte pointers) and 133 (gcc prints
    no trailing blank line).
  - Left at -O0: ILP32-only tests (the documented list, plus
    bug_access_ok_bool_tail, which fails its own check under gcc too);
    UB-dependent bug_const_fold_shift_count_out_of_range and
    test_mibench_sha (gcc -O0 != -O2); tests that touch ARM addresses
    (bug_dead_trail_volatile_access, bug_narrow_volatile_load_dead_local);
    ARM inline asm (615, 795, fp_hard_hfa_ret_regs); pr41935 (offsetof into a VLA member); 20020412-1 (a VLA
    struct through va_arg); arrays past 2^31 elements; x87 constraints.
- x87 `long double` 2026-11-26, 16551 passing (ARM corpus: 12 justified diffs, below):
  - `LDOUBLE_SIZE 16`, align 16 (`TYPE_IS_X87_LDOUBLE`); the `__LDBL_*`
    predefines are x87's on x86_64 (`include/tccdefs.h`).  ARM keeps
    long double == double.
  - Values live in memory, like a complex double: btype FLOAT64 with
    `is_complex` and the operand's `ldbl` field (1 long double, 2 _Complex long
    double); `tcc_ir_restamp_ldouble` restores the flag on every use of a vreg
    after passes dropped it.  Widths of complex operands go through
    `irop_complex_mul` (2, or 2/4 for x87), in dead_temp_local, dse,
    dead_lea_store, dead_local_slot, entry_store_prop, struct_arg_split,
    sl_forward.  A _Complex long double vreg is LS_REG_TYPE_COMPLEX_LDOUBLE
    (32-byte spill slot; the interval bit exists only when LDOUBLE_SIZE == 16).
  - Backend: each op runs on the x87 stack (fldt / fstpt, the stack empty
    between ops): arithmetic, fchs, fucomip, fild/fisttp with the unsigned
    64-bit fixups, conversions to/from float/double.  Constants in .rodata.
    _Complex long double arithmetic on x87 too; division calls `__divxc3`
    (lib/x86_64_libgcc.c, libgcc's algorithm with LDBL constants).
  - ABI: x87 class arguments in memory (16-aligned), results in st(0); a
    _Complex long double (COMPLEX_X87) in st(0)/st(1), through the result
    buffer (`__tcc_vfp_ret_ld/st` with `X86_RET_X87`); va_arg class 2.
    test_x86_64_abi.py ld/ldmain: gcc and tcc both ways, bit-identical.
  - Builtins: signbit, isinf, isnan, isfinite, isnormal, fpclassify (constant),
    isinf_sign, fabsl, copysignl (the sign word at +8), fmaxl/fminl.
  - Frontend fixes on both targets, found on the way (ARM corpus: 643, 865,
    922 change layout only):
    - `-z` of a _Complex negated only the real part; `~*p` / `-*p` failed;
    - a narrower complex operand of `+ - * / == !=` (float with double) is
      converted first -- its imaginary part was read at the wider offset;
    - a runtime complex conversion pushed its result in a temp slot the next
      temp could reuse (now a frame slot of its own);
    - `__imag__` of a 16/32-byte complex rvalue used a register shift; of a
      constant, it is folded;
    - ARM: a constant _Complex double divisor reached `__divdc3` with its real
      half twice (`z / 2`); it gets a frame slot first.
  - Tests: 923_complex_negate, 924_long_double_x87, 925_complex_mixed_widths.
  - Left: runtime `__builtin_fpclassify` (every target: it returns 0 with a
    warning).
- Round 2026-11-26 (b), 16593 passing:
  - Stack arguments aligned past 16 (`aligned(32)` structs): the call
    realigns its argument area at run time (pushed values copied above it,
    the old rsp kept after them); the callee takes the declared alignment
    (params.c used AAPCS's natural one).  pr92904; x86_64_abi al/almain.
  - x87 inline asm: "t" / "u" operands (`x87_slot`, no register), "st" and
    "st(N)" clobbers (NB_ASM_REGS 24 on x86_64: slots 16-23).  Inputs pushed
    st(1) first, outputs popped st(0) first, an input the asm leaves popped
    after it, one in a clobbered slot taken as consumed.  990413-2, pr30311,
    pr34966; x86_64_abi x87asm/x87asmmain against gcc.
  - The torture harness selects by the test target: dg-skip-if / dg-do
    target use x86 names on x86_64 (x86-only tests run, ARM-only ones are
    skipped), and lp64/ilp32 follow it.
  - va_arg of an incomplete type names it (pr48767's dg-error).
- Round 2026-11-26 (c), 16621 passing -- GCC torture passes completely:
  - VLA struct members: a VLA of VLAs aligns as its innermost element; sizeof
    walks the members at run time (vpush_vla_struct_offset, shared with
    member access); a member at offset 0 wrote the data-pointer slot; x86_64
    va_arg of a variably sized struct reads gcc's hidden reference.
    20020412-1, pr41935; 926_vla_member_layout; x86_64_abi vla/vlamain.
  - Objects past 2 GB: sizes, counts and member offsets are tcc_size_t (long
    long on LP64, int elsewhere -- ARM identical, Sym unchanged there), VLA
    size slots vla_size_ctype(), array dimensions via expr_const64(); a local
    array past 1 GB without an initializer becomes a constant-size VLA (frame
    offsets stay 32-bit).  pr65680, 991014-1, 20031023-1..4.
  - Not done: addressing a global past 2 GB from code (RIP-relative
    relocations overflow, as with gcc's small code model).
- Round 2026-11-26 (d): EVERY test passes on x86_64 -- gate 16702 passing,
  0 failing (torture, IR programs, SysV interop with gcc); ARM passes all of
  its suites with the same tree.
  - Shift folds take the target's count rule (TARGET_SHIFT_COUNT); a weak
    undefined function's address comes from the GOT; the assembler knows
    xmm8-15 and the common SSE/SSE2 shuffles, logic and scalar ops.
  - The tests that assumed ILP32 / ARM were made portable without changing
    what ARM compiles (corpus identical): pointer-width address words,
    32-bit usize/long where the code means them, x86 asm next to the ARM
    asm, a fault-on-read page for SysTick's COUNTFLAG (host_countflag.h),
    per-target expect files next to their sources.
  - A worktree needs the mibench and newlib submodules initialized (their
    sources; `git submodule update` from the main checkout works offline).
- Not yet: the yasc/diagnostic pytest files (114 hard-code `armv8m-tcc`, many
  with ARM flags; they test the shared frontend); `.ymi` per target.

### 3. IR width

- A pointer-width btype resolved per target (`INT64` on LP64), `long` 64-bit.
- Register pairing driven by the target's register width; on x86_64 `INT64` is
  one register.
- Each optimizer pass declares the targets it supports (via the `op_props` /
  hazard framework); pair-specific passes are off on x86_64. `-O0` runs none.
- ARM byte-identical after every change (principles).

### 4. x86_64 backend

- Encoder (from the old `x86_64-gen.c` / `i386-asm.c`).
- SysV ABI: INTEGER/SSE/MEMORY classification, structs <= 16 bytes in two
  registers, `sret`, varargs (`%al` = vector registers used, 24-byte `va_list`
  and its `va_arg` lowering in the frontend).
- SSE2 float/double (all `has_*` set). Callee-saved `rbx rbp r12-r15`, 16-byte
  alignment at calls.
- Two-address ISA: the backend inserts the `mov`s. Fixed registers (`div` ->
  `rdx:rax`, shifts -> `cl`) via scratch in the backend.
- ARM-only hooks become optional with neutral defaults.
- Inline asm (AT&T syntax) after the C tests pass.

#### Code quality (2026-11-26)

Measured with `tests/benchmarks` on the host (each benchmark x1000, best of
three; geometric mean of tcc time / gcc time, gcc -O2 the reference):

| step | tcc -O2 / gcc -O2 |
|---|---|
| every value in its frame slot (allocator had no registers) | 4.95 |
| the allocator gets the GPRs; ALU ops in the destination register | 3.95 |
| prologue copies parameters home (park only for `va_start`); scalar call arguments straight into their registers | 2.85 |
| a 64-bit value takes one register, not ARM's pair (`RA_GPR_SLOT` 8-byte slots) | 2.46 |
| movsx/movzx for SHL/SAR-SHR pairs, short ModRM, SIB indexed access, barrel-shifted operands, frame-address `lea` | 2.43 |
| floats and doubles in xmm0-11 (FLOAT class) | 2.09 |
| FP constants from a rip-relative pool, xmm parameters copied home, lighter calls/returns (%al only for variadic callees) | 2.06 |
| int->long as one movsxd (ZEXT + SHL/SAR 32 fused into the SAR's register), imul in place | 1.89 |
| indexed access loads only the operand not in a register; ALU ops load any first operand into the destination; UBFX/SBFX in place | 1.86 |
| two-address register hints (INT and FP), UBFX into its ZEXT's register, memory ALU operands | 1.87 -> 1.83 * |
| 16-byte function and loop-head alignment, movaps for xmm copies, FP hints in the FLOAT class, ucomis in place | 1.56 * |
| the allocator offers r13-r15 (its orders were ARM's r0-r12 by number), caller-saved first | 1.54 * |
| reduction loops -> SSE2 helpers (ssa:sum_idiom, lib/x86_64_vsum.S), constant memcpy 16..512 inlined as movdqu | 1.21 * |
| SSE2 __tcc_strlen, load+zero-extend fusion, LICM hoists ZEXT, read-modify-write ALU ops on memory, 32-byte alignment | 1.09 * |
| LICM hoists an outer loop's int variable reads (matrix_mul 3.7x -> 2.6x), lea for three-operand adds | 1.05 * |
| partial unrolling of small runtime-trip loops (ssa:loop_unroll_partial: float_math 1.66x -> 1.14x, stringsearch 1.97x -> 1.34x), full unrolling of nested 4..8-trip loops (matrix_mul 2.60x -> 1.53x) | 0.99 * |
| all together (merged tip c6f2af2578): vectorizer + ssa:vrp relations + both unrollings; matrix_mul vectorized once its k loop is unrolled (2.59x -> 1.01x), binary_search 1.66x -> 1.18x | 0.95 * |
| limits removed (tip d80a2c31d0): signed % and 64-bit / % by 2^n without a divide; vectorizer over char/short-in-int, pointer and count-down loops, static distances, two groups per turn; VRP upper bounds; unrolling of count-down and pointer loops (float_math 1.35x -> 1.12x, dijkstra 1.29x -> 1.10x) | 0.925 * |

\* from here: geomean over the 21 benchmarks that run >= 0.05 ms (the sub-0.01 ms
ones swing 2x on timer resolution), best of three runs, both binaries back to back.

tcc -O2 runs in 0.57x of tcc -O0's time.  memcpy and array_sum now beat gcc
(0.38x, 0.42x): `for (; i < n; i++) acc += a[i]` over char/short/int is one
call to an SSE2 helper (psadbw / pmaddwd / paddd), a loop idiom rather than a
vectorizer -- other loop shapes stay scalar.  The string builtins go to
libtcc1's __tcc_* (that also keeps a program's own strlen out of them, which
the gcc builtins tests check): __tcc_strlen is SSE2 on x86_64.  What is left:
matrix_mul 1.5x (gcc vectorizes it with pmuludq; its k loop is unrolled since
ssa:loop_unroll offers nested loops), binary_search (gcc knows
right-left >= 0, so /2 is one sar), stringsearch (rbp is always the frame
pointer, one callee-saved register fewer); register pressure in unrolled loops
(matrix_mul ~3.7x: its inner loop recomputes a[row]'s base each iteration --
loop-invariant motion); ~14% of the instructions are still `mov reg, reg`;
single runs vary by ~3% (qsort by 30%), so compare binaries back to back; ARM fusions (LOAD_INDEXED off a frame address) that x86 does not
pick up.  Shared-code fixes this needed, all x86-only in effect (ARM corpus
byte-identical): machine_op's stale-pair fallback, ra:split's copy width,
the slot compactor's default size, run_register_coalescing's register file.

#### Vectorizer (2026-11-26)

`ssa:vectorize` (`source/opt/flat/loop/vectorize.c`, x86_64, -O2, not -Os)
runs after the full unroller.  It takes a counted innermost loop `for (; i <
bound; i++)` (either rotation shape) whose body is lane-wise:

- elements: int/unsigned, float or double at unit stride (`a[i + c]`,
  through LOAD_INDEXED or an explicit `base + (long)i << s`);
- other values: invariants (splatted), `i` itself (an iota vector), and
  one-element reads (`f[0]`);
- operations: `+ - * & | ^`, shifts by a constant, FP `+ - * /`, negation,
  int <-> float conversion;
- an int reduction (`+= ^= |= &= *=`) on top;
- char/short loops in 16 or 8 lanes, when every value ends in a char/short
  store and each operation is exact in the low bits: `+ - & | ^ *` and `<<`.
  Char `*` and `<<` are built from word ops. A `>>` is only allowed where it
  undoes a `<<` by the same amount, the shape a narrowing cast takes.
- loops that mix char/short with int (or chars with shorts) run in int lanes:
  - narrow loads are widened by their signedness (movd/movq + punpck, psrad);
  - narrow stores truncate exactly (pand/shift pair + packssdw/packuswb);
  - every char/short-typed operand is re-extended as the IR reads it, so a
    cast in the middle wraps; UBFX/SBFX and barrel-shifted operands are lane
    shifts.
  A char/short loop its own lanes refuse (a right shift, a compare, a
  reduction) is retried in int lanes.
- pointer-walking and count-down loops (top-tested, as loop rotation leaves
  them): `while (n--)`, `while (n-- > 0)`, `for (; n; n--)`, `p < end`,
  `p != end`.
  - Every variable the body steps by a constant is an induction variable:
    pointers step forward by their element size, the counter by -1.
  - The vector loop runs from index 0 over `n`, or over `(end - p) >> log2`,
    capped at 0x7ffffff0, and returns the elements done k.
  - Afterwards each pointer is advanced by k * step and the counter lowered
    by k, and the scalar loop finishes.
  - Operands read through a pointer in an ALU op (`T***DEREF*** ADD ..`) are
    element loads like explicit LOADs.

Forward branches inside the body are if-converted:
- **Predicates.** Each branch's compare gives a mask. Int compares use
  pcmpgtd or pcmpeqd, biased for unsigned compares. FP compares use cmpps or
  cmppd with the backend's NaN meaning: `< <= ==` are false when unordered,
  `!= >= >` are true. At each join, the paths of
  a diamond fold back to their parent predicate.
- **Values.** A value defined under a predicate keeps its earlier value in
  the other lanes, through pand/pandn/por.
- **Must be unconditional.** Stores, the increment and the reduction.
- **Loads in an arm.** Allowed only when the arms that read that element
  cover every path, or the loop reads it unconditionally somewhere; it might
  not be there otherwise.
- **Covered.** max, min, abs, clamp, `(i & 1) ? .. : ..`, and counting with
  if/else.

Variables local to the body are values like temps.  Invariant scalar
arithmetic the body recomputes, such as `a[row]`'s address, is cloned in
front of the loop, with equal expressions shared.

The loop gets, in front of it, `r = __tcc_vloop#k(i, bound, bases...,
invariants...)`, followed by `[acc OP= (int)r;] i = r [>> 32]` (and the exit
test for a bottom-tested loop).  The x86_64 call emitter expands that call in
place into an SSE2 loop over the whole vectors of `[i, bound)`, so the scalar
loop runs only the remainder:

- **Set-up and checks.** A store must not overlap any other access of the
  loop, except the same element in the same iteration, or the same array d
  elements apart when that is safe in lanes: a read ahead before the write,
  or |d| >= lanes. Every other pair is checked at run time, and the vector
  loop is skipped when the ranges meet.
- **Registers.** The vectorizer assigns xmm registers. Invariant values are
  computed before the loop, and FP arguments are splatted in place in their
  argument registers. Bases stay in rdx/rcx/r8/r9; arguments beyond the
  registers are read from the stack. The call clobbers every caller-saved
  register, so nothing else is live in them.
- **Exact semantics.** int multiplication uses pmuludq (SSE2 has no
  pmulld). FP reductions are not vectorized, because reordering them needs
  -ffast-math. The vector loop makes no access the scalar loop would not.
- **Constants.** 16-byte constants come from a rip-relative pool.
- **Two groups per turn.** A body of up to 12 vector ops runs twice per
  loop turn, with the same registers (the core renames them), plus one
  group for an odd remainder: 8% faster on 1024-element loops.
- **Frame addresses.** Frame addresses share a base only within one frame
  object, because the frame layout moves objects relative to each other.

Tests: `929_vectorize_loops.c`, `930_vectorize_shapes.c` and
`931_vectorize_narrow.c`, `932_vectorize_select.c`,
`933_vectorize_fcmp.c`, `935_vectorize_widen.c`,
`936_vectorize_pointers.c` and `937_vectorize_distance.c`, which cover trip
counts around the vector width, overlapping pointers, each reduction,
float/double, conversions, stack invariants, body locals, char/short lanes,
if-conversion, FP compares with NaNs, a guarded load through a null
pointer, and a conditional store.
`TCC_DISABLE_PASS=ssa:vectorize` turns the pass off, and `TCC_VZ_DEBUG=1`
prints which loops it takes, or why it declines one.

matrix_mul with its k loop written out runs as fast as gcc -O2 (0.05 s vs
0.11 s scalar for 4M iterations).  The benchmark itself needs the full
unroller to remove the 4-trip k loop first.  Elsewhere in tests/benchmarks
only initialisation loops vectorize.

A host benchmark ran saxpy, an int dot product, an int add and a byte add
over 1024 elements, 200000 times. tcc took 0.04 s, gcc -O2 0.17 s, and tcc
without the pass 0.30 s.

Not done yet:
- conditional stores: never invented, since another thread may own the
  element;
#### Value ranges (2026-11-26)

`ssa:vrp` learned relations (`left <= right` makes `right - left >= 0`),
loop-phi induction (`i >= 0`) and the rewrites that use them: signed `/ 2^n`
and `% 2^n` of a non-negative value are a shift and a mask, sdiv_pow2's sign
bias of such a value disappears, `movsxd` of a non-negative index becomes the
ZEXT (now a real zero extension, `mov r32, r32`).  binary_search 1.66x ->
1.10x of gcc, dijkstra -11%, qsort -9%, matrix_mul -8%, sha -7%.  Shared with
ARM (-0.03% instructions over the QEMU corpus).  Details and limits:
[`docs/optimizations/value_range_analysis.md`](../optimizations/value_range_analysis.md).

### 5. Objects, linking, runtime

- ELF64 objects with `R_X86_64_*` relocations (restore `x86_64-link.c`).
- First link via the host `cc`; then our own linker with PLT/GOT against
  glibc, then `-run`.

  **Linker done 2026-11-24:** `x86_64-tcc foo.c -o foo` links against glibc
  itself (crt1/crti/crtn, the `libc.so` ldscript, PLT/GOT, PT_INTERP
  `/lib64/ld-linux-x86-64.so.2`, PIE by default).  `x86_64-link.c` is
  upstream's, restored; `tccelf_layout.c` has an x86_64-only "linux layout"
  (first PT_LOAD maps the headers, `p_vaddr == p_offset` mod page per
  segment, `.got` before `.bss`); `.interp` is back for x86_64.
  `x86_64-libtcc1.a` holds only `dsohandle.o` so far: `lib/builtin.c`
  (`__tcc_strlen`, ...) and libgcc-style helpers (`__clzdi2`) need code the
  generator cannot emit yet.  PIE exposes the INT32-pointer bug (step 3):
  addresses above 4 GB lose their high half.
- `libtcc1` for x86_64 (few helpers) and the yasc runtime pieces (error-name
  tables).

## Open decisions

- `long double`: DECIDED 2026-11-26, x87 80-bit (glibc-compatible) on x86_64.
- `__int128`: DECIDED 2026-12-22, added on x86_64 and aarch64 together:
  [`arm64/06_int128.md`](arm64/06_int128.md).
- aarch64 (Raspberry Pi 5, Apple Silicon): [`arm64/README.md`](arm64/README.md).
