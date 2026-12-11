# source/backend/arch/arm/thumb/thumb.h

## `thop_feat32_bits`

- hash: 5b29ab4d8f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Trivial: Returns the 32 feature bits of a thop_feat32 as a uint32_t via memcpy.

**Needs.**  none beyond the types (sizeof(thop_feat32)==4 (_Static_assert thumb.h:236).) Callers rely on thop_feat32 and the low 32 bits of thop_feat having the same field order (thumb.h:149-234, identical, so thop_feat32_subset and thop_feat32_widen agree).

**Checked by.**  The _Static_asserts; field lists compared by eye.

**Tried.**  Nothing needed. out/f1.c (added by the verifier: any compile resolves the features and emits instructions) runs every line of it: same.

**Open.**  nothing

## `thop_feat_bits`

- hash: 2296e7b1c4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Trivial: Returns the 64 feature bits of a thop_feat as a uint64_t via memcpy.

**Needs.**  none beyond the types (sizeof(thop_feat)==8 (_Static_assert thumb.h:198).) Callers rely on thop_feat32 and the low 32 bits of thop_feat having the same field order (thumb.h:149-234, identical, so thop_feat32_subset and thop_feat32_widen agree).

**Checked by.**  The _Static_asserts; field lists compared by eye.

**Tried.**  Nothing needed. out/f1.c (added by the verifier: any compile resolves the features and emits instructions) runs every line of it: same.

**Open.**  nothing

## `thop_feat_from_bits`

- hash: 1cd9f90cc2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Trivial: Builds a thop_feat from a uint64_t bit pattern via memcpy.

**Needs.**  none beyond the types (sizeof(thop_feat)==8 (_Static_assert thumb.h:198).) Callers rely on thop_feat32 and the low 32 bits of thop_feat having the same field order (thumb.h:149-234, identical, so thop_feat32_subset and thop_feat32_widen agree).

**Checked by.**  The _Static_asserts; field lists compared by eye.

**Tried.**  Nothing needed. out/f1.c (added by the verifier: any compile resolves the features and emits instructions) runs every line of it: same.

**Open.**  nothing

## `thop_feat_or`

- hash: e471a81945
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Trivial: Returns the bitwise OR of two thop_feat values through the bits helpers.

**Needs.**  none beyond the types (The two helpers above.) Callers rely on thop_feat32 and the low 32 bits of thop_feat having the same field order (thumb.h:149-234, identical, so thop_feat32_subset and thop_feat32_widen agree).

**Checked by.**  The _Static_asserts; field lists compared by eye.

**Tried.**  Nothing needed. out/f1.c (added by the verifier: any compile resolves the features and emits instructions) runs every line of it: same.

**Open.**  nothing
