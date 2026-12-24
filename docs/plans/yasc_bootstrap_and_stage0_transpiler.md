# Plan: Porting `tinycc` to YasC via an Unsafe Stage-0 C Transpiler

**Goal:** Enable `tinycc` itself to be written incrementally in the YasC dialect (gaining static `-Wlifetime` safety, `.ymi` modules, `defer`, slices `[]T`, methods, and OOP) without breaking bootstrap from a host C compiler (`gcc` / `clang`), by splitting bootstrapping into an **unsafe frontend-only Stage-0 `yasc → C` transpiler** and a **full Stage-1 / Stage-2 compiler**.

---

## 1. Motivation: What Porting `tinycc` to YasC Buys Us

1. **Compile-time memory safety on compiler internals (`docs/yasc/cheatsheet.md`):**
   - `owned` / `view` / `borrows(...)` / `drop` and non-null `*` (`*?` explicit nullable) catch use-after-free, double-free, buffer-leak-on-early-return, and null-dereference bugs in `TCCIRState`, `IRCFG`, `TokenString`, `CString`, and optimizer scratch arrays statically — instead of discovering them dynamically via ASan or fuzz seeds.
2. **Scoped deterministic cleanup (`defer`, `docs/yasc/errors.md`):**
   - Eliminates error-prone multi-buffer `tcc_free(...)` tails and duplicated early-exit cleanup blocks inside giant functions (`tcc_ir_codegen_generate`, `sl_forward`, `sra_objects`, `ssa_opt_load_cse`) without C++ exception/unwind tables.
3. **Modules (`.ymi`) instead of `tcc.h` + Unity builds (`docs/yasc/modules.md`, `Makefile:447–460`):**
   - `Makefile` documents that parsing `tcc.h` (~560 KB / ~14k lines) across ~324 sources consumed 20–65% of self-compile time, requiring `source/unity/` and `--whole-archive`. Replacing header re-parsing with pre-parsed `.ymi` module interfaces directly cuts self-host CPU/RAM usage on RP2350 and removes `USING_GLOBALS` / manual `.h`+`.c` duplication.
4. **Checked variants & slices (`yasc_tagged`, `[]T` in `docs/yasc/slices.md`):**
   - Tag-checked unions (`IROperand`, `MachineOperand`, pool entries) stop silent union field mismatches, and `[]IRQuadCompact` replaces ad-hoc `(ptr, count)` parameter pairs.
5. **Methods & OOP with devirtualization (`docs/yasc/methods.md`, `docs/plans/yasc_oop_inheritance_and_devirtualization.md`):**
   - Turns flat C symbol prefixes (`tcc_ir_*`, `cfg_*`) into cohesive struct methods and gives clean interface boundaries (`RegAllocTarget`, target architectures `arm` / `x86_64`) without manual function-pointer wiring.
6. **Compiler dogfooding:**
   - Compiling `tinycc` in YasC turns the compiler codebase itself into the primary validation harness for `-Wlifetime`, modules, slices, and OOP before user applications hit edge cases.

---

## 2. Core Bootstrap Insight: Frontend-Only Unsafe Stage 0

Because every YasC construct has a direct C11 representation (`TAG__NAME` functions for methods, scoped expansion for `defer`, `{ ptr, len }` / 64-bit representation for `[]T`, errno-style tagged structs for `!T`, `struct Base` at offset `0` + `const VTable *` for OOP, `nullptr` → `((void *)0)`), YasC can be lowered straight to standard C11 for host `gcc`/`clang`.

Crucially, in `tinycc`'s architecture today:
- Static safety checks — `-Wlifetime` (`source/ir/lifetime.c:2`), bounds analysis (`source/ir/bounds.c:14`), taint (`source/ir/taint.c:14`), and `tcc_ir_tag_check` — execute **on raw `TCCIRState`** *after* frontend parsing/IR generation, right before `source/opt/` and `source/backend/`.
- Therefore, **Stage 0 needs neither `source/ir/` safety passes nor `source/opt/`/`source/machine/`/`source/backend/`/`source/obj/`**:

```
  [Stage 0: Host C Compiler (gcc/clang) builds tiny Stage-0 binary from C]
      Stage-0 links ONLY: driver + preprocessor (tccpp.c) + frontend type/C-emitter
      Stage-0 skips: IR lifetime/bounds/taint checks, source/opt, machine, arch backend, obj/linker
                    │
                    ▼  transpiles compiler YasC sources (unsafe) → plain C11
  [Host gcc / clang] compiles Stage-0 C11 output → Stage-1 `armv8m-tcc` (full compiler)
                    │
                    ▼  Stage-1 compiles the SAME YasC sources WITH full checks enabled
  [Stage-2 + -fsyntax-only gate]:
      Runs source/ir/lifetime.c + bounds.c + taint.c + source/opt + ARMv8-M backend
      → Verifies all ownership/nullability/bounds contracts AND emits final ARMv8-M binary
```

### Why this division works
1. **Minimal Stage-0 TCB & fast host build:** Dropping `libir.a`, `libopt.a`, `libmachine.a`, `libarm.a`, and `libobj.a` removes >75% of the compiler from Stage 0 (`libopt.a` + `libir.a` + `libarm.a` + `libobj.a` alone account for ~3.58 MB of host library text). Stage 0 has no register allocator, no optimizer passes, and no ELF/YAFF writer to maintain in two dialects.
2. **Zero loss of safety guarantees:** Every pull request and self-host build still compiles through **Stage 1**, which executes `lifetime.c`, `bounds.c`, `taint.c`, and all strict YasC diagnostics before producing Stage 2 or shipping binaries.

---

## 3. Existing Foundations vs Missing Pieces for `yasc → C` Transpilation

### Already Present in `tinycc`
- **Header & declaration rewriting:** `source/driver/yasc_cheader.c` (`-yasc-c-header`, `docs/yasc/c_headers.md`) already strips pointer/ownership qualifiers (`owned`, `view`, `?`, `borrows`, `drop`, `in`/`out`/`inout`), converts `nullptr`, expands parameter-array annotations, and respects `#pragma tcc c_begin` / `c_end`.
- **Module C-interface emission:** `source/frontend/gen/decl/module.c:4405–4670` (`-fmodule-header=`) already maintains `yasc_cheader` / `yasc_cheader_pub` token streams to emit valid C declarations from exported YasC modules.
- **Method symbol rewriting:** `source/frontend/gen/decl/method.c` already translates member functions to `TAG__NAME` C declarations.

### Why Token-Only Translation Is Not Enough for Function Bodies
Header translation (`yasc_cheader.c`) works lexically because declarations rarely depend on expression types. Inside function bodies, several YasC features **require resolved `CType` / `Sym` information**:
- **Member vs method vs virtual dispatch (`unary.c:839`):** distinguishing `obj.field` from `obj.m(...)` (`TAG__m(&obj, ...)`), inherited `Base.m(&obj.base, ...)`, and virtual `(p->__vptr->m)(p)`.
- **Slices (`expr/yasc_slices.c`):** knowing whether `x[i]` / `x.len` / `x[a:b]` operates on a `[]T` slice (`ptr + len` struct/helper) or a C pointer/array/struct.
- **Error unions (`expr/yasc_errors.c`):** knowing the concrete `!T` payload/error layout for `try` and `catch`.
- **Default arguments (`decl/default_arg.c`), `auto`/type-inferred helpers, and tagged unions (`yasc_tagged`):** injecting omitted arguments or tag discriminants during lowering.
- **Scoped `defer` (`stmt/defer.c`):** replaying deferred blocks at every `return` / `break` / `continue` / `goto` exit of the enclosing scope.

### Recommended Stage-0 C-Emitter Architecture
Build Stage 0 (`yasc2c` mode or dedicated host target using `driver` + `tccpp.c` + `source/frontend/gen/`) on top of the **existing frontend parser and type checker** rather than a separate lexer:
1. Keep `#ifdef STAGE0_C_EMITTER` (or a clean vtable/sink abstraction replacing `tcc_ir_put` / `vtop` machine emission in `frontend/gen/`) in pure C11 — the small Stage-0 subset stays written in plain C11 forever so `gcc`/`clang` can always build it cleanly.
2. Emit C11 per translation unit using:
   - `module.c`'s `yasc_cheader` logic for imported `.ymi` types/prototypes + struct/VTable definitions;
   - frontend-resolved expression/statement lowering (`TAG__m(...)`, `(p->__vptr->m)(p)`, expanded `defer` blocks, `{ ptr, len }` slice helpers, tagged `!T` structs) with `#line` directives preserved for debuggability under host `gcc`.
3. Optionally cache/bundle a verified generated C snapshot for CI/tarball builds so users on targets without a prior `tcc` binary can compile Stage 1 with just `cc` (`gcc`/`clang`), and immediately self-verify with Stage 1.

---

## 4. Incremental Migration Strategy (No Big-Bang Rewrite)

`tinycc` already supports mixed files via `#pragma yasc` and `#pragma tcc c_begin` / `c_end`, so migration happens **module by module** cleanly:

1. **Keep in C11 permanently (Stage-0 core):**
   - `source/driver/yasc_cheader.c`, `source/frontend/tccpp.c` + the minimal frontend C-emitter needed for Stage 0 (so `gcc`/`clang` always builds Stage 0 from source with zero binary bootstrap lock-in).
2. **Phase A — New & self-contained modules (`source/opt/`, `source/memory/`, `source/support/`):**
   - Enable `#pragma yasc` per file starting with clean optimization passes and containers (`vector.c`, `load_cse.c`, `sra.c`), immediately gaining `-Wlifetime`, `defer` cleanup, and slices (`[]IRQuadCompact`) checked by Stage 1.
3. **Phase B — `source/ir/` and `source/backend/`:**
   - Migrate IR construction, `codegen.c` (especially after splitting per [large_function_splitting.md](large_function_splitting.md)), and `arm-thumb-*.c` with `yasc_tagged` (`IROperand`, `MachineOperand`), methods (`ir.*`, `cfg.*`), and zero-cost interface abstractions.
4. **Phase C — `.ymi` Module Conversion & Removing `unity.mk` Scaffolding:**
   - Convert migrated subsystems from `#include "tcc.h"` to `.ymi` imports (`source/ir`, `source/opt`, `source/machine`, `source/backend`), eliminating monolithic header re-parsing and `--whole-archive` linkage hacks on device self-host builds.

---

## 5. Verification Gates During Migration

1. **Bootstrap equivalence:** `stage0(yasc_sources) → gcc → stage1` must produce a `stage1` compiler that compiles all YasC sources cleanly with `-Wlifetime` / strict ownership checks enabled (`stage1 → stage2`).
2. **Fixpoint check:** `stage2` and `stage3` (`armv8m-tcc` compiling itself on host/QEMU) must remain functional and pass `make test-selfhost` / `make test-selfhost-qemu`.
3. **Safety gate:** zero `-Wlifetime` suppressions outside explicitly audited FFI/arena boundaries (`#pragma tcc c_begin` for raw `tcc_realloc` pools where needed).
4. **Full regression suite:** `make cross -j16`, `make test-frontend test-asm test-linker`, and `make test-ir -j16`.
