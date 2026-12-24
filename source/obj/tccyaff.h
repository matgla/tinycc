/*
 *  YAFF (Yet Another Flat Format) definitions
 *
 *  Copyright (c) 2025-2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 */

#pragma once

#include <stdint.h>

/* On-disk format version, written to YaffHeader.yaff_version.
 *
 * Bumped whenever the layout changes in a way an older loader cannot read.
 * A loader must refuse a version it does not know rather than guess.
 *
 *   1 -- initial layout.
 *   2 -- architecture section (YaffArchSection) between the module name and
 *        the imported-library table; YaffHeader.arch carries a real YaffArch
 *        instead of a constant 1.
 *   3 -- the table offsets and the relocation/symbol counts are 32-bit. They
 *        were 16-bit, which silently capped everything ahead of the code at
 *        64 KiB: a module with more than ~8k relocations wrapped text_offset
 *        and the loader read its "code" out of the middle of the relocation
 *        table. Nothing reported it -- the link succeeded and the image was
 *        garbage. Found on a 5 MB module (the Zig compiler) whose pre-text
 *        tables came to 105,440 bytes and whose text_offset read back 39,904.
 *   4 -- data_alignment and data_alignment_offset: where the per-process data
 *        region has to start. The loader put it wherever its allocator
 *        returned, so an object aligned past that -- `static int buf[4]
 *        __attribute__((aligned(64)))` -- was aligned only against a base the
 *        linker assumed and nothing reproduced.
 *   5 -- memory_flags.
 *   6 -- debug_offset and debug_length: the debug data of a -g link (a
 *        YaffDebugHeader blob) after everything the loader reads.  A loader
 *        copying an image into RAM reads only [0, debug_offset). */
#define YAFF_VERSION 6

typedef struct {
  uint32_t nbucket;
  uint32_t nchain;
  uint32_t *bucket;
  uint32_t *chain;
} YaffHashTable;

void tcc_free_hash_table(YaffHashTable *ht);

/* Scope-owned hash table; must be zero-initialized at declaration. */
#define scoped_yaff_hash_table YaffHashTable __attribute__((cleanup(tcc_free_hash_table)))

/* What kind of module this is, written to YaffHeader.module_type. */
typedef enum YaffModuleType {
  YAFF_MODULE_TYPE_UNKNOWN = 0,
  YAFF_MODULE_TYPE_EXECUTABLE = 1,
  YAFF_MODULE_TYPE_SHARED_LIBRARY = 2,
} YaffModuleType;

/* Instruction set the image was generated for, written to YaffHeader.arch.
 * A loader refuses an image whose architecture it cannot execute.
 *
 * Values are permanent: a finer distinction (say ARMv8-M baseline vs mainline,
 * which today share YAFF_ARCH_ARMV8_M because every yasos target is mainline)
 * appends a new value rather than reinterpreting an old one. */
typedef enum YaffArch {
  YAFF_ARCH_UNKNOWN = 0,
  YAFF_ARCH_ARMV6_M = 1, /* Cortex-M0/M0+/M1 */
  YAFF_ARCH_ARMV7_M = 2, /* Cortex-M3 -- reserved, no toolchain target yet */
  YAFF_ARCH_ARMV7E_M = 3, /* Cortex-M4/M7 -- reserved, no toolchain target yet */
  YAFF_ARCH_ARMV8_M = 4,  /* Cortex-M23/M33/M55 */
} YaffArch;

/* The floating point unit the code was generated for. Names the intent (it is
 * what -mfpu selected); what a loader actually has to check is the feature
 * bitmask below, which stays decidable as the FPU list grows. */
typedef enum YaffFpu {
  YAFF_FPU_NONE = 0, /* software floating point only, no FP instructions */
  YAFF_FPU_FPV4_SP_D16 = 1,
  YAFF_FPU_FPV5_SP_D16 = 2,
  YAFF_FPU_FPV5_D16 = 3,
  YAFF_FPU_RP2350 = 4, /* FPv5-SP plus the RP2350 DCP double coprocessor */
  YAFF_FPU_VFP = 5,
  YAFF_FPU_VFPV3 = 6,
  YAFF_FPU_VFPV4 = 7,
  YAFF_FPU_NEON = 8,
  YAFF_FPU_NEON_VFPV4 = 9,
  YAFF_FPU_NEON_FP_ARMV8 = 10,
} YaffFpu;

/* How floating point arguments and results are passed. Images that disagree
 * cannot call each other, so a loader refuses an image whose ABI is not the
 * one the rest of the system was built with. */
typedef enum YaffFloatAbi {
  YAFF_FLOAT_ABI_SOFT = 0,   /* no FP instructions at all, FP args in GPRs */
  YAFF_FLOAT_ABI_SOFTFP = 1, /* FP instructions allowed, FP args in GPRs */
  YAFF_FLOAT_ABI_HARD = 2,   /* FP args and results in FP registers */
} YaffFloatAbi;

/* Hardware the image needs to be present and enabled to execute correctly.
 * This is the machine-checkable half of the architecture section: a loader
 * rejects the image when required_features names anything the part does not
 * provide, without having to know every FPU name.
 *
 * The bits describe the whole module, including the FP runtime it links
 * against -- e.g. an image built with -mfpu=rp2350 requires the DCP even if
 * no DCP sequence was inlined into its own code, because librp2350fp runs
 * them. Each module (executable or shared library) declares its own. */
typedef enum YaffArchFeature {
  YAFF_ARCH_FEATURE_FPU_SP = 1u << 0, /* single-precision VFP instructions */
  YAFF_ARCH_FEATURE_FPU_DP = 1u << 1, /* double-precision VFP instructions */
  YAFF_ARCH_FEATURE_DCP = 1u << 2,    /* RP2350 double coprocessor on CP4 */
} YaffArchFeature;

/* Architecture section, at YaffHeader.arch_section_offset (never 0 from
 * YAFF_VERSION 2 on -- offset 0 lands inside the header, so it doubles as the
 * "absent" sentinel).
 *
 * `size` makes the section forward compatible: a newer writer appends fields
 * and grows it, an older loader reads the prefix it understands and ignores
 * the rest. A loader must reject a section shorter than the prefix it needs. */
typedef struct __attribute__((packed)) YaffArchSection {
  uint16_t size;     /* bytes in this section, including this field */
  uint8_t arch;      /* YaffArch; must equal YaffHeader.arch */
  uint8_t fpu;       /* YaffFpu the code was generated for */
  uint8_t float_abi; /* YaffFloatAbi */
  uint8_t flags;     /* YAFF_ARCH_FLAG_* */
  uint8_t reserved_[2];
  uint32_t required_features; /* bitmask of YaffArchFeature */
} YaffArchSection;

/* An image linked with --hot-text: a block of its code the loader may run from a
 * copy in fast memory, addresses into it going to the copy.  The flash copy stays
 * valid code, so a loader that ignores this or finds no memory still runs it.
 * Grown through YaffArchSection.size; every other image keeps the short section. */
typedef struct __attribute__((packed)) YaffHotTextArchSection {
  YaffArchSection arch;
  uint32_t hot_text_offset; /* into the code section, 8-aligned */
  uint32_t hot_text_length;
} YaffHotTextArchSection;

/* Every code address the module hands the loader -- an exported symbol, a
 * data relocation's value -- already carries its Thumb bit exactly: set for
 * code, clear for a data object placed in an executable section.  Without it
 * the loader sets bit 0 on every code-section address (older images). */
#define YAFF_ARCH_FLAG_EXACT_THUMB 0x01

typedef struct __attribute__((packed)) YaffHeader {
  uint8_t magic[4];
  uint8_t module_type;
  uint16_t arch;
  uint8_t yaff_version;
  uint32_t code_length;
  uint32_t init_length;
  uint32_t data_length;
  uint32_t bss_length;
  uint32_t entry;
  uint16_t external_libraries_amount;
  uint8_t alignment;
  uint8_t text_and_data_separation;
  uint16_t version_major;
  uint16_t version_minor;
  /* 32-bit since YAFF_VERSION 3: a multi-megabyte module has far more than
   * 65,535 data relocations, and the old 16-bit counts wrapped in silence. */
  uint32_t symbol_table_relocations_amount;
  uint32_t local_relocations_amount;
  uint32_t data_relocations_amount;
  uint32_t copy_relocations_amount;
  uint32_t exported_symbols_amount;
  uint32_t imported_symbols_amount;
  uint32_t got_length;
  uint32_t got_plt_length;
  uint32_t plt_length;
  /* Offset of the YaffArchSection, which sits between the module name and the
   * imported-library table. Never 0 from YAFF_VERSION 2 on. */
  uint32_t arch_section_offset;
  uint32_t imported_libraries_offset;
  uint32_t relocations_offset;
  uint32_t imported_symbols_offset;
  uint32_t exported_symbols_offset;
  /* Where the code starts in the file. This is the field the 16-bit layout
   * broke on first: it sits behind every table above, so it is the largest
   * offset in the header and the first one to pass 64 KiB. */
  uint32_t text_offset;
  uint32_t imported_symbols_lookup_offset;
  uint32_t exported_symbols_lookup_offset;
  uint32_t imported_symbols_hash_table_offset;
  uint32_t exported_symbols_hash_table_offset;
  /* Per-image stack/heap profile in bytes. 0xFFFFFFFF = use the OS default
   * (kernel-driven stack size; heap free to grow in the shared paged pool).
   * A concrete value lets a program declare its footprint (e.g. shell applets
   * want far less stack than the 32 KiB default that tcc needs) so the kernel
   * can bound the process to fixed limits — the basis for MPU-guarded,
   * profile-limited processes. */
  uint32_t stack_size;
  uint32_t heap_size;
  /* RELRO: size in bytes of the pure-const .rodata sub-region that lives in the
   * SHARED/XIP image (after plt) instead of the per-process writable data
   * segment. 0 = no shared rodata (all rodata stays per-process, legacy
   * behaviour). When >0, the loader maps it once (XIP, ref-counted) and code
   * reaches it via the rodata anchor GOT slot + R_ARM_RODATA_OFF offsets. */
  uint32_t const_rodata_length;
  /* Placement of the per-process data region ([data][bss][got], and .rodata
   * too when it is not shared): the loader starts it at an address A with
   * A % data_alignment == data_alignment_offset.  data_alignment is the
   * largest alignment any section in the region asked for (a power of two);
   * the offset is the region's linked start modulo it, so every object keeps
   * the alignment it had at link time. */
  uint32_t data_alignment;
  uint32_t data_alignment_offset;
  /* YAFF_MEMORY_*: where the process's memory should go (-slow-memory). */
  uint32_t memory_flags;
  /* The debug data (YAFF_VERSION 6), a YaffDebugHeader blob of debug_length
   * bytes at debug_offset, 4-aligned.  Everything the loader uses lies before
   * debug_offset, so a loader that copies the image reads only that much.  Both
   * 0 when the image carries none: linked without -g, or stripped bare. */
  uint32_t debug_offset;
  uint32_t debug_length;
} YaffHeader;

/* ---- Debug data ----------------------------------------------------------
 *
 * A -g link appends a blob to the image:
 *
 *   YaffDebugHeader
 *   YaffDebugSection[section_count]    at sections_offset
 *   section names (NUL-terminated)     at names_offset, names_size bytes
 *   section contents, each 4-aligned   at YaffDebugSection.offset
 *
 * Every offset is from the start of the blob, so the blob is position
 * independent: `strip -f FILE` copies it out verbatim as a separate debug
 * file, which is the same blob with nothing in front of it.
 *
 * YaffDebugSection has the layout and meaning of an Elf32_Shdr, with offsets
 * relative to the blob: an ELF debug file for a host debugger is one ELF
 * header in front of the table.  Entry 0 is the null section.  The entries:
 *
 *   SHT_NOBITS .text .plt .rodata .data .bss .got -- the image's regions, with
 *       their link-time addresses and sizes.  The bytes are in the image, not
 *       here (the same convention as `objcopy --only-keep-debug`).
 *   SHT_PROGBITS .debug_* -- DWARF, relocated to link-time addresses.
 *   SHT_SYMTAB .symtab + SHT_STRTAB .strtab -- every symbol, locals and
 *       statics included (the image keeps only its exports).  st_value is the
 *       link-time address, st_shndx an index into this section table.
 *   YAFF_SHT_DEBUGLINK .yaff_debuglink -- in a stripped image, in place of the
 *       rest: the name of the separate debug file, NUL-terminated.
 *
 * Link-time addresses are the module's own offset space: .text at 0.  At run
 * time the code (.text, .plt, and .rodata when shared) sits at the image's
 * code base, and the per-process data region -- starting with what is left of
 * .rodata, through .got -- at the process's data base, so a debugger maps an
 * address through the region it falls in (see /proc/<pid>/maps).
 *
 * image_crc ties a separate debug file to the image it came from: the CRC-32
 * (IEEE 802.3, the zlib one) of the image's bytes [0, debug_offset), with the
 * header's debug_offset and debug_length counted as zero.  strip writes it
 * into the debug file it splits off and into the debuglink blob it leaves;
 * a debugger that finds them different has the wrong file.  0 in the blob a
 * -g link embeds, which describes the file it is in. */
#define YAFF_DEBUG_MAGIC "YDBG"
#define YAFF_DEBUG_VERSION 1

typedef struct __attribute__((packed)) YaffDebugHeader {
  uint8_t magic[4];       /* YAFF_DEBUG_MAGIC */
  uint16_t version;       /* YAFF_DEBUG_VERSION */
  uint16_t section_count; /* entries in the section table, the null one included */
  uint32_t size;          /* bytes in the whole blob */
  uint32_t sections_offset;
  uint32_t names_offset;
  uint32_t names_size;
  uint32_t image_crc;
} YaffDebugHeader;

typedef struct __attribute__((packed)) YaffDebugSection {
  uint32_t name; /* offset into the names */
  uint32_t type; /* SHT_* (elf.h), or YAFF_SHT_DEBUGLINK */
  uint32_t flags;
  uint32_t address;
  uint32_t offset; /* from the start of the blob; 0 for SHT_NOBITS */
  uint32_t size;
  uint32_t link;
  uint32_t info;
  uint32_t alignment;
  uint32_t entry_size;
} YaffDebugSection;

/* SHT_LOUSER + 1: the separate debug file's name. */
#define YAFF_SHT_DEBUGLINK 0x80000001u
#define YAFF_DEBUGLINK_NAME ".yaff_debuglink"

/* Start the process's stack, data and thunks in the slowest memory with room:
 * for programs that mostly wait on others, like the shell, and should not take
 * fast memory from what they start. */
#define YAFF_MEMORY_SLOW 1u

typedef enum YaffSectionCode {
  YAFF_SECTION_CODE = 0,
  YAFF_SECTION_DATA = 1,
  YAFF_SECTION_INIT = 2,
  YAFF_SECTION_UNKNOWN = 3,
  YAFF_SECTION_BSS = 4,    /* matches loader Section.Bss (writer maps bss->data) */
  YAFF_SECTION_RODATA = 5, /* RELRO: shared XIP .rodata. Needs the 3-bit field. */
} YaffSectionCode;

typedef struct __attribute__((packed)) YaffSymbolTableRelocationEntry {
  uint32_t is_exported_symbol : 1;
  uint32_t index : 31;
  uint32_t function_pointer : 1;
  uint32_t plt_call : 1;
  uint32_t symbol_index : 30;
} YaffSymbolTableRelocationEntry;

typedef struct __attribute__((packed)) YaffDataRelocationEntry {
  uint32_t to;
  uint32_t section : 2;
  uint32_t from : 30;
} YaffDataRelocationEntry;

typedef struct __attribute__((packed)) YaffLocalRelocationEntry {
  uint32_t section : 2;
  uint32_t index : 30;
  uint32_t target_offset;
} YaffLocalRelocationEntry;

typedef struct __attribute__((packed)) YaffCopyRelocationEntry {
  uint32_t bss_offset;
  uint32_t symbol_index;
  uint32_t size;
} YaffCopyRelocationEntry;

typedef struct __attribute__((packed)) YaffLookupEntry {
  uint16_t symbol_offset;
} YaffLookupEntry;

typedef struct __attribute__((packed)) YaffSymbolEntry {
  uint32_t section : 2;
  uint32_t weak : 1;
  uint32_t offset : 29;
  char name[0];
} YaffSymbolEntry;