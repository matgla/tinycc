# Float ABI, FPU and FP runtime: what each flag does

Four flags decide how a floating point operation is compiled. They answer four different questions and are easy to
mix up. Read this before you touch `-mfloat-abi`, `-mfpu`, `lib/fp/` or a test that needs a particular ABI.

## 1. The four questions

| Flag | Question it answers | Values |
|---|---|---|
| `-mfloat-abi=` | How are FP arguments/results passed, and may FP instructions appear at all? | `soft`, `softfp`, `hard` |
| `-mfpu=` | Which FP unit does the target have (what may be emitted inline)? | `none`, `fpv4-sp-d16`, `fpv5-sp-d16`, `fpv5-d16`, `rp2350` (= FPv5-SP plus the DCP double coprocessor), `auto`, `vfp*`, `neon*` |
| `-mfp-inline=` | May the backend emit FP instructions, or must every FP op become an `__aeabi_*` call? | `auto` (default), `none` |
| `-mfp-lib=` | How is the `__aeabi_*` runtime bound at link? | `auto`, `static` (`fp/lib<name>.a`), `shared` (`-l<name>`, loader) |

- `-mfloat-abi=soft`: no FP instruction anywhere in the image, arguments in r0-r3. Whatever `-mfpu` says is ignored
  for code generation (`arm_determine_fpu_config`, `arm-thumb-gen.c`). Links `libsoftfp`.
- `-mfloat-abi=softfp`: FP instructions allowed (as far as `-mfpu` says), arguments still in r0-r3 (base AAPCS).
  **This is the compiler's built-in default ABI** (`libtcc.c`: `s->float_abi = ARM_SOFTFP_FLOAT`).
- `-mfloat-abi=hard`: AAPCS-VFP, float arguments/results in `s0-s15`. Links **no** FP runtime of its own (libgcc's is
  used). Only single precision is hard-float so far: doubles still go through `__aeabi_*` calls
  (comment above `test-fp` in the top `Makefile`).
- `-mfp-inline=none`: "hardware behind a call". Keeps the `-mfpu` (so the hardware-backed runtime is linked and the
  image says it needs the unit) but turns every op into a call. Use this, not `-mfloat-abi=soft -mfpu=rp2350`.
- `dcp` = the RP2350 **D**ouble **C**o**p**rocessor on CP4. `-mfpu=rp2350` emits `mcrr`/`cdp`-style DCP sequences for
  `double` and plain `vmul.f32` & co. for `float`. It does not exist on QEMU's MPS2-AN505: a DCP instruction there is
  a NOCP UsageFault.

## 2. The default is not "soft"

With no FP flags at all, a `float` op is inline `vmul.f32` and a `double` op is a DCP `mcrr` sequence **on a cross
compiler built by `build_rootfs.sh`**, because that build passes `-DCONFIG_TCC_DEFAULT_FPU=ARM_FPU_RP2350`
(`libtcc.c`: the default `-mfpu`; the ABI stays softfp). A compiler built without it has `-mfpu=auto`, which resolves
to the soft table: every op is a call.

So never rely on the default for anything that must not touch an FPU. Say it:

- no FP instructions at all: `-mfloat-abi=soft` (what the test Makefile uses) or `-mfpu=none`;
- FPU inline, base ABI: `-mfloat-abi=softfp -mfpu=fpv5-sp-d16`;
- FPU inline, VFP ABI: `-mfloat-abi=hard -mfpu=fpv5-sp-d16`.

## 3. What a flag combination produces

Measured with `armv8m-tcc -ccompat -O1 -c` on `double f(double a, double b){return a*b+1.0;}` and
`float g(float a, float b){return a*b;}`:

| Flags | `float` op | `double` op | FP runtime linked (`tccelf_get_fp_lib_name`) |
|---|---|---|---|
| none (rootfs-built cross) | inline `vmul.f32` | DCP `mcrr` | `librp2350fp` |
| `-mfloat-abi=soft` | `__aeabi_*` call | `__aeabi_*` call | `libsoftfp` |
| `-mfpu=none` | call | call | `libsoftfp` |
| `-mfloat-abi=softfp -mfpu=fpv5-sp-d16` | inline | call | `libvfpv4sp` |
| `-mfloat-abi=hard -mfpu=fpv5-sp-d16` | inline, `s0`-based ABI | `__aeabi_dadd`/`dmul` call | none (libgcc) |
| `-mfloat-abi=softfp -mfpu=rp2350` | inline | DCP | `librp2350fp` |
| `-mfloat-abi=softfp -mfpu=rp2350 -mfp-inline=none` | call | call | `librp2350fp` |

Runtime per `-mfpu` (when the ABI is not `soft` or `hard`): `fpv4-sp-d16`, `fpv5-sp-d16`, `vfpv4` -> `libvfpv4sp`;
`rp2350` -> `librp2350fp`; `fpv5-d16`, `neon*` -> `libvfpv5dp`; anything else -> `libsoftfp`.
Sources: `lib/fp/soft` (pure C), `lib/fp/arm/vfpv4-sp`, `lib/fp/arm/vfpv5-dp`, `lib/fp/arm/rp2350`
(`lib/fp/README.md`). `libvfpv4sp` is self-contained: its doubles and compares are compiled from `soft/`.

The ABI of an object and of the libraries it links must match: a soft/softfp image linked against a hard-float
newlib reads arguments from the wrong registers. `readelf -A obj.o`: `Tag_ABI_VFP_args` is present only for `hard`;
`Tag_FP_arch` is 0 for `soft`.

## 4. In the test suites

- IR/QEMU suite (`tests/ir_tests/`): everything is built with **`soft`** unless said otherwise
  (`qemu_run.py`: `DEFAULT_FLOAT_ABI = os.environ.get("TCC_FLOAT_ABI", "soft")`; `qemu/mps2-an505/Makefile`:
  `FLOAT_ABI ?= soft`, flags `-mfloat-abi=soft` without `-mfpu`). The whole suite under another ABI:
  `TCC_FLOAT_ABI=hard ...` or `make test-fp FLOAT_ABI=hard|softfp|soft`. The Makefile `FPU` default is `fpv5-sp-d16`.
- A single test under hard float: put it in `HARD_FLOAT_TEST_FILES` (`test_qemu.py`, run by
  `test_hard_float_execution` with `-mfloat-abi=hard -mfpu=fpv5-sp-d16` and the hard-float libs). Example in both
  lists: `1036_apply_args_hard_float.c`. A test in `TEST_FILES` only never runs under hard float.
- `bench/register_test.py` registers into `TEST_FILES` only (it has no float ABI option). For a bug that exists only
  under `-mfloat-abi=hard` or `softfp` register the test by hand in `HARD_FLOAT_TEST_FILES` as well; a soft-only run
  of it would pass on the unfixed compiler.
- A different ABI for one test's own flags (not the whole suite): pass `float_abi=` to `_run_qemu_test` as
  `test_fp_contract_fma` does.
- Anything that must not use an FPU (helper libs on a board without one) says `-mfpu=none`
  (see the comment in `qemu/mps2-an505/Makefile`).
- Bug-desk judge programs: `// float-abi: hard` builds and links for AAPCS-VFP
  (`-mfloat-abi=hard -mfpu=fpv5-sp-d16`, hard-float newlib), `// flags: ...` adds any of the flags above
  (`scripts/review_pipeline.py`).

## 5. Checklist when an FP bug depends on the mode

1. Which of the four flags does the report name? Reproduce with exactly those; the default differs per build (section 2).
2. `armv8m-tcc -ccompat -O1 -c x.c -o x.o && arm-none-eabi-objdump -dr x.o` shows what was emitted inline and what
   is a call (`R_ARM_THM_CALL __aeabi_*`).
3. `readelf -A x.o` shows the ABI the object claims.
4. Check the code under all of `soft`, `softfp` and `hard`; a fix that only holds for the default mode is a regression
   in the others (`make test-fp FLOAT_ABI=hard` and `FLOAT_ABI=softfp`).
5. Do not change `lib/fp/` and the compiler's lowering in the same step without a test for each ABI: the runtime and
   `ir_put_soft_call_fpu_if_needed()` (`ir/gen/softfloat.c`) read the same `has_*` bits of the FPU table.
