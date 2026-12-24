# Design: Basic OOP, Single Inheritance, and Devirtualization in YasC

**Goal:** Extend YasC structs and methods ([docs/yasc/methods.md](../yasc/methods.md)) with minimal, Zig/`oop.zig`-inspired OOP — single inheritance, virtual interfaces/methods, and overrides — designed specifically so **static and profile-free devirtualization** falls out naturally in TinyCC's existing frontend and IR/SSA optimizer without C++ complexity (no overloading, no name mangling, no multiple/virtual base classes, no RTTI/exceptions, no hidden `this`).

---

## 1. Design Heritage & Lessons from `libs/oop` (`oop.zig`) and `yasc`

Existing pieces already in the workspace:
- **YasC methods** (`source/frontend/gen/decl/method.c`, `docs/yasc/methods.md`): structs (`YASC_HAS_METHODS` in `Sym.ymod`) already support member functions written in the struct body with explicit `self`, lowered to plain C functions `TAG__NAME` and called via `obj.m(...)` / `p->m(...)` / `TAG.m(...)`.
- **`libs/oop` (`libs/oop/src/interface.zig`, `libs/oop/Readme.md`)**: demonstrates the exact OOP subset used across YasOS (`IAnimal` → `Animal` → `Dog` / `Cat`, `IFile`, `IDirectory`, `IFileSystem`):
  1. Single-chain inheritance where the base struct is embedded as the first field (`base` at offset `0`).
  2. Explicit interface definitions with pure-virtual slots (`= 0`) verified at compile time (every concrete class must satisfy every slot).
  3. Concrete structs overriding base/interface methods with field inheritance and `base` access.
  4. Unified destruction hook (`delete`) + non-intrusive fat-pointer handles (`{ __vtable, __ptr }`) or intrusive vptr handles.

### Why naive C/Zig manual vtables fail to devirtualize cleanly
In plain C (`p->vt->speak(p)`), the optimizer must prove across memory/alias analysis that:
1. `p->vt` was never overwritten between construction and call (hard when `p` is passed by pointer or escaped), and
2. `vt->speak` points into immutable constant data (`const VTable` in `.rodata`), and
3. An indirect `FUNCCALLVAL`/`FUNCCALLVOID` reading a known constant `SYMREF` simplifies back to a direct `SYMREF` call.

By baking **single inheritance + immutable `__vptr` / fat-pointer semantics** into YasC types and adding **target-independent indirect-call folding** in `source/opt/`, devirtualization becomes predictable and automatic.

---

## 2. Language Syntax & Semantics (C-Compatible, Explicit `self`)

### 2.1. Data & Method Inheritance (`struct Derived : Base`)

```c
struct Animal
{
  const char *name;
  int age;

  virtual void speak(const struct Animal *self) = 0;
  virtual void describe(const struct Animal *self)
  {
    printf("%s (%d)\n", self->name, self->age);
  }
  /* Teardown of owned members only (see §2.3 for destructor chaining & heap free) */
  virtual destructor deinit(struct Animal *self)
  {
    free(self->name);
  }
};

struct Dog : Animal
{
  const char *breed;

  override void speak(const struct Dog *self)
  {
    printf("%s: Woof!\n", self->name);   /* promoted from base at offset 0 */
  }

  override void describe(const struct Dog *self)
  {
    Animal.describe(&self->base);        /* explicit static super call */
    printf("breed=%s\n", self->breed);
  }
};
```

Key semantic rules:
1. **Single inheritance only:** `struct Derived : Base { ... };` embeds an implicit member `struct Base base;` at **byte offset `0`** (directly after or sharing `Base`'s `__vptr` slot if polymorphic — see §3).
2. **Zero-cost field & non-virtual method promotion:**
   - Walking the base chain in `find_field()` (`source/frontend/gen/decl/struct.c:32`) already supports recursive lookup through anonymous structs (`s->v >= SYM_FIRST_ANOM | SYM_FIELD`); extending the same mechanism to `Sym.base_tag` (or inserting `base` as the first field) resolves `dog.name` and `p->name` natively.
   - `yasc_method_find(tag, name)` (`method.c:521`) walks `tag -> base_tag` when `tag` has no local method `name`, adjusting the `self` pointer (`&obj.base` / upcast at offset `0`) cleanly.
3. **Explicit `self` & qualification compatibility (`-Wlifetime`):**
   - Overriding method `Derived.m` keeps explicit `self` (`struct Derived *self`, or matching `const`/`owned`/`drop`), eliminating C++'s hidden `this` and preserving all existing YasC ownership diagnostics (`owned`, `view`, `?`, `borrows(...)`, `drop`).
   - Ownership contract rule (Liskov-safe): an override cannot *weaken* nullability on return (`?` when base returns non-null) or *require* stronger ownership on `self` than the base contract (e.g., overriding a `view` method with `drop owned` is rejected at compile time).
4. **No overloading (1:1 name-to-slot mapping, matching `oop.zig`):**
   - Just like `docs/yasc/methods.md` and `oop.zig` (`Virtual call type mismatch`), method names are unique per struct and are never overloaded by parameter types, keeping plain `TAG__NAME` C linkage without name mangling.
   - A derived struct's non-`override` method with the same name as a base method is an error (must explicitly mark `override` when replacing a `virtual` slot, and hiding a non-virtual method or mismatching an overridden signature is rejected at compile time).

### 2.2. Pure Virtual Interfaces (`interface` / `= 0`) and `final` / `sealed`

- **`interface` shorthand** (or `struct` with only `virtual ... = 0` methods and no data fields):
  - Enables **non-intrusive fat-pointer views** (matching `ConstructInterface` in `libs/oop/src/interface.zig:487`), e.g. passing a plain C struct `&vec` that implements `interface IWriter` via `{ const struct IWriter__vt *__vptr; void *__ptr; }` without adding a hidden pointer field to `struct vec`.
- **Abstract vs concrete checks:**
  - A struct with any unimplemented `= 0` slot cannot be instantiated by value (`struct Animal a;`), cannot appear in compound literals / `new`, and generates no vtable instance — only derived concrete structs that implement all inherited `= 0` slots emit a `static const` vtable.
- **`final` (on structs or methods):**
  - `final struct Dog : Animal { ... };` or `override final void speak(...)` guarantees no further subclass can override that method. Any call through `struct Dog *` (or `Base *` for a `final` base method) devirtualizes in the frontend with zero optimization required.

### 2.3. Destructor Chains, Heap Deallocation, and `-Wlifetime` Interaction

Treating a destructor as a plain `virtual void destroy(drop struct Animal *owned self)` creates three problems:
1. **Unreadable & non-stack-safe signature:** `drop ... *owned self` consumes the object pointer itself, so it cannot be called on stack/embedded objects (`defer d.deinit();`) and prevents a derived class from passing `&self->base` as `*owned` (embedded `base` is not a separate heap allocation).
2. **Broken/optional base chaining:** a plain `override` does not force `Dog` to clean up `Animal`'s resources, nor does it guarantee `Derived -> Base` order before `free(self)`. Also, current `-Wlifetime` rejects `drop struct T *self` if `T` itself has no `owned` fields (`'struct T' owns nothing`, `test_yasc_ownership.py:184`), which fails for an abstract `Base` whose subclasses add `owned` fields.
3. **`-Wlifetime` sub-member tracking gap (verified on `./armv8m-tcc`):** in `source/ir/lifetime.c`, passing `&self->base` to a `drop struct Base *` helper currently marks the **entire** enclosing `self` (`struct Dog`) as freed/moved. As a result, both `free(self->breed); Animal__deinit(&self->base);` (`'self->breed' is moved when 'self' is handed to 'Animal__deinit'`) and the reverse order (`'self->breed' is used after it was freed`) are rejected today.

**Design resolution (separating field teardown from `free`, plus explicit chaining):**
- **Teardown (`deinit`) vs memory release (`free` / `delete`):**
  - Field teardown uses `drop struct T *self` semantics (does **not** free `self`), which already composes cleanly with heap objects in `-Wlifetime`: `d->deinit(); free(d);` (or `defer free(d); ... defer d->deinit();` in LIFO order) passes cleanly because `deinit` discharges `owned` members while leaving `d` as an owned block for `free`.
  - When all subclasses share the allocator (`malloc`/`free`), a single non-virtual helper `Animal.delete(drop struct Animal *owned self) { self->deinit(); free(self); }` suffices (`&d->base == d` at offset `0`). When subclasses may use per-class allocators/pools (matching `oop.zig`), each concrete class synthesizes `TAG__delete` which runs the `Derived -> Base` teardown chain first and frees the block last.
- **Two candidate syntax/checking options for chaining:**
  1. **Explicit `destructor` marker (preferred for readability):** `virtual destructor deinit(struct Animal *self)` / `override destructor deinit(struct Dog *self)` gives `self` `drop struct T *self` semantics without making the user write `drop`, allows empty `Base` without `owned` fields, requires `override destructor` (or synthesizes one) whenever a derived class adds `owned` fields, and lets the compiler append `Base__deinit(&self->base)` automatically on every exit path *after* checking `Derived`'s own fields in `-Wlifetime`.
  2. **Explicit `chain` attribute/keyword (`chain virtual`):** keeps base invocation explicit (`Animal.deinit(&self->base);`), enforces via CFG analysis that every return path calls `Base.deinit(&self->base)` after cleaning `Derived`'s own fields, and updates `lifetime.c` so `drop struct Base *` on `&self->base` only discharges `self->base`'s members rather than all of `self`.

### 2.4. Standardized Construction & Heap Allocation (`constructor` + `new` / `delete`) — *Under Consideration*

In `oop.zig`, factory methods can have arbitrary names (`make`, `create`, `alloc`, `init`), making it unclear at call sites whether an object lives on the stack or heap and allowing callers to bypass initialization via raw C compound literals.

**Proposed YasC convention:**
1. **Single in-place `constructor` per class (no separate heap factory):**
   - A struct declares `constructor init(out struct Dog *self, ...)` (returning `void` or `!void` on fallible construction), chaining `Animal.init(&self->base, ...)` via `out` semantics so `-Wlifetime` verifies that `base` and every field are initialized before return.
   - If a struct defines a `constructor`, external code cannot bypass it with uninitialized declarations (`struct Dog d;`) or raw compound literals (`(struct Dog){...}`): construction must go through `Dog.init(...)` or `new Dog(...)`.
2. **Stack vs heap clarity at call sites (`TAG.init` vs `new`):**
   - **Stack / embedded:** `struct Dog d = Dog.init("Rex", 3, "Husky");` (or `out` form) constructs in place with zero heap allocation.
   - **Heap (`new` operator):** `struct Dog *?owned p = new Dog("Rex", 3, "Husky");` (or `new(allocator) Dog(...)` for custom pools/arenas):
     1. Allocates `sizeof(struct Dog)` (default `malloc`, or the supplied allocator).
     2. Returns `nullptr` on allocation failure (or propagates the `!` error).
     3. Sets `__vptr = &Dog__vt` and invokes `Dog__init(ptr, ...)` directly in the allocated storage (no stack copy).
     4. If a fallible `!void` constructor fails, `new` frees `ptr` automatically (mirroring `errdefer`) and returns the error.
     5. Returns `*?owned` (or `!*owned`), handing lifetime enforcement directly to `-Wlifetime` (`defer delete p;` or `defer { p->deinit(); free(p); }`).
3. **Symmetrical `delete`:**
   - `delete p;` (or `p->delete()`) pairs with `new`: runs the `deinit` destructor chain (`Derived -> Base`) and releases the underlying block via the matching allocator (`free` or per-class/pool hook).

---

## 3. Binary Layout, VTables, and Code Generation in `tinycc`

### 3.1. Object & VTable Layout (Single Pointer, C-Inspectable)

For any polymorphic `struct Base` (one declaring >= 1 `virtual` method, or inheriting from one):

1. **Synthesized VTable struct `Base__vtable`:**
   ```c
   struct Animal__vtable {
     void (*const speak)(const void *self);
     void (*const describe)(const void *self);
     void (*const deinit)(void *self);
   };
   ```
   - Slots are ordered deterministically: base slots first (prefix property), newly introduced virtual methods appended in declaration order.
   - Consequently, a `Dog__vtable *` is **layout-compatible** as a prefix of `Animal__vtable *` (identical slot offsets for `speak`, `describe`, `deinit`), requiring zero offset adjustments or multiple-inheritance thunks on upcast!
2. **Synthesized immutable VTable global per concrete type:**
   - Generated as `static const struct Dog__vtable Dog__vt = { .speak = Dog__speak, .describe = Dog__describe, .deinit = Dog__deinit };` (`VT_CONSTANT`).
   - **Placement under YasOS `-share-rodata` / `text_and_data_separation` (`source/frontend/gen/init/alloc.c:1036`):** without `-share-rodata` (fixed Flash XIP), `const` vtables land in `.rodata` (`0 B` RAM). With `-share-rodata` enabled (default for multi-process YAFF), `type_contains_pointer(type)` places `Dog__vt` in `.data` (per-process RELRO-like) so the YAFF loader can wrap cross-module function pointers in per-process `R9` (GOT base) thunks (`source/obj/tccyaff.c:698-705`). Offset-only `.rodata` vtables (`R_ARM_RODATA_OFF`-style against `.text` base) are only safe for module-private classes that cannot cross YAFF module boundaries without an `R9` switch.
   - Marked `SYM_STATIC` (or exported/comdat-like via module interface for `export struct Dog`, see §5) so unused concrete vtables are dropped by `--gc-sections` when `Dog` is never instantiated!
3. **`__vptr` at offset `0`:**
   - The root polymorphic `Base` gets a first member `const struct Base__vtable *const __vptr;` at offset `0`.
   - Derived classes reuse that single `__vptr` through `base` at offset `0` (one pointer overhead per polymorphic object regardless of hierarchy depth, unlike adding per-level fat-pointer wrappers inside every subclass).
4. **Automatic `__vptr` initialization:**
   - Whenever a concrete polymorphic object is constructed (`(struct Dog){ ... }`, local initializer `struct Dog d = { ... };`, or `Dog.init(...)`), the frontend emits `__vptr = &Dog__vt` as part of initialization.
   - For heap allocations (`new Dog(...)` / factory constructors), `new` sets `__vptr = &Dog__vt` in the allocated block before running `Dog__init`, so virtual calls or errors during construction never observe an uninitialized `__vptr`.
   - Casting `Derived *` → `Base *` is a verified compile-time no-op (`offset 0`), while `Base *` → `Derived *` (optional checked cast or unchecked static downcast) is explicit.

### 3.2. Dispatch Lowering

- **Static calls** (`TAG.method(...)`, value receiver `d.speak()`, `final` type/method, or non-virtual method):
  - Directly lowers to `Dog__speak(&d)` — **no vtable read, no indirect branch**.
- **Virtual calls** (`p->speak()` where `speak` is `virtual` and `p` is `Animal *` or non-final `Dog *`):
  - Emits `(p->__vptr->speak)(p)` (with explicit `self` passed as argument 0, preserving `view`/`owned`/`drop` lifetime checks on `p`!).
  - Importantly, the load chain `LOAD(__vptr)` → `LOAD(slot)` → `FUNCCALL*` is tagged or typed cleanly so the optimizer can see `__vptr` immutability.

---

## 4. Devirtualization Architecture (`source/frontend/` + `source/opt/`)

Because `tinycc` already lowers code to flat/SSA IR (`TCCIR_OP_LOAD`, `TCCIR_OP_FUNCCALLVAL`, `TCCIR_OP_FUNCCALLVOID`) and performs constant propagation, alias analysis, and SRA, **devirtualization can be achieved cleanly in 3 tiers**:

### Tier 1: Frontend Devirtualization (Always Active, Including `-O0`)
Handled in `yasc_method_postfix` (`source/frontend/gen/expr/unary.c:839` / `decl/method.c:579`):
1. **Non-pointer receiver (`obj.m()`):** an lvalue struct `obj` (unless dereferenced from a base pointer `*p`) or rvalue struct has exact concrete type `T` → emit direct call `T__m(&obj)`. *(Note: even `*p` has dynamic type unknown, so guard carefully: devirtualize value receivers ONLY for non-pointer variables/temporaries/members of concrete value type, NOT `(*ptr).m()`).*
2. **`final` type or `final` method:** emit direct call to the resolved override in `yasc_method_find(tag, name)`.
3. **Explicit namespace (`Animal.describe(&d->base)`):** already static in `yasc_method_static` (`method.c:614`).

### Tier 2: Intra-Procedural IR/SSA Devirtualization (`-O1` / `-O2`)
Today, even if `d.__vptr = &Dog__vt` is visible locally, `tinycc` does not convert an indirect call into a direct call because:
- `irop_is_immediate(op)` (`source/ir/tccir_operand.h:584`) excludes `IROP_TAG_SYMREF` (unlike `irop_is_sym()`), so `cprop.c:86` and `sccp` do not substitute a resolved function symbol into `FUNCCALLVAL`/`FUNCCALLVOID` `src1`.
- Neither `sl_forward.c` nor `load_cse.c` folds reads from immutable `const` `.rodata` global structs (e.g. `LOAD` from `SYMREF(Dog__vt) + slot_off` → `SYMREF(Dog__speak)`).

Adding two small, self-contained mechanisms unlocks full intra-procedural devirtualization:

1. **Const-global vtable slot folding (`sccp.c` / `sl_forward.c` / new `tcc_ir_opt_devirt`):**
   - When a `LOAD` reads an immutable (`VT_CONSTANT` / `.rodata`) static struct/array symbol `S` at constant byte offset `off` (either direct `SYMREF(S) + off` or resolved via `ssa_operand_symref_id` in `branch.c:886`), look up `S`'s static initializer word/symbol at `[off]` (using initializer metadata recorded on `Sym` or global section data) and fold the `LOAD` directly into `ASSIGN dest, SYMREF(callee)`.
2. **Forward `__vptr` from local construction / inlined constructors:**
   - With `const` `__vptr` semantics (marked immutable after initialization / via a vptr attribute bit or non-escaping local object tracking in `sra_objects` / `sl_forward.c` / `load_cse.c`), storing `&Dog__vt` to `obj.__vptr` forwards cleanly across intervening non-aliasing operations to `LOAD(obj.__vptr)`, exposing `SYMREF(Dog__vt)` to step (1).
3. **Indirect-to-direct `FUNCCALL` rewriting (`tcc_ir_opt_devirt` / `cprop.c` extension):**
   - Whenever `TCCIR_OP_FUNCCALLVAL` or `TCCIR_OP_FUNCCALLVOID` has `src1 = vreg` whose reaching single definition (or `ssa_operand_symref_id`) resolves to `IROP_TAG_SYMREF(fn_sym)` (`!is_lval`), rewrite `src1` of the `FUNCCALL*` directly to `IROP_TAG_SYMREF(fn_sym)`!
   - **Immediate cascade across existing passes:**
     - **Backend (`arm-thumb-call.c:3121`):** emits direct `BL callee` instead of loading into a scratch/register and `BLX rn`.
     - **IPA summaries (`tu_func_summary.c:422,665`, `pure_via_sret.c:161`):** the call is no longer `writes_unknown` (an opaque indirect call), unlocking pure/const classification, dead-store elimination, and LICM around the call.
     - **Small-body inlining / DCE:** post-devirtualization passes (or an IR-level / late inline hook) can fold trivial accessors/destructors cleanly, eliminating empty virtual destructors like `Dog__destroy`.

### Tier 3: Whole-TU Closed-Hierarchy & Speculative Devirtualization (`-O2` / IPA)
For heap/pointer-passed objects (`void test_animal(struct Animal *a) { a->speak(); }`):
1. **Closed-world / TU-unique override devirtualization:**
   - Track per-`Base`-and-slot during parsing (`source/frontend/gen/decl/method.c`):
     - Does `Base` escape outside the TU (`export struct`, or non-`static` concrete subclasses constructible externally)?
     - If closed in this TU and a virtual slot `(Base, slot)` has **exactly one** concrete implementation across all defined subclasses, rewrite `a->speak()` directly to `OnlyImpl__speak(a)` (with a debug knob `TCC_NO_DEVIRT=1`).
2. **Speculative Guarded Devirtualization (Polymorphic Inline Cache, `-O2` only):**
   - When a slot in a TU has 1–2 concrete subclasses (`Dog`, `Cat`), transform hot virtual call sites (or cold-miss branch) into:
     ```c
     if (__likely(a->__vptr == &Dog__vt))
       Dog__speak((struct Dog *)a);
     else
       (a->__vptr->speak)(a);
     ```
   - On ARMv8-M Thumb-2, `__vptr` check + `BEQ` + direct `BL` avoids indirect branch-target misprediction overhead and allows inlining `Dog__speak` when small (guarded behind stack-budget / code-size heuristic so `-Os` does not bloat).

---

## 5. Module System (`.ymi`), `-yasc-c-header`, and Unused-Static Pruning

1. **Module Export/Import (`source/frontend/gen/decl/module.c`):**
   - Extend the `export struct` interface serialization (`module.c:4499-4516`) to record:
     - base struct tag (`: Base`), `virtual` / `override` / `final` method markers (`__yasc_method` extensions), and canonical slot indices so importing modules compute the identical `TAG__vtable` layout and know whether a class hierarchy is open (`YASC_OPEN_HIERARCHY`).
   - Emit concrete `TAG__vt` with external linkage (`extern const ...`) in the defining module and `extern` declaration in importing `.ymi` pieces so cross-module dynamic dispatch works without duplicate symbols.
2. **C Header Generation (`-yasc-c-header`):**
   - Emit the C-compatible prefix struct layout (`struct Base base;` / `const struct Base__vtable *__vptr;` + C inline dispatchers matching `Base__m(struct Base *self, ...)` calling `self->__vptr->m(self, ...)`).
3. **Unused-Static / VTable Pruning (`source/frontend/gen/core/unused.c`):**
   - `yasc_method_name_of` (`method.c:544`) currently keeps every `static` method whose name appears after `.` or `->` in saved inline bodies. Extending it with receiver-type + vtable slot tracking ensures devirtualized/unused overrides are pruned when a class's vtable is never referenced.

---

## 6. Phased Implementation Roadmap & Verification Gates

| Phase | Scope | Deliverables & Tests |
|---|---|---|
| **Phase 1: Single Inheritance & Field/Method Promotion** | `struct Derived : Base` (non-virtual), `find_field` & `yasc_method_find` base walk, `Base.m(&d->base)` super calls, `-Wlifetime` on upcast `self` | Frontend tests (`test-frontend`), IR runtime tests (QEMU `-O0`/`-O1`/`-O2`), module `.ymi` export + `-yasc-c-header` tests |
| **Phase 2: `virtual` / `override` / `= 0` / `final` + VTable Emission** | VTable struct/global generation (`.rodata` / RELRO `.data` under `-share-rodata`), `__vptr` init on construction/compound literals, destructor chaining (`destructor`/`chain`) + `lifetime.c` `&self->base` fix, frontend Tier-1 devirtualization (value receivers & `final`) | Port `libs/oop/Readme.md` `IAnimal`/`Animal`/`Dog`/`Cat` benchmark to `tests/ir_tests/`, test stack `defer d.deinit()` and heap `malloc`/`deinit`/`free` under `-Wlifetime`, verify abstract instantiation errors and `--gc-sections` stripping |
| **Phase 3: IR/SSA Devirtualization (`tcc_ir_opt_devirt`)** | Const `.rodata` vtable lookup folding, `__vptr` store-to-load propagation, `FUNCCALL*` indirect → `SYMREF` direct call rewriting (`branch.c`/`cprop.c`/`sl_forward.c`) | Golden-IR & disassembly assertions verifying `BL Dog__speak` (no `BLX`) on local/inlined objects; fuzz stability sweep (`scripts/diff_olevels.py`) |
| **Phase 4: Fat-Pointer `interface` & Speculative/Unique Devirtualization** | Non-intrusive `interface` handles (mirroring `oop.zig` `{ __vptr, __ptr }`), TU-closed unique-target & `-O2` guarded devirtualization | YasOS-style driver/VFS `interface` tests, cycle/size measurement on ARMv8-M QEMU + `make test-selfhost` |

**Regression gates for every phase:**
- `python3 scripts/gen_unity.py --check && make cross -j16`
- `make test-frontend test-asm test-linker test-selfhost`
- `make test-ir -j16`
- Fuzz self-consistency at `-O0`/`-O1`/`-O2`: `python3 scripts/diff_olevels.py --seeds 0-5000 --require-qemu`
