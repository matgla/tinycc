# 1. Spike: aarch64 frontend + IR, stub backend

[Plan index](README.md)

## Goal

`make aarch64-tcc` builds a compiler with Linux aarch64 predefines, glibc
headers from a sysroot and a backend whose every code-generation hook aborts
with its name.  Measured over `tests/ir_tests`: how far each file gets.  The
x86_64 spike ([step 1 there](../x86_64_target.md#1-spike-lp64-frontend--ir-no-backend))
found the LP64 list; this one should find only what is new: unsigned plain
`char` on LP64, binary128 `long double`, AAPCS64 classification, A64 hooks.

## Design

- `source/backend/arch/arm64/`:
  - `arm64-defs.h`: `TCC_TARGET_ARM64`, `PTR_SIZE 8`, `LONG_SIZE 8`,
    `LDOUBLE_SIZE 16` / `LDOUBLE_ALIGN 16` (Linux; macOS 8, step 10),
    `CHAR_IS_UNSIGNED`, `EM_AARCH64`, the step 0 properties (`TCC_LP64`,
    `TCC_INT64_ONE_REG`, `TCC_FP_REG_CLASS`, `TCC_HW_FCMP`,
    `TCC_LDOUBLE_IN_MEMORY`; not `TCC_TWO_ADDRESS`, not `TCC_ABI_SYSV`), the
    register numbers (x0-x30, sp, v0-v31).
  - `arm64.c`: the allocator's target (`tcc_gen_machine_regalloc_target`),
    init.
  - `arm64-stubs.c`: every `tcc_gen_machine_*` code hook -> `tcc_error("arm64:
    %s not done", __func__)`.
  - `arm64-neutral.c`: the ARM-only optimisation hooks; start as a copy of
    `x86_64-neutral.c`, steps 3/8 turn answers on.
  - `Makefile`, `libarm64.a` like `libx86_64.a`.
- Top `Makefile`: `DEF-aarch64`, `INC-aarch64`, `LIB-aarch64`, `CRT-aarch64`,
  `ELF-aarch64 = /lib/ld-linux-aarch64.so.1`, all under
  `$(AARCH64_SYSROOT)` when set (cross) and plain when the host is aarch64
  (native).  Generated headers per target in `$(GEN_DIR)` (already so).
- Predefines: `__aarch64__`, `__ARM_64BIT_STATE 1`, `__ARM_ARCH 8`,
  `__ARM_ARCH_PROFILE 'A'`, `__ARM_NEON 1`, `__ARM_FP 0xe`,
  `__ARM_FEATURE_ATOMICS 1` (LSE; `-march=armv8-a` drops it),
  `__ARM_PCS_AAPCS64 1`, `__CHAR_UNSIGNED__`, `__LP64__`, `_LP64`,
  `__SIZEOF_INT128__ 16` (after step 6), the `__LDBL_*` set for binary128
  (`__LDBL_MANT_DIG__ 113`, `__LDBL_MAX_EXP__ 16384`, ...), `__BYTE_ORDER__`
  little.  Compare with `gcc -dM -E` on the rig Pi.
- Sysroot on the dev box: Debian bookworm arm64 (what the rig Pi runs),
  `debootstrap --arch=arm64 --variant=minbase --include=libc6-dev,libgcc-12-dev
  --foreign` into `~/sysroots/bookworm-arm64` (no root needed for
  `--foreign` + `fakeroot`; the qemu-user stage is not needed for headers and
  crt files).  Alternatively `rsync` `/usr/include`, `/usr/lib/aarch64-linux-gnu`,
  `/lib/aarch64-linux-gnu`, `/usr/lib/gcc/aarch64-linux-gnu/12` from the Pi.

## TODO

- [ ] Sysroot: script `scripts/aarch64_sysroot.sh` (rsync from the rig Pi, or
      debootstrap), path in `AARCH64_SYSROOT`; document in `docs/native_build.md`.
- [ ] `arm64-defs.h`, `arm64.c`, `arm64-stubs.c`, `arm64-neutral.c`,
      `source/backend/arch/arm64/Makefile`.
- [ ] Makefile: `aarch64-tcc` target (`UNITY=no` first), `make aarch64-tcc
      AR=ar UNITY=no` builds on the dev box.
- [ ] Predefines from the target header; diff `aarch64-tcc -dM -E - </dev/null`
      against the Pi's `gcc -dM -E`, list every difference as kept or fixed.
- [ ] `aarch64-tcc -fsyntax-only` over `tests/ir_tests/*.c`: count, then sort
      the failures (asm, `long double`, `char` signedness, varargs, other).
- [ ] `-c -O0` and `-c -O2`: which stub each file reaches first (a histogram,
      as the x86_64 table).
- [ ] `UNITY=yes` group for arm64 in `source/unity/`.
- [ ] ARM and x86_64 corpora identical (only new files and new `#if`s).
- [ ] Write the measured table into this file and the README status.

## Done when

`aarch64-tcc` builds both ways, the three measurements are recorded here, the
two existing corpora are identical.
