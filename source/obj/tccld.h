/*
 *  TCC - Tiny C Compiler
 *
 *  Linker Script Support
 *
 *  Copyright (c) 2025 Mateusz Stadnik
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

#ifndef TCC_LD_H
#define TCC_LD_H

#include "tcctypes.h"
#include <stdint.h>

#define LD_MAX_MEMORY_REGIONS 16
#define LD_MAX_OUTPUT_SECTIONS 64
#define LD_MAX_PHDRS 16
#define LD_MAX_SYMBOLS 128
#define LD_MAX_SECTION_PATTERNS 32

/* Memory region attributes */
#define LD_MEM_READ 0x01
#define LD_MEM_WRITE 0x02
#define LD_MEM_EXEC 0x04
#define LD_MEM_ALLOC 0x08

/* Symbol visibility */
#define LD_SYM_GLOBAL 0
#define LD_SYM_HIDDEN 1
#define LD_SYM_PROVIDE 2
#define LD_SYM_PROVIDE_HIDDEN 3

/* Section pattern types */
#define LD_PAT_EXACT 0 /* exact match */
#define LD_PAT_GLOB 1  /* wildcard match like *(.text*) */
#define LD_PAT_KEEP 2  /* KEEP() - don't garbage collect */

typedef struct LDMemoryRegion
{
  char name[64];
  uint32_t attributes;
  addr_t origin;
  addr_t length;
  addr_t current; /* current allocation position */
} LDMemoryRegion;

typedef struct LDPhdr
{
  char name[64];
  uint32_t type;  /* PT_LOAD, PT_NULL, etc */
  uint32_t flags; /* PF_R, PF_W, PF_X */
} LDPhdr;

typedef struct LDSectionPattern
{
  char pattern[128];
  int type; /* LD_PAT_EXACT, LD_PAT_GLOB, LD_PAT_KEEP */
  int keep; /* 1 if KEEP() */
  int sort; /* 1 inside SORT()/SORT_BY_NAME(): matches are laid out by name */
  int prefix_len; /* length of the pattern's literal head (before any '*' or
                     '?'): a name that does not start with it cannot match.
                     0 claims nothing. */
} LDSectionPattern;

/* `. = expr` in, or right after, an output section: replayed in order once the inputs before it are placed. */
typedef struct LDDotAssign
{
  char *expr;
  int patterns_before; /* input-section statements before it in the section */
  int outside;         /* after the closing '}': moves the symbols that follow, reserves nothing */
  int reads_layout;    /* reads a symbol that layout places */
  int done;
  addr_t value; /* '.' after it, valid once done */
} LDDotAssign;

typedef struct LDOutputSection
{
  char name[64];
  addr_t address;             /* explicit address if set, otherwise 0 */
  addr_t align;               /* alignment requirement */
  addr_t current_offset;      /* current offset within section */
  addr_t start_lc;            /* location counter at section entry (for offset calc) */
  int memory_region_idx;      /* index into memory_regions, -1 if none */
  int load_memory_region_idx; /* index into memory_regions for LMA, -1 if none */
  int phdr_idx;               /* index into phdrs, -1 if none */
  int has_address;            /* 1 if address explicitly set */
  addr_t load_address;        /* AT(lma) in the section header: explicit load address */
  int has_load_address;       /* 1 if load_address is set */
  int noload;                 /* (NOLOAD): occupies memory, no file contents */
  LDDotAssign *dots;
  int nb_dots;
  int dots_capacity;
  int nb_dots_inside; /* the first ones, up to the closing '}' */
  addr_t start_vma;   /* where layout started the section, its leading '.' moves not counted */
  int placed;         /* start_vma is set */

  /* Section patterns to include - dynamically allocated */
  LDSectionPattern *patterns;
  int nb_patterns;
  int patterns_capacity;
} LDOutputSection;

typedef struct LDSymbol
{
  char name[128];
  addr_t value;
  addr_t section_offset;    /* offset from section start when defined */
  int visibility;           /* LD_SYM_GLOBAL, LD_SYM_HIDDEN, etc */
  int defined;              /* 1 if value is defined */
  int is_location_counter;  /* 1 if value is current location counter */
  int section_idx;          /* output section index where defined, -1 if absolute */
  int has_loadaddr;         /* 1 if value is LOADADDR of a section */
  int loadaddr_section_idx; /* output section index for LOADADDR */
  addr_t loadaddr_addend;   /* the value is LOADADDR(section) + this: what the
                               expression gave with LOADADDR = 0 */
  int applied;              /* 1 once ld_apply_symbols has defined it in the ELF symtab */
  char loadaddr_name[64];   /* LOADADDR(name): resolved after parsing, so a symbol
                               may name an output section defined later */
  int patterns_before;      /* input-section statements before it in its output
                               section: `KEEP(*(.romfs)) __romfs_end__ = .;` */
  int dots_before;          /* '.' assignments before it there */
  char *expr;               /* the assigned expression, when it reads a symbol that
                               layout places: evaluated again after layout */
  addr_t dot;               /* '.' at that expression, after layout */
} LDSymbol;

typedef struct LDAssert
{
  char *expr;
  char *message;
  int section_idx; /* as in LDSymbol: what '.' is, -1 if absolute */
  int patterns_before;
  int dots_before;
  addr_t dot;
} LDAssert;

typedef struct LDScript
{
  /* MEMORY regions */
  LDMemoryRegion memory_regions[LD_MAX_MEMORY_REGIONS];
  int nb_memory_regions;

  /* PHDRS (program headers) */
  LDPhdr phdrs[LD_MAX_PHDRS];
  int nb_phdrs;

  /* Output sections from SECTIONS command */
  LDOutputSection output_sections[LD_MAX_OUTPUT_SECTIONS];
  int nb_output_sections;

  /* Symbols (PROVIDE, assignments, etc) */
  LDSymbol symbols[LD_MAX_SYMBOLS];
  int nb_symbols;

  LDAssert *asserts;
  int nb_asserts;
  int asserts_capacity;

  /* Entry point */
  char entry_point[128];
  int has_entry;

  /* Computed load addresses (populated by ld_update_symbol_values) */
  addr_t output_section_loadaddrs[LD_MAX_OUTPUT_SECTIONS];
  addr_t output_section_vmas[LD_MAX_OUTPUT_SECTIONS];     /* lowest input address, 0 if none */
  addr_t output_section_vma_ends[LD_MAX_OUTPUT_SECTIONS]; /* end of the highest input */
  int has_loadaddrs; /* 1 after LMA computation is done */

  /* Current parsing state */
  addr_t location_counter;
  int current_section_idx;
  int current_memory_region_idx;
} LDScript;

/* Forward declaration */
struct TCCState;

/* Initialize linker script structure */
void ld_script_init(LDScript *ld);

/* Cleanup and free dynamically allocated memory in linker script */
void ld_script_cleanup(LDScript *ld);

/* Parse a linker script file */
int ld_script_parse(struct TCCState *s1, LDScript *ld, int fd);

/* Parse a linker script from string */
int ld_script_parse_string(struct TCCState *s1, LDScript *ld, const char *script);

/* Apply linker script to section layout */
int ld_script_apply(struct TCCState *s1, LDScript *ld);

/* Add standard symbols (__end__, _end, __bss_start__, etc) */
int ld_script_add_standard_symbols(struct TCCState *s1, LDScript *ld);

/* Evaluate the assignments that had to wait for the layout */
void ld_script_eval_deferred(struct TCCState *s1, LDScript *ld);

/* '.' in output section os_idx after its first `patterns` input statements and `dots` '.' assignments. */
addr_t ld_script_dot_at(struct TCCState *s1, LDScript *ld, int os_idx, int patterns, int dots);

/* Check every ASSERT() against the final addresses. */
void ld_script_check_asserts(struct TCCState *s1, LDScript *ld);

/* Find memory region by name */
int ld_script_find_memory_region(LDScript *ld, const char *name);

/* Find output section by name */
int ld_script_find_output_section(LDScript *ld, const char *name);

/* Find or create a symbol */
int ld_script_find_or_create_symbol(LDScript *ld, const char *name);

/* Check if section matches a pattern */
int ld_section_matches_pattern(const char *section_name, const char *pattern);

/* Check if section should be kept based on KEEP() directives */
int ld_section_should_keep(LDScript *ld, const char *section_name);

/* The output section the script places input section `name` in, or -1;
 * *pat_idx gets the index of the matching pattern, or the output section's
 * pattern count for a plain name match. */
int ld_find_output_section(LDScript *ld, const char *name, int *pat_idx);

/* Debug: print linker script contents */
void ld_script_dump(LDScript *ld);

#endif /* TCC_LD_H */
