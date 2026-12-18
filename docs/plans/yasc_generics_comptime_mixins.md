# Design Draft: Generics, Lightweight `comptime`, and Static Mixins in YasC

> **Status: DRAFT — Unapproved (Proposal for Review)**
>
> Companion to [yasc_oop_inheritance_and_devirtualization.md](yasc_oop_inheritance_and_devirtualization.md). Nothing in this document is committed or implemented yet; open design decisions are called out explicitly for review.

**Goal:** Give YasC zero-overhead compile-time generics (`Vec!(T)`, `RingBuf!(T, N)`), local `constexpr if` introspection, and static `mixin` composition — designed to fit TinyCC's one-pass `TokenString` frontend, `.ymi` modules, `-Wlifetime`, and tight ARMv8-M Flash/RAM budgets without requiring a Zig-style bytecode VM or C++ two-phase template parser.

---

## 1. Motivation & Design Constraints

1. **Where `_Generic` is enough vs where it breaks down:**
   - Standard C11 `_Generic` works well when the set of types is fixed and closed (e.g. `strtol` const-preservation in `docs/yasc/modules.md`, math wrappers) and all branches call pre-existing functions (`0` extra `.text` when routing to a common `void *` helper).
   - `_Generic` **cannot** parameterize struct layouts (`struct Vec!(T)`), cannot scale to user-defined types in other modules (a header cannot enumerate `struct Dog` ahead of time), and cannot synthesize type-checked element `deinit()` / `owned` transfers.
2. **Code size (`.text` on ARMv8-M Cortex-M33):**
   - Naive monomorphization (C++/Rust/Zig default) duplicates function bodies for every `T`. On 128–512 KB Flash targets, instantiating 10 container types can bloat `.text` quickly.
   - Therefore, YasC generics should explicitly encourage and optimize the **type-erased core + thin generic wrapper** pattern (`struct Vec!(type T) : VecRaw` using single inheritance from `yasc_oop`), where algorithmic code lives **once** in `.text` and `static inline` typed methods provide full type checking, `sizeof(T)` / `_Alignof(T)`, and `-Wlifetime` enforcement.
3. **Compiler budget (TinyCC):**
   - TinyCC already captures and replays `TokenString` streams in two places:
     - struct method bodies (`source/frontend/gen/decl/method.c`, `docs/yasc/methods.md`),
     - module interfaces `.ymi` and file-scope `constexpr if` (`docs/yasc/modules.md`).
   - Leveraging `TokenString` substitution + lazy instantiation avoids building a separate generic AST representation or a general-purpose `comptime` VM.
4. **Synergy with `yasc_oop`:**
   - Single inheritance (`struct Derived : Base`) keeps object layout simple (one `__vptr` at offset `0`, zero MI thunks), while **static mixins** fill the need for multi-trait code reuse (`Comparable`, `IntrusiveNode`) with **0 B vtable, 0 B `__vptr`, and 0 indirect calls**.
   - Generic types and `interface`s compose cleanly (`interface IIterator!(type T)`, `struct Pool!(type T, constexpr size_t N)`).

---

## 2. Prior Art Comparison & Trade-Offs

| Approach | How it works | `.text` cost | Compiler complexity | Fit for TinyCC + YasC |
|---|---|---|---|---|
| **C `_Generic` + macros** | Preprocessor / fixed type-list dispatch | O(1) with `void *` core; O(N) with macro generators | Minimal | Good for small closed dispatch; bad errors & unusable with `.ymi` for user containers |
| **C++ `template` + CRTP** | Two-phase AST parsing, name lookup, SFINAE, specialization | O(N×M) unless manually factored into `Base` or ICF-merged | Very high (`<...>` ambiguity, dependent names) | Too heavy for TinyCC's 1-pass parser |
| **Rust `<T: Trait>`** | Upfront trait-checked generics + monomorphization | O(N×M) unless manually routed to `_raw` | High (trait solver) | Upfront checking is nice, but full trait system duplicates `interface` design |
| **Zig `comptime`** | Full compile-time interpreter executing functions that return `type` | O(N×M) unless factored around `anyopaque` | Very high (needs `comptime` interpreter/VM) | Overkill for TinyCC; *subset* (`constexpr if` + type traits) gives ~80% of value |
| **C3 / Go shapes** | Parameterized modules/types (token/type substitution) + shared shapes | Low/medium (controllable) | Low/medium | **Best match**: matches YasC's `.ymi` token stream and `method.c` replay |

---

## 3. Proposed Feature Set (4 Orthogonal Building Blocks)

### 3.1. Local `constexpr if` & Type Introspection (Lightweight `comptime`)

YasC already implements **file-scope** `constexpr if` and single-expression `constexpr` functions (`docs/yasc/modules.md:762-855`). Extending `constexpr if` inside function/method bodies and `struct` definitions covers the primary embedded `comptime` use cases without a full VM:

```c
struct Vec!(type T) : VecRaw {
  destructor deinit(struct Vec!(T) *self) {
    constexpr if (__yasc_has_deinit(T)) {
      for (size_t i = 0; i < self->len; i++) {
        T *p = (T *)self->get_raw(i, sizeof(T));
        p->deinit();
      }
    }
    self->clear_raw();   /* frees buffer once in VecRaw */
  }
};
```

**Candidate compile-time intrinsics (evaluated during parsing/typecheck):**
- Layout & properties (already C or trivial in `CType`): `sizeof(T)`, `_Alignof(T)`, `__yasc_is_pointer(T)`, `__yasc_is_owned(T)`, `__yasc_same_type(A, B)`.
- OOP / method introspection: `__yasc_has_method(T, name)`, `__yasc_has_deinit(T)`, `__yasc_is_abstract(T)`.
- **Semantics of untaken branch:** inside a generic instantiation or regular function, the untaken `constexpr if` arm is **token-skipped** (like `#if 0`, balancing `{}`/`()`/`[]`) rather than typechecked. That allows writing `p->deinit()` when `T = struct Dog` without failing to typecheck when `T = int`.
- **In `struct` bodies:** `constexpr if (N > 0) { T buf[N]; }` lets fixed-capacity / zero-size variants omit zero-length fields cleanly.

### 3.2. Parameterized Structs, Functions, and Interfaces (`TokenString` Templates)

**Allowed template parameters (kept intentionally small):**
- `type T` — any complete C/YasC type (or incomplete pointer target `T *`),
- `constexpr <int_or_enum_type> N` — compile-time integer/bool/enum constant (e.g. `constexpr size_t N`).

*(Non-goal for v1: template template parameters, variadic parameter packs, partial specialization, SFINAE.)*

**Example — zero-bloat container + fixed ring buffer:**

```c
/* 1. Type-erased core compiled ONCE into .text */
struct VecRaw {
  void *?owned data;
  size_t len, cap;

  !void push_raw(inout struct VecRaw *self, const void *elem, size_t elem_sz, size_t align);
  void *?view get_raw(const struct VecRaw *self, size_t idx, size_t elem_sz);
  void clear_raw(inout struct VecRaw *self);
};

/* 2. Generic typed shell: methods are static inline (0 extra non-inline .text) */
struct Vec!(type T) : VecRaw {
  static inline !void push(inout struct Vec!(T) *self, T elem) {
    return self->push_raw(&elem, sizeof(T), _Alignof(T));
  }

  static inline T *?view get(const struct Vec!(T) *self, size_t idx) {
    return (T *?view)self->get_raw(idx, sizeof(T));
  }
};

/* 3. Fixed-capacity value container parameterized by type + integer */
struct RingBuf!(type T, constexpr size_t N) {
  T items[N];
  size_t head, tail, count;
  /* ... */
};
```

**Example — generic `interface` + allocator pool bridging `yasc_oop`:**

```c
interface IIterator!(type T) {
  virtual ?T next(inout self) = 0;
};

struct Pool!(type T, constexpr size_t N) {
  unsigned char storage[N][sizeof(T)] __attribute__((aligned(_Alignof(T))));
  uint32_t used_mask;

  T *?owned alloc_slot(inout self);
  void free_slot(inout self, drop T *?owned p);
};
```

**How instantiation works in TinyCC:**
1. **Capture:** Parsing `struct Vec!(type T)` captures the parameter list `(type T)` and the raw `TokenString` of the declaration/body (reusing `TokenString` capture from `method.c` / `module.c`), registering `Vec` as a generic template symbol.
2. **Lookup & Cache:** On `struct Vec!(struct Dog)`, canonicalize the argument key `(Vec, struct Dog)` to a deterministic internal tag (e.g. `Vec__Dog` / `RingBuf__int__16`, hashing long composite types). If already instantiated in this TU, reuse the existing `Sym *`.
3. **Replay:** Push a synthetic macro/token stream binding `T` → `struct Dog` (as a local typedef-like token/alias) and `N` → constant token, then invoke normal `struct_decl` / function parsing.
4. **Recursive / self-referential types:**
   - A struct template referencing a **pointer** to itself (`struct Node!(type T) { T val; struct Node!(T) *?owned next; };`) must pre-register an incomplete `Sym` for `Node__T` *before* replaying its member fields so `struct Node!(T) *` resolves as a forward struct tag.
   - Recursive **by-value** instantiation (`struct Bad!(type T) { struct Bad!(T *) x; };`) must hit a configurable instantiation depth cap (e.g. `64`) and error cleanly.

### 3.3. Static `mixin` (`use Mixin!(Self) ...;`) — Composition Without OOP Overhead

Because `yasc_oop` restricts structs to **single inheritance** (`struct D : B`) to avoid multi-`__vptr` bloat and `this`-adjustment thunks, **mixins** provide multi-behavior reuse at **zero runtime cost**:

```c
constraint Comparable!(type Self) {
  int eq(const Self *self, const Self *o);
  int lt(const Self *self, const Self *o);
};

mixin Comparable!(type Self : Comparable) {
  int ne(const Self *self, const Self *o) { return !self->eq(o); }
  int gt(const Self *self, const Self *o) { return o->lt(self); }
  int le(const Self *self, const Self *o) { return !o->lt(self); }
  int ge(const Self *self, const Self *o) { return !self->lt(o); }
};

mixin IntrusiveNode!(type Self) {
  Self *?view next;
  Self *?view prev;

  void unlink(inout Self *self) { /* ... */ }
};

struct Task : BaseTask {
  int id;
  int priority;

  int eq(const struct Task *self, const struct Task *o) { return self->id == o->id; }
  int lt(const struct Task *self, const struct Task *o) { return self->priority < o->priority; }

  /* Explicit import of injected methods (0 B layout change): */
  use Comparable!(struct Task) (ne, gt, le, ge);

  /* Explicit import of injected fields AND methods (layout impact visible here): */
  use IntrusiveNode!(struct Task) { next, prev; } (unlink);
};
```

**Mixin semantic rules:**
- **No `__vptr`, no vtable:** `mixin` cannot declare `virtual` methods (unless targeting an `interface` implemented by the host struct), adds zero hidden pointers, and emits plain `TAG__NAME` methods.
- **Explicit pull-in contract:** `mixin` may provide both fields and methods, and the `use` site **must explicitly name** what is pulled in (at minimum every injected field — or an explicit `{ field1, field2; } (method1, ...)` list — verified by the compiler against the mixin definition). Readers of `struct Task` can always see every field affecting `sizeof(struct Task)` without opening the mixin definition.
- **Explicit collision errors:** If a mixin injects a field or method name that already exists in the host `struct` (or another `use`d mixin), or if the `use` clause omits/mismatches an injected field, emit a compile-time error rather than silently shadowing or hiding layout growth.
- **Deduplication & Export:** Mixin-generated methods (`TAG__NAME`) live on the concrete host `struct` (`Task__ne`, `Task__unlink`) and follow normal `struct` method export/linkage rules in `.ymi`. When `use`d inside a generic `struct`, instantiated mixin methods inherit the generic's `STB_WEAK`/COMDAT deduplication across ELF and YAFF.
- **Implementation simplicity:** Inside `struct_decl`, `use Mixin!(Args...)` replays the mixin's `TokenString` inline into the current struct's member loop (`yasc_method_member` already handles fields and methods uniformly) and checks the declared pull-in list against injected symbols.

---

## 4. Open Design Decisions (For Review)

### Decision 1: Unambiguous Concrete Instantiation Syntax — **Selected: Option A (`!(...)`, D-style)**

In C, bare `<...>` in expressions conflicts with relational `<` / `>` (`foo<int>(x)` vs `(foo < int) > x`) and with `>>` shift tokens on nested generics (`Vec<Vec<int>>`). **Selected: Option A (`!(...)`, D-style)** — 100% unambiguous and safe in C's one-pass grammar (`ident ! (` never occurs in valid C, `(...)` balances naturally in macros/preprocessor, and nested `Vec!(Vec!(int))` needs no `>>` token splitting).

| Option | Type position | Call position | Nested example | Status |
|---|---|---|---|---|
| **A. `!(...)` (D-style)** | `Vec!(int)` | `sort!(int)(arr)` | `Vec!(Vec!(int))` | **Selected** |
| **B. `::<...>` (Rust turbofish)** | `Vec::<int>` | `sort::<int>(arr)` | `Vec::<Vec::<int>>` | Rejected (requires `>>` splitting) |
| **C. `#[...]` (bracketed)** | `Vec#[int]` | `sort#[int](arr)` | `Vec#[Vec#[int]]` | Rejected (unconventional `#` in exprs) |
| **D. Hybrid (`<...>` in types, `::<...>` in exprs)** | `Vec<int>` | `sort::<int>(arr)` | `Vec<Vec<int>>` | Rejected (two notations + `>>` splitting) |

### Decision 2: `-Wlifetime` Interaction with Generic Containers

- **Passing `owned` values into `Vec!(T)`:**
  - When `T` is `char *owned` or `struct Dog` (containing `owned` members), `Vec!(T).push(elem)` must treat `elem` as moved into the container (`T elem` by value or `drop T *owned`), and `Vec!(T).deinit()` must discharge those members (`constexpr if (__yasc_has_deinit(T)) ...`).
  - **Open subtlety with `VecRaw` (`void *` erasure):** `static inline void push(inout struct Vec!(T) *self, T elem)` passing `&elem` to `VecRaw__push_raw(self, &elem, ...)` would normally trigger `-Wlifetime` ("`elem` not freed before `push` returns" when `elem` is `owned`!).
  - Resolution: either `VecRaw.push_raw` takes a `drop` / ownership-transfer contract on its `void *` slot (e.g. `out`/`consume` semantics on `const void *` buffer copy), or `Vec!(T)` uses a narrow `unsafe_move_out(&elem)` / intrinsic inside the container implementation so user call sites remain 100% checked without false positives.

### Decision 3: Cross-Module Instantiation (`.ymi`), Deduplication, and C Export (`c_api`-style)

- **Exporting templates in `.ymi`:**
  - Because `.ymi` is already a token stream (`docs/yasc/modules.md`), `export struct Vec!(type T) { ... };` and `export mixin Comparable!(type Self) { ... };` export their raw `TokenString` into the `.ymi` directly (identical to `export inline` functions today).
- **Duplicate non-inline symbols across TUs (ELF + YAFF deduplication):**
  - If `Vec!(int)` has non-`inline` methods instantiated independently in `a.o` and `b.o`, linking `a.o + b.o` would collide on `Vec__int__foo` without deduplication.
  - **Direction chosen:** emit instantiated non-`inline` generic methods/vtables in COMDAT / weak sections (`STB_WEAK` / `SHF_GROUP`) and extend YAFF linking (`source/obj/tccyaff.c` already carries per-symbol `weak` bits and `tccelf_load.c` already parses `SHF_GROUP`/`.gnu.linkonce`) so duplicate instantiations deduplicate across `.o` and `.yaff` units at link time.
  - Keeping generic wrappers `static inline` over a non-generic `VecRaw` core remains the primary `.text`-saving idiom for embedded Flash.
- **Mandatory C Interoperability Mechanism (`c_api`-style annotation + `export typedef`):**
  - Uninstantiated templates cannot be expressed as plain C declarations, so the template definition stays `#ifdef __YASC__`-only.
  - **Direction chosen (forced explicit C export, mirroring `docs/yasc/c_api.md`):**
    1. **Explicit C instantiation & export:** a module exports a concrete specialization for C callers either via `export typedef struct Vec!(int) IntVec;` or via a `c_api` annotation directly on an exported instantiation/declaration (e.g. `export @(c_api(IntVec)) struct Vec!(int);` or `export void take_vec(struct Vec!(int) *@(c_api(struct IntVec *)) v);`, matching `docs/yasc/c_api.md`!).
    2. **What `-fmodule-header=` / `-yasc-c-header` emits:** materializes a plain C `struct IntVec { ... };` + C prototypes (`IntVec__push(...)`, `IntVec__deinit(...)`) + `__yl_c_api(...)` attributes in the generated `.h`, and emits non-inline exported symbols for `IntVec__*` in the module's object file so plain C (`gcc` / `tcc -ccompat`) links directly without seeing generics.
    3. **Safety check:** if an `export`ed public function in a module with `-fmodule-header=` exposes an unannotated generic specialization, emit a compile-time error pointing to `export typedef` / `c_api(...)` so C interoperability is never silently broken.

### Decision 4: Mandatory Constraints (`type T : Bound`) — No Unguarded Duck-Typing

- **Why raw `_Static_assert` everywhere is not enough:** scattering `_Static_assert(__yasc_has_method(...))` across every generic function and mixin is noisy, duplicates contract checks, and only validates method *names* rather than full signatures.
- **Why not full C++20 `concepts`:** C++20 concepts exist for (1) early structural/signature checking, and (2) overload resolution / subsumption (`partial ordering` among competing overloads). Because YasC has **no function overloading**, YasC needs only (1), not (2).
- **Direction chosen — declarative `type T : Bound` syntax (reusing `: Base` from `yasc_oop`) with zero unguarded duck-typing:**
  ```c
  constraint Eq!(type Self) {
    int eq(const Self *self, const Self *o);
  };

  constraint Ord!(type Self) : Eq {        /* constraint inheritance */
    int lt(const Self *self, const Self *o);
  };

  constraint Hashable!(type Self) {
    uint32_t hash(const Self *self);
  };

  /* Multi-method static interface contract (Self = constrained type, Elem = extra param) */
  constraint IDataContainer!(type Self, type Elem : Any) {
    !void push(inout Self *self, Elem val);
    ?Elem pop(inout Self *self);
    size_t len(const Self *self);
    int compare(const Self *self, const Self *other);
    void clear(inout Self *self);
  };

  /* 1. Single constraint, OOP interface (bound statically), or base struct: */
  void sort!(type T : Ord)([]T items) { ... }
  void log_all!(type W : IWriter)(W *w) { ... }
  void feed!(type A : struct Animal)(A *a) { ... }

  /* 2. Parameterized multi-method constraint (Self bound to C, Elem passed explicitly): */
  !void move_filtered!(type Elem : Ord, type C : IDataContainer!(Elem))
      (inout C *dst, inout C *src, const Elem *min_val) {
    while (src->len() > 0) {
      ?Elem item = src->pop();
      if (item && !item.lt(min_val))
        try dst->push(move(item));
    }
  }

  /* 3. Multiple bounds on one parameter + multiple constrained parameters: */
  struct HashMap!(type K : Eq + Hashable, type V : Any) : HashMapRaw {
    /* K guarantees eq() and hash(); V only guarantees complete type (Any) */
    ...
  };

  void dump_sorted!(type T : Ord + IWriter)([]T items) { ... }
  void log_sorted!(type T : Ord, type W : IWriter)([]T items, W *out) { ... }
  ```
  - **Zero runtime cost:** `constraint` emits no `__vptr`, no vtable, and no code; it is purely a compile-time signature/trait checklist checked *before* replaying the generic body.
  - **Reuses `yasc_oop` concepts:** `type T : IWriter` checks the exact same method signatures as `interface IWriter` (`yasc_oop`), but binds **statically** (no fat-pointer wrapper). Multiple bounds compose as a simple conjunction (`type T : Ord + Hashable`), with no overload subsumption needed.
  - **Can we require constraints on *every* generic `type` parameter?**
    Yes — starting from scratch, YasC can **ban unguarded duck-typing completely** using built-in structural constraints (`Any` = complete type; `Pod` = no `owned`/no `deinit`, e.g. for DMA/raw `RingBuf`; `Deinit` = has `deinit` or trivial drop):
    - **Mode A (explicit bound everywhere):** every `type T` must write `: Bound` (e.g. `struct Vec!(type T : Any)`, `struct RingBuf!(type T : Pod, constexpr size_t N)`). Zero unconstrained `type T` exists in the language.
    - **Mode B (implicit `: Any`, strict body check):** bare `type T` is shorthand for `type T : Any` (allows only `sizeof(T)`, `_Alignof(T)`, `T *`, `T[N]`, value move, and `constexpr if` traits); calling any method or reading any field on `T` without an explicit `: Constraint` / `: Interface` / `: Base` is rejected at template definition/check time.
  - **Clear diagnostics:** `sort!(struct Foo)(arr)` fails immediately at the call/type site (`'struct Foo' does not satisfy 'Ord': missing method 'lt(const struct Foo *, const struct Foo *)'`), keeping `_Static_assert` only for rare numeric/layout predicates (`sizeof(T) <= 64`, `N > 0 && (N & (N - 1)) == 0`).

---

## 5. Proposed Phased Roadmap (Post-`yasc_oop`)

| Phase | Scope | Dependencies | Verification |
|---|---|---|---|
| **G1: Local `constexpr if` + Type Traits** | `constexpr if` inside functions/methods and `struct` bodies; `__yasc_has_method`, `__yasc_has_deinit`, `__yasc_is_owned`, `__yasc_same_type` | Standalone (extends `docs/yasc/modules.md`) | Frontend diagnostic tests + `-O0`/`-O2` golden IR confirming dead arms emit zero code |
| **G2: Static `mixin` (`use Mixin!(Self) ...;`)** | Token-captured `mixin` (fields + methods); explicit `use` pull-in list, collision checks, COMDAT/export support | `yasc_methods` (`method.c`) | `Comparable` & `IntrusiveNode` tests in `tests/ir_tests/`, `sizeof` & mismatch diagnostics, `.ymi` export/import |
| **G3: Parameterized `struct` / `fn` / `interface` + `constraint`** | `!(...)` D-style parsing, `TokenString` template capture, canonical key cache, `constraint` & `type T : Bound` signature checking, replay with `type`/`constexpr` substitution, self-referential pointer pre-registration, `STB_WEAK`/COMDAT emission | G1 + `yasc_oop` Phases 1–2 | `Vec!(T) : VecRaw` (measuring identical `.text` vs raw `VecRaw`), `RingBuf!(T, N)`, generic `IIterator!(T)`, `sort!(T : Ord)`, `-Wlifetime` on `Vec!(char *owned)` |
| **G4: Module `.ymi`, YAFF Dedup & C Interop** | Exporting templates in `.ymi`, YAFF/ELF COMDAT/`STB_WEAK` deduplication (`tccyaff.c`/`tccelf`), `c_api` / `export typedef` materialization + enforcement for `-fmodule-header=` | G3 + `module.c` / `tccyaff.c` / `unused.c` | Multi-module YAFF/ELF link tests (deduplicated instantiations), `-fmodule-header=` plain-C compilation tests + missing-`c_api`/`typedef` error check |

---

## 6. Open Questions Checklist for Review

1. ~~**Unambiguous instantiation syntax:**~~ **Resolved:** Option A (`!(...)`, D-style).
2. **Explicit mixin pull-in syntax:** finalize the exact annotation at `use` sites for fields + methods (e.g., `use Mixin!(Self) { f1, f2; } (m1, m2);` vs `use fields { f1, f2 } from Mixin!(Self);`).
3. **YAFF deduplication scope:** decide whether COMDAT/`STB_WEAK` deduplication happens at static ELF→YAFF link time (`tccelf_load.c` + `tccelf_sym.c`) or also across dynamically linked `.yaff` shared libraries (`tccyaff.c`).
4. **C interop boundary (`c_api` + `export typedef`):** finalize exact `c_api` annotation form on exported generic specializations (`export @(c_api(IntVec)) struct Vec!(int);` alongside `export typedef struct Vec!(int) IntVec;`) and whether `inline` methods on an exported specialization automatically emit non-inline C symbols.
5. **Mandatory constraint policy (Mode A vs Mode B):** decide whether every `type T` must explicitly write `: Any` / `: Pod` / `: Custom` (Mode A), or bare `type T` defaults to `: Any` while still forbidding all unguarded method/field access on `T` (Mode B). Also confirm built-in structural constraints (`Any`, `Pod`, `Deinit`) and whether `constraint` bodies may require fields in addition to methods.
