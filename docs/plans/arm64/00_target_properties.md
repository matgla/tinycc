# 0. Generic code says what it means

[Plan index](README.md)

## Goal

No `TCC_TARGET_X86_64` outside `source/backend/arch/x86_64/`, the target
headers (`*-defs.h`) and the Makefile.  Generic code asks a named property or
a backend hook instead, so aarch64 turns on what it shares with x86_64 (LP64,
one-register INT64, hardware FP compares, values in memory for `long double`)
and with ARM (three-address ALU, bit-field extract, post-increment) by setting
properties, not by adding `|| defined TCC_TARGET_ARM64` to 48 files.

Nothing changes in the output of either compiler.

## Where the gates are (2026-12-22)

By what they mean; the names are proposals, settled in the first commit.

| Property / hook | Meaning | Sites |
|---|---|---|
| `TCC_LP64` | pointer and `long` are 64-bit | `frontend/gen/nested/nested.c` (2), `frontend/gen/builtin/fp.c:135` (apply block), `frontend/gen/value/longlong.c:1155`, `frontend/gen/type/cast.c:1311`, `frontend/gen/op/op.c:1160` -- check each, some are SysV |
| `TCC_INT64_ONE_REG` | a 64-bit value takes one register, `RA_GPR_SLOT` 8-byte slots | `ir/machine_op.c:380`, `ir/vreg.c:484`, `ir/regalloc_entry.c:627` |
| `TCC_FP_REG_CLASS` | float/double live in their own register file as the FLOAT class (xmm, v) | `ir/regalloc.c:1111,1163,1259,1286` |
| `TCC_HW_FCMP` | FCMP is an instruction, unordered gives LT/LE false, GE/GT true | `opt/ssa/cfg/branch.c:1524,1824`, `opt/ssa/scalar/narrow.c:539` |
| `TCC_TWO_ADDRESS` | `d = a op b` costs a mov unless d == a | `ir/regalloc.c:1568`, `ir/regalloc_entry.c:2854`, `ir/regalloc_priv.h:393` |
| `RA_NUM_INT_REGS`, `RA_INT_K_MAX`, alloc orders | register file shape | `ir/regalloc_priv.h:386`, `ir/regalloc_scan.c:2775,2814` -> into `*-defs.h` / `tcc_gen_machine_regalloc_target` |
| hook `remat_imm_cheap` | rematerialising an immediate costs one insn | `ir/regalloc_entry.c:182` |
| hook `has_postinc` | LOAD/STORE_POSTINC exist | `ir/regalloc_post.c:1572` |
| hook `has_bitfield_extract` | UBFX/SBFX are one insn | `opt/ssa/scalar/narrow.c:227` |
| `TCC_ABI_SYSV` | SysV classification (eightbytes, named_arg_fp_regs for va_start, declared alignment on the stack) | `ir/gen/params.c:80,212,266,442`, `ir/tccir.h:854`, `opt/flat/memory/struct_arg_split.c:470`, `machine/tccls.h:39` |
| `TCC_LDOUBLE_IN_MEMORY` | `long double` wider than double, kept in memory (x87 now, binary128 next) | `ir/tccir_operand.c:482`, `opt/ssa/memory/slot_const.c:566,609`, `tcc.h` x87 block |
| `TCC_COMPLEX_CONST_IN_RODATA` | complex constants named as memory | `ir/tccir_operand.c:523`, `ir/regalloc_scan.c:1893` (packed complex in a slot) |
| hook `target_loop_passes` | backend-provided loop passes (sum idiom, vectorizer) | `opt/function_pipeline.c:794,819`, `opt/include/opt.h:397` |
| tuning constants per target | unroll body limits, memcpy inline size, LICM of ZEXT / variable reads | `opt/ssa/loop/loop_unroll_partial.c:39`, `opt/flat/memory/mem_inline.c:256,660`, `opt/flat/loop/licm.c:813,2300`, `opt/flat/memory/sra.c:292,316`, `opt/ssa/memory/load_cse.c:474`, `frontend/gen/inline/analysis.c:69` |
| `TCC_ELF_LINUX_LAYOUT` | glibc executable layout (headers mapped, PT_INTERP, `.got` before `.bss`) | `obj/tccelf_layout.c:497,702,809,995`, `obj/tccelf_output.c:1402`, `obj/tccelf_load.c:568,585` |
| per-target tables | relocations, DWARF register numbers / CFA, token lists, predefines | `obj/tccelf_reloc.c` (4), `obj/tccdbg.c` (8), `frontend/tcctok.h` (8), `frontend/tccpp.c:4150,4483`, `frontend/gen/core/state.c:247`, `frontend/gen/builtin/misc.c:525`, `frontend/tccasm.c:2301`, `driver/tcc.c` (3), `driver/libtcc.c` (2) |
| host folding | `long double` folded in the host's type | `frontend/gen/core/predicates.c:123`, `frontend/gen/op/float.c:29` -- step 7 replaces it |
| `source/include/tcc.h` (19) | each of the above, at its definition | -- |

Upstream leftovers: 51 `TCC_TARGET_ARM64` / `TCC_TARGET_MACHO` lines in 14
files.  `btype.c`'s `__uint128_t` -> `long double` alias is wrong for us (step
6 gives the real type).

## Guard

- ARM: `scripts/corpus_identity.py` (the 4720 compiles), byte-identical.
- x86_64: the same script with `--compiler x86_64-tcc` (added in this step) --
  byte-identical over `tests/ir_tests` at -O0/-O1/-O2/-Os, and
  `make test-x86_64` at its baseline.
- Both compilers still build with `UNITY=yes` and `UNITY=no`.

## TODO

- [ ] `scripts/corpus_identity.py`: a `--compiler`/`--target` option, x86_64
      reference set recorded from the current tip.
- [ ] `source/include/tcc.h`: define the properties, all from the target
      headers (`arm-thumb-defs.h`, `x86_64-defs.h`); a `static_assert`-style
      `#error` when a target defines none of `TCC_LP64` / ILP32.
- [ ] Replace the `ir/` gates (machine_op, vreg, regalloc*, tccir_operand,
      params, tccir.h).  One commit per property; identity on both after each.
- [ ] Move `RA_NUM_INT_REGS` / `RA_INT_K_MAX` / the two allocation orders into
      the target (`tcc_gen_machine_regalloc_target` gains the orders).
- [ ] Hooks `remat_imm_cheap`, `has_postinc`, `has_bitfield_extract`: ARM
      answers in `arm.c`, x86_64 in `x86_64-neutral.c`.
- [ ] `opt/` gates: properties + a `TargetTuning` struct (unroll limits,
      memcpy inline max, LICM switches) read from the backend.
- [ ] `target_loop_passes`: `function_pipeline.c` calls the backend's list;
      x86_64 returns sum_idiom + vectorize, ARM none.
- [ ] `obj/` gates: `TCC_ELF_LINUX_LAYOUT`; relocation and DWARF tables keyed
      by `EM_*` / the target header.
- [ ] Frontend and driver gates: predefines and token lists from the target
      header (`TARGET_PREDEFS`, `TARGET_TOKS`), the rest by property.
- [ ] Drop the unused upstream `TCC_TARGET_ARM64` / `TCC_TARGET_MACHO`
      branches (step 1 brings back what it needs, written against the
      properties).
- [ ] `grep -rn TCC_TARGET_X86_64 source | grep -v arch/x86_64 | grep -v defs.h`
      is empty; add it to `scripts/` as a check `make test` runs.

## Done when

The grep check passes in `make test`, ARM and x86_64 corpora are identical to
the step's base, the x86_64 gate is at its baseline.
