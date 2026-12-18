# Design Draft: Large `!T` / `?T`, Range Loops, Enhanced `switch`/`match`, Owned Slices, and Lambdas in YasC

> **Status: DRAFT — Unapproved (Proposal for Review)**
>
> Companion to [yasc_oop_inheritance_and_devirtualization.md](yasc_oop_inheritance_and_devirtualization.md) and [yasc_generics_comptime_mixins.md](yasc_generics_comptime_mixins.md). Nothing here is implemented yet; open design choices are listed for review.

**Goal:** Close the remaining high-value ergonomics and safety gaps already called out in `docs/yasc/errors.md` and `docs/yasc/slices.md` — large `!T`/`?T` payloads, range-based `for` loops, payload-binding `switch`/`match`, `[]owned T` slices, and non-allocating lambdas/closures — while preserving YasC's zero-exception model, C ABI compatibility, `-Wlifetime`, and ARMv8-M efficiency.

---

## 1. Large `!T` Payloads (> 4 B), Typed Error Sets (`E!T`), and Value Optionals (`?T`)

### Current state (`source/frontend/gen/expr/yasc_errors.c`, `docs/yasc/errors.md:131-136`)
- `!T` is restricted by `yasc_errunion_wrap` (`yasc_errors.c:345-358`) to `void`, integers `<= 32 bit`, pointers, enums, and error sets, packed into a 64-bit `r0:r1` pair (`payload` in `r0`, `err` in `r1`).
- `?` only qualifies pointers (`T *?owned`) and handles (`int ?owned(close)`), not arbitrary values (`?int`, `?struct JobPod`).
- Error sets (`error FsError { ... }`) are not tracked on the `!T` node itself (`FsError!int`), blocking typed `catch` exhaustiveness.

### Proposed extensions

1. **Large `!T` payloads (`> 4 B`, e.g. `!struct Dog`, `!struct RingBuf!(T, N)`):**
   - **ABI:** When `sizeof(T) > 4` (or `T` is a struct/union > 32 bits, `64-bit` int, or slice `![]T`):
     - **Option A (hidden `sret` + `r0` error — preferred for ARMv8-M):** caller passes a hidden destination buffer pointer (`sret` slot) as arg 0 (just like standard AAPCS struct return!), callee writes the payload into `*sret` *only* on the success path and returns the `int` error code (`0` = ok) in `r0`.
     - **Advantage:** `sizeof(!struct Big)` does not bloat registers, `try` is a single `cbnz r0, err_path`, and on the error path the uninitialized `sret` struct slot is never copied or dropped (`-Wlifetime` skips `deinit` on the failed branch).
   - **Enables `yasc_oop` & `yasc_generics`:** fallible value constructors (`!struct Dog Dog.init(...)`) and fallible container operations (`!struct Task`).

2. **Typed Error Sets (`ErrorSet!T`):**
   - Allow both untyped `!T` (anyerror, `error`) and typed `FsError!int` (`ErrorSet!T`).
   - Conversion rule (matching `yasc_errors.c:535-555` subset checks): `SubSet!T` converts implicitly to `SuperSet!T` and to `!T` (anyerror).
   - Enables exhaustive `catch` / `switch` over the exact errors a function can return.

3. **Value Optionals (`?T` for non-pointers):**
   - Syntax: `?int`, `?struct JobPod` (generalizing `?` prefix beyond pointers/handles).
   - Representation:
     - For `<= 32-bit` / pointer-with-sentinel or small scalar: `{ T val; uint8_t has_val; }` (or 64-bit register pair for `?int` / `?uint32_t`).
     - For `struct`: `{ T val; uint8_t has_val; }` (returned via `sret` if `> 8 B`).
   - Operators:
     - `none` literal (empty optional),
     - `opt ?? default_expr` (null-coalescing fallback),
     - safe unwrapping via `if (opt) |v| { ... }` or `if (auto v ?= opt)` so reading `opt` without checking `has_val` is a compile-time error.
     - With `owned` payloads (`?struct Task` containing `char *owned`), `-Wlifetime` tracks `has_val`: freeing/consuming `v` inside `if (opt)` discharges the optional's ownership, and an unhandled live `?struct Task` at scope exit warns/errors if `has_val` may be true.

---

## 2. Range Loops (`for (x : range)` and `for (x : slice)`)

### Current state (`docs/yasc/slices.md:83`)
- Only C `for (init; cond; step)` exists; iterating slices/arrays requires manual index loops, and `docs/yasc/slices.md:83` notes `for (x : s)` as unimplemented.

### Proposed syntax & lowering (`source/frontend/gen/stmt/block.c`)

```c
/* 1. Slice / fixed-size array by value or pointer/view: */
for (int x : arr) { sum += x; }
for (const struct Task *t : tasks_slice) { t->print(); }
for (inout struct Task *t : tasks_slice) { t->priority++; }

/* 2. With index (optional, Zig-style): */
for (size_t i, struct Task *t : tasks_slice) { ... }

/* 3. Integer ranges (colon syntax matching slice bounds `a[0:n]`): */
for (size_t i : 0:n) { ... }        /* 0 <= i < n */
for (size_t i : a:b) { ... }        /* a <= i < b */

/* 4. Generic containers (from yasc_generics, e.g. Vec!(T) / IIterator!(T)): */
for (const struct Task *t : vec.items()) { ... }  /* slice view */
```

- **Why `0:n` instead of `0..n`:** `docs/yasc/slices.md:21` notes that `0..n` lexes as one C preprocessing number (`0..`), whereas `0:n` matches existing slice syntax (`a[0:n]`) with zero lexer changes.
- **Zero-overhead lowering:** lowers directly in the frontend to a canonical `for (size_t __i = 0, __len = s.len; __i < __len; __i++)` loop, which means `ssa:vrp` already proves `__i < s.len` and **elides every `s[__i]` bounds check automatically**.

---

## 3. Enhanced `switch` / `match` (Exhaustive Error Sets, Tagged Union Binding, Switch Expressions)

### Current state (`source/frontend/gen/stmt/block.c:339-410, 1204-1244`)
- `check_switch_enum` already checks `enum` switches (when `-Wswitch` is enabled).
- `check_switch_tagged` already checks `union(k) { ... when(V_INT); }` tag coverage!
- **Gaps:**
  1. `error` sets (`error FsError`) are plain `VT_INT` without `IS_ENUM` metadata on the `switch` node, so `switch (err)` does not enforce exhaustiveness (`docs/yasc/errors.md:136`).
  2. `union(k)` still requires C's boilerplate `switch (v.k) { case V_INT: use(v.u.i); break; ... }` with fallthrough hazards.
  3. `switch` is statement-only (no value-returning `switch` / `match` expression).

### Proposed extensions

1. **Exhaustive `switch` on `error` sets and `ErrorSet!T`:**
   - Record the error set `Sym *` in `switch_t` and enforce the same exhaustiveness check as `check_switch_tagged` (missing `error.Foo` member without `default:` is a diagnostic/error in yasc mode).
2. **Dedicated `match` keyword (no implicit fallthrough, payload binding, expression value):**
   - Separate `match (...) { ... }` keyword leaves plain C `switch` syntax and fallthrough rules untouched.
   ```c
   /* Tagged union payload binding (replaces manual v.k + v.u.i + break): */
   int len = match (val) {
     V_INT(i) => (int)i,
     V_STR(s) => (int)strlen(s),
   };

   /* Error-union / Optional matching: */
   int fd = match (open_file(path)) {
     ok(f) => f,
     err(FileNotFound) => -1,
     err(e) => return e,
   };
   ```
   - **No silent fallthrough:** each arm is scoped (`{ ... }` or single expression) and implicitly terminates the `match`.
   - **Exhaustiveness is mandatory:** missing a variant/error/optional case without `default => ...` is a compile-time error.
   - **Lifetime integration:** `union(k)` binding exposes `s` only inside the `V_STR(s)` arm, and `match` on `!T` / `?T` binds `ok` / `err` payloads with exact `owned` / `view` tracking.

---

## 4. Owned Slices (`[]owned T` and `[:0]owned char`)

### Current state (`source/frontend/gen/expr/yasc_slices.c`, `docs/yasc/slices.md:76-83`)
- Slices are always non-owning `view`s (`[]T`, `[:0]T`). Heap-allocated dynamic arrays currently force callers to split `char *owned buf` + `size_t len` manually.

### Proposed semantics

```c
/* Returning an owned buffer with its length in r0:r1 (no extra out param): */
![]owned char read_file(const char *path);

void use_file(const char *path) {
  []owned char buf = try read_file(path);
  defer free_slice(buf);          /* or free(move(buf.ptr)) / buf.deinit() */

  []const char view_part = buf[0:16];   /* slicing an owned slice yields a borrows(buf) view! */
  process(view_part);
}
```

- **ABI & Representation:** identical 64-bit `{ ptr, len }` pair in `r0:r1` (`YASC_SLICE_NODE` + `VT_YASC_OWNED` on the slice or inner `ptr`), zero extra runtime cost over `[]T`.
- **`-Wlifetime` rules:**
  1. `[]owned T` owns `buf.ptr` (must be freed or moved on every exit path, including `errdefer` / `defer`).
  2. Assigning/passing `[]owned T` moves ownership (`move(buf)` if named); sub-slicing `buf[a:b]` produces a `borrows(buf)` `[]T` view (cannot change `buf.ptr` or outlive `buf`, and cannot itself be freed).
  3. Re-slicing `buf[a:b]` to narrow an `owned` slice is disallowed (would lose original base pointer for `free`), except via explicit view conversion.
  4. Element cleanup (`[]owned struct Task` where `Task` has `owned` members): `deinit` helper frees each element (`Task__deinit`) before `free(buf.ptr)`, matching `Vec!(T)`.

---

## 5. Lambdas / Anonymous Functions & Non-Allocating Closures (`fn_ref`)

### Motivation
Embedded C/YasOS code relies heavily on callbacks (timers, IRQ handlers, `qsort`, VFS/driver hooks, `Vec` predicates/iterators). Without lambdas, every callback forces out-of-line helper functions plus ad-hoc `struct FooCtx` boilerplate.

### Two Clean Tiers (Zero Hidden Heap Allocation)

1. **Tier A — Stateless / Non-capturing Lambda (plain C function pointer):**
   ```c
   /* No captures []: compiles to a normal static function `__lambda_42` */
   qsort(arr, n, sizeof arr[0], [](const void *a, const void *b) -> int {
     return *(const int *)a - *(const int *)b;
   });
   ```
   - **ABI & Cost:** exact C function pointer (`int (*)(const void *, const void *)`), **0 B** extra data, works directly with libc (`qsort`, `pthread_create`, `signal`).
   - On YasOS PIC (`text_and_data_separation`), taking its address emits the usual GOT/loader thunk automatically if passed across modules.

2. **Tier B — Capturing Stack Closure (`fn!(Ret(Args...))` fat pointer):**
   ```c
   int limit = 10;
   int count = 0;

   /* Captures [limit, &count] (C++ lambda syntax): builds a stack struct + fat pointer { call, ctx } */
   for_each_task(&tasks, [limit, &count](const struct Task *t) -> void {
     if (t->priority >= limit)
       count++;
   });
   ```
   - **Parser note (`[...]` vs C23 `[[attr]]`):** C23 `[[...]]` attributes only appear in declaration/statement attribute positions and start with double `[[`; lambda expressions start in expression/initializer/argument positions and never begin with `[[` (`[` followed by `]` or capture tokens then `(...)`), so expression-start `[` is unambiguous.
   - **Representation (mirrors `yasc_oop` fat-pointer `interface`!):**
     ```c
     /* Synthesized per signature: */
     struct __fn_void__const_Task_ptr {
       void (*const call)(void *ctx, const struct Task *t);
       void *ctx;
     };
     ```
     - **Size:** 8 bytes (`r0:r1` in ARM AAPCS) — **zero `malloc`**, **zero heap fragmentation**.
     - The compiler emits a small capture struct on the caller's stack (`struct __cap_42 { const int *limit; int *count; }`) and a `static` trampoline unpacking `ctx` before invoking the body.
   - **Lifetime safety (`-Wlifetime`):**
     - A closure capturing `&count` is implicitly **`borrows(count)`** — `-Wlifetime` forbids returning it or storing it into a struct/global that outlives `count`!
     - If a closure must escape (e.g. posted to an async queue), it must either capture by value/move `[move(owned_ptr)]` into a heap-allocated `interface`/`Callable` object, or stay non-capturing (Tier A).
   - **YasOS `R9` compatibility:** `call` inside the fat pointer is an ordinary C function pointer (`void (*)(void *, ...)`), so intra-module calls work directly and cross-module callbacks receive the standard YAFF loader `R9` thunk automatically.

---

## 6. Priority & Dependencies Across the Roadmap

| Item | Suggested Order | Depends On | Primary Touchpoints |
|---|---|---|---|
| **E1: Range loops (`for (x : slice)`)** | Early (independent) | Existing `[]T` (`slices.md`) | `source/frontend/gen/stmt/block.c` |
| **E2: Large `!T` (`sret`) + `ErrorSet!T` + `?T`** | Before/with `yasc_oop` constructors | `yasc_errors.c` | `yasc_errors.c`, `btype.c`, `lifetime.c` |
| **E3: Exhaustive `error` `switch` + `match`** | After E2 | `block.c` (`check_switch_tagged`), `struct.c` (`union(k)`) | `block.c`, `lifetime.c` |
| **E4: Owned slices (`[]owned T`)** | After E1/E2 | `yasc_slices.c`, `lifetime.c` | `yasc_slices.c`, `lifetime.c` |
| **E5: Lambdas & `fn!(Sig)` closures** | Parallel with `yasc_oop` Phase 4 | `interface` fat-pointer ABI, `TokenString` | `unary.c`, `method.c`, `lifetime.c` |

---

## 7. Open Questions for Review

1. ~~**Range syntax in `for`:**~~ **Resolved:** colon range `0:n` (matching slice syntax `a[0:n]`).
2. **Large `!T` ABI:** confirm hidden `sret` pointer + `r0` error code (`0` = ok) for all structs / `> 4 B` payloads vs keeping `r0:r1` up to 8 B (e.g. `![]T` or `!int64_t`) and `sret` only for `> 8 B`?
3. ~~**`match` keyword vs extending `switch`:**~~ **Resolved:** dedicated `match (...) { ... }` keyword.
4. ~~**Closure syntax:**~~ **Resolved:** C++-style `[captures](params) -> ret { ... }` (and `[captures](params) { ... }` when `ret` is `void`/inferred).
