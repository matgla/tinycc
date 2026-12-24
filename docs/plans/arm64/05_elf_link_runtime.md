# 5. ELF, linker, runtime (Linux)

[Plan index](README.md)

## Goal

`aarch64-tcc foo.c -o foo` links against glibc itself, the binary runs on the
rig Pi (16 KB pages) and under qemu; `-run` works on the Pi; `-shared` builds
a library glibc's loader accepts.  Until this step the gate links with the
sysroot's gcc (or `ld.bfd` from `binutils-aarch64-linux-gnu`) -- step 3 can
start before this one.

## Objects

ELF64, `EM_AARCH64`, RELA.  Relocations step 3 emits and the linker resolves:

| Relocation | Used by |
|---|---|
| `R_AARCH64_CALL26`, `JUMP26` | `bl`, tail `b` (through PLT for undefined / preemptible) |
| `R_AARCH64_CONDBR19`, `TSTBR14` | only across sections (normally resolved in the backend) |
| `R_AARCH64_ADR_PREL_PG_HI21`, `ADR_PREL_LO21` | `adrp`, `adr` |
| `R_AARCH64_ADD_ABS_LO12_NC` | `add :lo12:` |
| `R_AARCH64_LDST{8,16,32,64,128}_ABS_LO12_NC` | `ldr/str :lo12:` (scale per size) |
| `R_AARCH64_ADR_GOT_PAGE`, `LD64_GOT_LO12_NC` | external data, weak undefined functions |
| `R_AARCH64_ABS64`, `ABS32`, `PREL32`, `PREL64` | data words, `.eh_frame`, label differences |
| `R_AARCH64_TLSLE_*`, `TLSIE_*` (`ADR_GOTTPREL_PAGE21`, `LD64_GOTTPREL_LO12_NC`) | `_Thread_local` in executables |
| `R_AARCH64_TLSDESC_*` | `_Thread_local` in `-shared` (later) |
| dynamic: `RELATIVE`, `GLOB_DAT`, `JUMP_SLOT`, `ABS64`, `TLS_TPREL64` | PIE and libraries |

## Linking

- `source/backend/arch/arm64/arm64-link.c` from the commit before
  `d1dae41877` (upstream, 322 lines): `code_reloc`, `gotplt_entry_type`,
  `create_plt_entry`, `relocate_plt`, `relocate`.  Brought to this tree's
  `tccelf_*` interfaces as `x86_64-link.c` was; checked by linking every gate
  program with it instead of gcc.
- Layout: step 0's `TCC_ELF_LINUX_LAYOUT`, with segment alignment from
  `ELF_PAGE_SIZE` = **65536** for aarch64 (the largest page size a kernel may
  use: 4, 16 or 64 KB by kernel build; the Pi 5's is 16 KB).  `p_align` 0x10000, `p_vaddr ==
  p_offset` mod 0x10000, `PT_GNU_RELRO` page-rounded.  A test that loads one
  binary on the Pi with 16 KB pages is in the rig gate.
- PIE by default (as x86_64), `-no-pie` supported.
- PLT entries: the standard 16-byte `adrp x16, GOT; ldr x17, [x16, :lo12:];
  add x16, x16, :lo12:; br x17`, PLT0 32 bytes.
- `crt1.o`, `crti.o`, `crtn.o` from `CRT-aarch64`; the `libc.so` linker
  script; interpreter `/lib/ld-linux-aarch64.so.1`.
- No `GNU_PROPERTY_AARCH64_FEATURE_1_AND` (BTI/PAC) note: without it the
  loader does not enforce BTI, so our code needs no `bti c` landing pads.

## Runtime: `aarch64-libtcc1.a`

| File | Content |
|---|---|
| `lib/va_list.c` | `__va_arg` for AAPCS64 (step 4) |
| `lib/builtin.c` | `__tcc_*` string helpers, C first; NEON `__tcc_strlen` in step 8 |
| `lib/yasc.c` | yasc error names |
| `lib/dsohandle.c` | `__dso_handle` |
| `lib/stdatomic.c`, `lib/atomic.S` | atomics not inlined (16-byte `__atomic_*`: `casp`) |
| `lib/aarch64_libgcc.c` | `__clear_cache`, `__multi3`.. (step 6), binary128 helpers (step 7) |
| `lib/bitint.c` | `_BitInt` > 64 helpers (already target-neutral C) |

`__clear_cache(begin, end)`: `dc cvau` per D-cache line, `dsb ish`, `ic ivau`
per I-cache line, `dsb ish; isb` (line sizes from `ctr_el0`).

## `-run`

`mmap` RW, relocate, `mprotect` RX, `__clear_cache` over the code;
trampolines for nested functions already live in .text (step 4), so no
executable stack.

## TODO

- [ ] Restore `arm64-link.c`; relocation table entries in
      `obj/tccelf_reloc.c` (step 0's per-target tables).
- [ ] Objects: one gate program per relocation kind linked by gcc from our
      `.o` (the gcc-linked gate keeps working through this step).
- [ ] Static non-PIE executable of hello world with our linker, run under
      qemu, then on the Pi.
- [ ] PIE, PLT/GOT against glibc; the whole gate linked by `aarch64-tcc`.
- [ ] 64 KB segment alignment; a rig test that a gate binary runs on the
      16 KB-page kernel; `readelf -l` check in a unit test.
- [ ] TLS local-exec / initial-exec; `_Thread_local` tests pass.
- [ ] `aarch64-libtcc1.a` (`make aarch64-runtime`) with the files above.
- [ ] `-run` on the Pi (a test in the rig gate).
- [ ] `-shared` with TLSDESC; a library loaded by a gcc-built program.
- [ ] `.eh_frame` / CFI for A64 (`tccdbg.c` per-target table: DWARF regs
      x0=0..x30=30, sp=31, v0=64; CFA = x29+16): gdb backtraces and C++-free
      unwinding (`backtrace()`) work.
- [ ] `-g` DWARF with aarch64 register numbers; gdb on the Pi steps through.

## Done when

The aarch64 gate links everything with `aarch64-tcc` (no gcc in the loop),
on qemu and on the Pi; `-run`, TLS and `-shared` have tests in the gate.
