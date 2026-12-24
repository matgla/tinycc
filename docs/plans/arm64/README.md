# arm64 target (Raspberry Pi 5, Apple Silicon)

## Goal

A native `aarch64-tcc` built from this tree, in two configurations of one
backend:

| Host | OS / ABI | Objects | libc | Page size |
|---|---|---|---|---|
| Raspberry Pi 5 (Cortex-A76, Armv8.2-A) | Linux, AAPCS64 | ELF64, `R_AARCH64_*` | glibc, `/lib/ld-linux-aarch64.so.1` | 16 KB on the Pi 5 kernel (`rpi-2712`), 4 KB on most others |
| MacBook, Apple Silicon (M1..) | macOS, Apple arm64 ABI (an AAPCS64 variant) | Mach-O | libSystem (SDK `.tbd` stubs) | 16 KB |

yasc and our C compile and run there as with any other compiler, and tcc
builds itself natively on both (the fixpoint, step 11).  `__int128` comes for
both LP64 targets, x86_64 included (step 6).  An Intel MacBook is out of
scope: it would be the x86_64 backend plus the Mach-O work of step 10.

## Principles

The x86_64 plan's principles hold unchanged
([`../x86_64_target.md`](../x86_64_target.md#principles)): target-dependent
IR, the target fixed at build time, ARM output byte-identical.  Three more:

- **The x86_64 gate is a second guard.**  Every shared change keeps
  `make test-x86_64` at its baseline, as every change keeps the ARM corpus
  identical.  From step 0 on, x86_64 output is checked for identity as well,
  where a change does not mean to alter it.
- **Linux first, macOS second.**  Linux aarch64 is ELF + glibc like the x86_64
  target, and runs on the dev box under `qemu-aarch64-static`: steps 1-9 are
  developed and gated there.  macOS brings its own ABI variant, object format,
  linker and SDK, and runs only on the Mac.
- **The ABI is the system compiler's.**  `char` signedness, `long double`,
  `__int128`, struct passing: whatever gcc does on Linux aarch64 and clang does
  on macOS.  Every ABI area has a cross-check test, half our objects, half
  theirs.

## Decisions (2026-12-22)

| Question | Decision |
|---|---|
| `long double` on Linux aarch64 | As glibc: IEEE binary128, 16 bytes, align 16, in q registers at calls.  Arithmetic in `lib/` helpers with libgcc's names; constant folding in a soft binary128 shared with those helpers.  [07](07_long_double_binary128.md) |
| `long double` on macOS | = double (Apple's ABI). |
| `__int128` | Now, for x86_64 and aarch64 (not armv8m: gcc has none on 32-bit ARM).  [06](06_int128.md) |
| Pi 5 for the gate | The rig Pi (`mateusz@192.168.0.113`, Pi 5 8 GB, bookworm, glibc 2.36, gcc 12.2, 16 KB pages), shared with the boards and the Minecraft server for now.  [02](02_test_gate.md#the-shared-rig-pi) |
| Plain `char` | Unsigned on Linux aarch64, signed on macOS (ABI). |
| `arm64e` | Out: plain `arm64` runs on every Apple Silicon Mac. |
| Mac in CI | None; the macOS gate runs by hand over ssh. |

## What the x86_64 work already paid for

Taken over as it is, not redone:

- LP64 frontend: 64-bit pointer btype, `long` 64-bit, `tcc_size_t`, objects
  past 2 GB, PTR_SIZE-sized chain slots / jmp_bufs / apply blocks.
- `INT64` in one register (`RA_GPR_SLOT` 8-byte slots), pair passes off.
- `TCC_CODE_ADDR_MASK` / `TCC_FUNC_ADDR_BIAS` instead of the Thumb bit,
  `TARGET_SHIFT_COUNT`, `tcc_gen_machine_regalloc_target`,
  `TCC_FP_ARGS_IN_FP_REGS`.
- The harness: `--target=`, `tests/ir_tests/tcc_target.py`, per-target
  exclusions + baseline files, `<test>.<target>.expect`, the torture runner
  selecting by target, per-target `.ymi`, `host_countflag.h`, tests made
  portable.
- The Linux ELF layout in `tccelf_layout.c` (headers in the first PT_LOAD,
  PT_INTERP, PIE, PLT/GOT against glibc), GOT for external data.
- `ir/gen/params.c` with an argument-register -> physical-register mapping and
  `reg_size` words; `TCCAbiArgLoc` carrying per-eightbyte classes.
- `_BitInt` up to 128 bits (`frontend/gen/op/wide_bitint.c`, `lib/bitint.c`):
  the starting point of `__int128`.
- The x87 `long double` path (values in memory, `ldbl` operand field,
  `tcc_ir_restamp_ldouble`, `irop_complex_mul`): the model for binary128.

## What is x86_64-shaped now (2026-12-22)

| Layer | State |
|---|---|
| Generic code | 48 files outside `source/backend/arch/x86_64/` test `TCC_TARGET_X86_64` (`tcc.h` 19, `tccdbg.c` 8, `tcctok.h` 8, `ir/codegen.c` 7, `ir/regalloc.c` 5, ...).  Each one means "LP64", "one-register INT64", "SysV", "flags clobbered by ALU ops" or "x86 ISA" -- not told apart yet. |
| Upstream leftovers | 51 `TCC_TARGET_ARM64` / `TCC_TARGET_MACHO` lines in 14 files (`tcc.h` 14, `tccelf_reloc.c` 8, `tccdbg.c` 6, ...): upstream's, never built in this fork.  `btype.c` maps `__uint128_t` to `long double` under `TCC_TARGET_ARM64`. |
| Backend | `source/backend/arch/x86_64/` ~13.6K lines: `x86_64-gen.c` 5.5K, `x86_64-vectorize.c` 2.6K (SSE2 emitter and the loop analysis in one file), `x86_64-asm.c` 2K, `x86_64-neutral.c` (65 "not done" answers to ARM-only hooks). |
| History | The commit before `d1dae41877` has upstream's `arm64-gen.c` (2172 lines), `arm64-link.c` (322), `arm64-asm.c` (94, a stub), `lib/lib-arm64.c`, `tccmacho.c` (2480), `tests/tests2/73_arm64.c`: mine for encodings, AAPCS64 classification, relocations, Mach-O.  Value-stack codegen, not reusable directly. |
| Host tools | `qemu-aarch64-static` and `clang` installed; no aarch64 sysroot, no `aarch64-linux-gnu-gcc` yet. |

A64 sits between the two existing backends.  Like Thumb-2: load/store,
shifted-register operands, `madd`/`msub`, `ubfx`/`sbfx`/`bfi`, `cbz`/`tbz`,
flags only from `S` instructions, `ldp`/`stp`.  Like x86_64: 64-bit registers,
no IT predication (conditional select instead), PC-relative addressing
(`adrp` + `:lo12:`) instead of literal pools.  So many of the 65 hooks
`x86_64-neutral.c` declines get an A64 answer that reuses the ARM passes
(`try_ldrd_*` -> `ldp`/`stp`, `cbz_*`, `mul_const_add_fused_mop`,
`alu_takes_imm` with A64's immediate rules); the literal-pool, r9-reload,
push-count dry-run and outlining hooks stay "not done".

## Steps

Each file holds the step's design, its TODO list in commit-sized items, and
what "done" means.  Order is the dependency order; 6 and 7 can run beside 3-5
once 3 has calls.

| # | Plan | Depends on | Runs on |
|---|---|---|---|
| 0 | [Generic code says what it means](00_target_properties.md) | -- | dev box |
| 1 | [Spike: aarch64 frontend + IR, stub backend](01_spike.md) | 0 | dev box |
| 2 | [Test gate: qemu-user, rig Pi, ABI cross-checks](02_test_gate.md) | 1 | dev box, rig Pi |
| 3 | [A64 code generator](03_a64_codegen.md) | 2 | qemu-user |
| 4 | [AAPCS64 calls and varargs](04_aapcs64_abi.md) | 3 | qemu-user, rig Pi |
| 5 | [ELF, linker, runtime (Linux)](05_elf_link_runtime.md) | 3 | qemu-user, rig Pi |
| 6 | [`__int128` on x86_64 and aarch64](06_int128.md) | 0 (x86_64), 4 (aarch64) | dev box, qemu-user |
| 7 | [binary128 `long double` (Linux aarch64)](07_long_double_binary128.md) | 4 | qemu-user, rig Pi |
| 8 | [Code quality and NEON](08_code_quality.md) | 5 | rig Pi |
| 9 | [A64 inline assembler](09_inline_asm.md) | 3 | qemu-user |
| 10 | [macOS](10_macos.md) | 4, 5 | the Mac |
| 11 | [Self-host and yasc on both hosts](11_selfhost.md) | 5-7, 10 | rig Pi, the Mac |

## Status

| Step | State |
|---|---|
| 0-11 | not started |
