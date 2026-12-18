## `elf_sym_is_module_local`

- hash: bc180556e5
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Returns non-zero iff `sym` is a defined (`st_shndx != SHN_UNDEF`) symbol with `STV_HIDDEN` or `STV_INTERNAL` visibility.

**Needs.**
1. Undefined symbols (`st_shndx == SHN_UNDEF`) must return 0 even when hidden/internal so they remain eligible for dynamic resolution.
2. Defined `STV_HIDDEN` and `STV_INTERNAL` symbols return 1; `STV_DEFAULT` and `STV_PROTECTED` return 0.

**Checked by.**
1. `source/obj/tccelf_priv.h:193`.
2. `source/obj/tccelf_priv.h:192-193`.

**Tried.** `out/hello.c` and `out/test_attrs_ctors.c` (`visibility("hidden")` and `visibility("internal")`) — both `same` (3 of 3 lines).

**Open.** Nothing.
