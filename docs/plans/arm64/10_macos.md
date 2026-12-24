# 10. macOS (Apple Silicon)

[Plan index](README.md)

## Goal

`aarch64-tcc` built for macOS (`TCC_TARGET_MACHO` on top of
`TCC_TARGET_ARM64`) compiles C against the macOS SDK, writes Mach-O objects
and, in the end, signed executables itself.  It runs on the MacBook only:
there is no emulation on the dev box, so this step's gate is the step 2
runner over ssh to the Mac, by hand (no CI).

## Apple arm64 ABI vs AAPCS64

| | Linux AAPCS64 | Apple arm64 |
|---|---|---|
| plain `char` | unsigned | signed |
| `long double` | binary128 (step 7) | = double, 8 bytes |
| `wchar_t` | `unsigned int` | `int` |
| varargs | 32-byte struct, register save areas | `va_list` is `char *`; every variadic argument on the stack, 8-byte slots (16 for 16-aligned) |
| named stack arguments | 8-byte slots | packed at their natural size and alignment |
| small int arguments (< 32 bits) | callee must not assume extension | **caller** extends to 32 bits; callee may rely on it |
| x18 | free | reserved (never used: already so from step 3) |
| frame pointer | optional | x29 always a valid frame record |
| symbols | `f` | `_f` |
| nested functions | GNU C (x18 chain) | not offered (clang has none): diagnosed |
| red zone | none | 128 bytes below sp (not used by us) |
| TLS | ELF TLS models | `__thread_vars` descriptors (TLV), `tlv_get_addr` |

## Steps

### 10.1 ABI switches

The classifier from step 4 with an `apple` flag:
- [ ] Predefines: `__APPLE__`, `__MACH__`, `__aarch64__`, `__arm64__`,
      `__ARM64_ARCH_8__`, signed char, `__LDBL_*` = double's,
      `__USER_LABEL_PREFIX__ _`; diff with `clang -dM -E`.
- [ ] `long double` = double (type size 8, no ldbl flag).
- [ ] Variadic callers: variadic arguments to the stack; `va_list` =
      `char *`, `va_arg` inline pointer bump (no `__va_arg` helper).
- [ ] Packed named stack arguments; caller-side extension of small ints.
- [ ] `_` prefix on every C symbol (the asm label mechanism
      `asm("name")` gives the exact name).

### 10.2 Mach-O objects, linked by the system `cc`

- [ ] `source/obj/tccmacho.c` from the commit before `d1dae41877`: keep the
      object-writing part first (`MH_OBJECT`, `LC_SEGMENT_64` with sections
      `__TEXT,__text`, `__TEXT,__cstring`, `__TEXT,__const`,
      `__DATA,__data`, `__DATA,__bss`, `__DATA,__const`, `LC_SYMTAB`,
      `LC_DYSYMTAB`, `LC_BUILD_VERSION`).
- [ ] Relocations: `ARM64_RELOC_BRANCH26`, `PAGE21`, `PAGEOFF12`,
      `GOT_LOAD_PAGE21`, `GOT_LOAD_PAGEOFF12`, `UNSIGNED`, `SUBTRACTOR`,
      `ADDEND`, `POINTER_TO_GOT`; `TLVP_LOAD_PAGE21/PAGEOFF12` later.
- [ ] `clang foo.o -o foo` (ld-prime) links our objects; hello world runs.
- [ ] Compact unwind or `__eh_frame` (`__LD,__compact_unwind` is what clang
      emits; `__eh_frame` with CFI is accepted): backtraces in lldb.
- [ ] Gate over ssh: `aarch64_macos_baseline.txt`, exclusions (nested
      functions, glibc-specific tests, `long double` width).

### 10.3 SDK headers

`xcrun --show-sdk-path` -> `$SDK/usr/include`; frameworks not needed.
Clang extensions the headers use, each accepted or defined away:

- [ ] `__has_feature`, `__has_extension`, `__has_attribute`,
      `__has_builtin`, `__has_include` (the `__has_*` ones answer for what tcc
      really supports).
- [ ] Nullability: `_Nullable`, `_Nonnull`, `_Null_unspecified`,
      `__nullable`, ... (ignored qualifiers).
- [ ] `__attribute__((availability(...)))`, `__API_AVAILABLE`,
      `__OSX_AVAILABLE_STARTING`: parsed and ignored.
- [ ] `__asm("_name$INODE64")`-style symbol renames honoured.
- [ ] Blocks (`^`) in `<stdlib.h>` (`qsort_b`, ...) behind
      `__BLOCKS__`: leave `__BLOCKS__` undefined.
- [ ] `__builtin_*` the headers call (`__builtin_bswap*`, `__builtin_va_*`,
      `__builtin_object_size`, `__builtin___memcpy_chk` family).
- [ ] Header sweep: every `$SDK/usr/include/*.h` and `sys/*.h` under
      `-fsyntax-only` (the step 6 sweep script), failures listed and fixed.

### 10.4 Our linker

- [ ] `MH_EXECUTE` PIE from `tccmacho.c`: `__PAGEZERO`, `__TEXT`,
      `__DATA_CONST`, `__DATA`, `__LINKEDIT`, `LC_MAIN`, `LC_LOAD_DYLINKER`
      (`/usr/lib/dyld`), `LC_LOAD_DYLIB` libSystem, `LC_UUID`,
      `LC_BUILD_VERSION`, 16 KB page alignment.
- [ ] Libraries from the SDK's `.tbd` text stubs (YAML subset:
      `install-name`, `exports` / `symbols` per target `arm64-macos`):
      `libSystem.tbd` and its re-exports; the dylibs are in the dyld shared
      cache, not on disk.
- [ ] Binding: `LC_DYLD_CHAINED_FIXUPS` (current macOS) or
      `LC_DYLD_INFO_ONLY` (still accepted): pick what upstream's version
      did, check it on the Mac's macOS release.
- [ ] Stubs: `__TEXT,__stubs` (`adrp x16, GOT; ldr x16, [x16, :lo12:]; br x16`)
      for calls to dylib functions.
- [ ] **Code signing**: the arm64 kernel kills unsigned executables.  First
      `codesign -s - foo` after the link (driver runs it when found); then
      our own ad-hoc signature: `LC_CODE_SIGNATURE` -> a SuperBlob with one
      CodeDirectory (SHA-256 hash per 4 KB page of the file up to the
      signature, identifier, flags `adhoc | linker-signed`), written last in
      `__LINKEDIT`.  Check with `codesign -v -v`.

### 10.5 `-run`

- [ ] `mmap(MAP_JIT)`, `pthread_jit_write_protect_np(0)` while writing,
      `(1)` before running, `sys_icache_invalidate`.  Hardened runtime is
      not involved for a plain command-line tool.

### 10.6 ABI cross-check

- [ ] `test_aarch64_abi.py --apple`: the generated programs half clang, half
      tcc, both ways, -O0..-O2; the Apple-specific cases (char arguments
      checked for caller extension, variadic doubles, packed stack args).

## TODO order

10.1 -> 10.2 (gate starts here, linked by clang) -> 10.3 -> 10.6 -> 10.4
(gate switches to our linker) -> 10.5.

## Done when

The macOS gate links with `aarch64-tcc` and signs its executables, the ABI
test passes both ways against clang, the SDK header sweep is clean.
