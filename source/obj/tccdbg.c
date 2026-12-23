/*
 *  TCC - Tiny C Compiler
 *
 *  Copyright (c) 2001-2004 Fabrice Bellard
 *  Copyright (c) 2025-2026 Mateusz Stadnik (modified for YasCC)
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

#include "tcc.h"

/* stab debug support */

static const struct
{
  int type;
  int size;
  int encoding;
  const char *TCC_RODATA_REL name;
} default_debug[] = {
    {VT_INT, 4, DW_ATE_signed, "int:t1=r1;-2147483648;2147483647;"},
    {VT_BYTE, 1, DW_ATE_signed_char, "char:t2=r2;0;127;"},
#if LONG_SIZE == 4
    {VT_LONG | VT_INT, 4, DW_ATE_signed, "long int:t3=r3;-2147483648;2147483647;"},
#else
    {VT_LLONG | VT_LONG, 8, DW_ATE_signed, "long int:t3=r3;-9223372036854775808;9223372036854775807;"},
#endif
    {VT_INT | VT_UNSIGNED, 4, DW_ATE_unsigned, "unsigned int:t4=r4;0;037777777777;"},
#if LONG_SIZE == 4
    {VT_LONG | VT_INT | VT_UNSIGNED, 4, DW_ATE_unsigned, "long unsigned int:t5=r5;0;037777777777;"},
#else
    /* use octal instead of -1 so size_t works (-gstabs+ in gcc) */
    {VT_LLONG | VT_LONG | VT_UNSIGNED, 8, DW_ATE_unsigned, "long unsigned int:t5=r5;0;01777777777777777777777;"},
#endif
    {VT_QLONG, 16, DW_ATE_signed, "__int128:t6=r6;0;-1;"},
    {VT_QLONG | VT_UNSIGNED, 16, DW_ATE_unsigned, "__int128 unsigned:t7=r7;0;-1;"},
    {VT_LLONG, 8, DW_ATE_signed, "long long int:t8=r8;-9223372036854775808;9223372036854775807;"},
    {VT_LLONG | VT_UNSIGNED, 8, DW_ATE_unsigned, "long long unsigned int:t9=r9;0;01777777777777777777777;"},
    {VT_SHORT, 2, DW_ATE_signed, "short int:t10=r10;-32768;32767;"},
    {VT_SHORT | VT_UNSIGNED, 2, DW_ATE_unsigned, "short unsigned int:t11=r11;0;65535;"},
    {VT_BYTE | VT_DEFSIGN, 1, DW_ATE_signed_char, "signed char:t12=r12;-128;127;"},
    {VT_BYTE | VT_DEFSIGN | VT_UNSIGNED, 1, DW_ATE_unsigned_char, "unsigned char:t13=r13;0;255;"},
    {VT_FLOAT, 4, DW_ATE_float, "float:t14=r1;4;0;"},
    {VT_DOUBLE, 8, DW_ATE_float, "double:t15=r1;8;0;"},
#ifdef TCC_USING_DOUBLE_FOR_LDOUBLE
    {VT_DOUBLE | VT_LONG, 8, DW_ATE_float, "long double:t16=r1;8;0;"},
#else
    {VT_LDOUBLE, 16, DW_ATE_float, "long double:t16=r1;16;0;"},
#endif
    {-1, -1, -1, "_Float32:t17=r1;4;0;"},
    {-1, -1, -1, "_Float64:t18=r1;8;0;"},
    {-1, -1, -1, "_Float128:t19=r1;16;0;"},
    {-1, -1, -1, "_Float32x:t20=r1;8;0;"},
    {-1, -1, -1, "_Float64x:t21=r1;16;0;"},
    {-1, -1, -1, "_Decimal32:t22=r1;4;0;"},
    {-1, -1, -1, "_Decimal64:t23=r1;8;0;"},
    {-1, -1, -1, "_Decimal128:t24=r1;16;0;"},
    /* if default char is unsigned */
    {VT_BYTE | VT_UNSIGNED, 1, DW_ATE_unsigned_char, "unsigned char:t25=r25;0;255;"},
    /* boolean type */
    {VT_BOOL, 1, DW_ATE_boolean, "bool:t26=r26;0;255;"},
#if LONG_SIZE == 4
    {VT_VOID, 1, DW_ATE_unsigned_char, "void:t27=27"},
#else
    /* bitfields use these */
    {VT_LONG | VT_INT, 8, DW_ATE_signed, "long int:t27=r27;-9223372036854775808;9223372036854775807;"},
    {VT_LONG | VT_INT | VT_UNSIGNED, 8, DW_ATE_unsigned, "long unsigned int:t28=r28;0;01777777777777777777777;"},
    {VT_VOID, 1, DW_ATE_unsigned_char, "void:t29=29"},
#endif
};

#define N_DEFAULT_DEBUG (sizeof(default_debug) / sizeof(default_debug[0]))

/* dwarf debug */

#define DWARF_LINE_BASE -5
#define DWARF_LINE_RANGE 14
#define DWARF_OPCODE_BASE 13

#if defined TCC_TARGET_ARM64
#define DWARF_MIN_INSTR_LEN 4
#elif defined TCC_TARGET_ARM || defined TCC_TARGET_ARM_THUMB
#define DWARF_MIN_INSTR_LEN 2
#else
#define DWARF_MIN_INSTR_LEN 1
#endif

#define DWARF_ABBREV_COMPILE_UNIT 1
#define DWARF_ABBREV_BASE_TYPE 2
#define DWARF_ABBREV_VARIABLE_EXTERNAL 3
#define DWARF_ABBREV_VARIABLE_STATIC 4
#define DWARF_ABBREV_VARIABLE_LOCAL 5
#define DWARF_ABBREV_FORMAL_PARAMETER 6
#define DWARF_ABBREV_POINTER 7
#define DWARF_ABBREV_ARRAY_TYPE 8
#define DWARF_ABBREV_SUBRANGE_TYPE 9
#define DWARF_ABBREV_TYPEDEF 10
#define DWARF_ABBREV_ENUMERATOR_SIGNED 11
#define DWARF_ABBREV_ENUMERATOR_UNSIGNED 12
#define DWARF_ABBREV_ENUMERATION_TYPE 13
#define DWARF_ABBREV_MEMBER 14
#define DWARF_ABBREV_MEMBER_BF 15
#define DWARF_ABBREV_STRUCTURE_TYPE 16
#define DWARF_ABBREV_STRUCTURE_EMPTY_TYPE 17
#define DWARF_ABBREV_UNION_TYPE 18
#define DWARF_ABBREV_UNION_EMPTY_TYPE 19
#define DWARF_ABBREV_SUBPROGRAM_EXTERNAL 20
#define DWARF_ABBREV_SUBPROGRAM_STATIC 21
#define DWARF_ABBREV_LEXICAL_BLOCK 22
#define DWARF_ABBREV_LEXICAL_EMPTY_BLOCK 23
#define DWARF_ABBREV_SUBROUTINE_TYPE 24
#define DWARF_ABBREV_SUBROUTINE_EMPTY_TYPE 25
#define DWARF_ABBREV_FORMAL_PARAMETER2 26
#define DWARF_ABBREV_COMPILE_UNIT_RANGES 27
/* A local / a parameter whose DW_AT_location is a location list
 * (.debug_loclists, DWARF 5): a value in a register only over its live range. */
#define DWARF_ABBREV_VARIABLE_LOCAL_LOCLIST 28
#define DWARF_ABBREV_FORMAL_PARAMETER_LOCLIST 29

/* all entries should have been generated with dwarf_uleb128 except
   has_children. All values are currently below 128 so this currently
   works.  */
static const unsigned char dwarf_abbrev_init[] = {DWARF_ABBREV_COMPILE_UNIT,
                                                  DW_TAG_compile_unit,
                                                  1,
                                                  DW_AT_producer,
                                                  DW_FORM_strp,
                                                  DW_AT_language,
                                                  DW_FORM_data1,
                                                  DW_AT_name,
                                                  DW_FORM_line_strp,
                                                  DW_AT_comp_dir,
                                                  DW_FORM_line_strp,
                                                  DW_AT_low_pc,
                                                  DW_FORM_addr,
#if PTR_SIZE == 4
                                                  DW_AT_high_pc,
                                                  DW_FORM_data4,
#else
                                                  DW_AT_high_pc,
                                                  DW_FORM_data8,
#endif
                                                  DW_AT_stmt_list,
                                                  DW_FORM_sec_offset,
                                                  0,
                                                  0,
                                                  DWARF_ABBREV_BASE_TYPE,
                                                  DW_TAG_base_type,
                                                  0,
                                                  DW_AT_byte_size,
                                                  DW_FORM_udata,
                                                  DW_AT_encoding,
                                                  DW_FORM_data1,
                                                  DW_AT_name,
                                                  DW_FORM_strp,
                                                  0,
                                                  0,
                                                  DWARF_ABBREV_VARIABLE_EXTERNAL,
                                                  DW_TAG_variable,
                                                  0,
                                                  DW_AT_name,
                                                  DW_FORM_strp,
                                                  DW_AT_decl_file,
                                                  DW_FORM_udata,
                                                  DW_AT_decl_line,
                                                  DW_FORM_udata,
                                                  DW_AT_type,
                                                  DW_FORM_ref4,
                                                  DW_AT_external,
                                                  DW_FORM_flag,
                                                  DW_AT_location,
                                                  DW_FORM_exprloc,
                                                  0,
                                                  0,
                                                  DWARF_ABBREV_VARIABLE_STATIC,
                                                  DW_TAG_variable,
                                                  0,
                                                  DW_AT_name,
                                                  DW_FORM_strp,
                                                  DW_AT_decl_file,
                                                  DW_FORM_udata,
                                                  DW_AT_decl_line,
                                                  DW_FORM_udata,
                                                  DW_AT_type,
                                                  DW_FORM_ref4,
                                                  DW_AT_location,
                                                  DW_FORM_exprloc,
                                                  0,
                                                  0,
                                                  DWARF_ABBREV_VARIABLE_LOCAL,
                                                  DW_TAG_variable,
                                                  0,
                                                  DW_AT_name,
                                                  DW_FORM_strp,
                                                  DW_AT_type,
                                                  DW_FORM_ref4,
                                                  DW_AT_location,
                                                  DW_FORM_exprloc,
                                                  0,
                                                  0,
                                                  DWARF_ABBREV_FORMAL_PARAMETER,
                                                  DW_TAG_formal_parameter,
                                                  0,
                                                  DW_AT_name,
                                                  DW_FORM_strp,
                                                  DW_AT_type,
                                                  DW_FORM_ref4,
                                                  DW_AT_location,
                                                  DW_FORM_exprloc,
                                                  0,
                                                  0,
                                                  DWARF_ABBREV_POINTER,
                                                  DW_TAG_pointer_type,
                                                  0,
                                                  DW_AT_byte_size,
                                                  DW_FORM_data1,
                                                  DW_AT_type,
                                                  DW_FORM_ref4,
                                                  0,
                                                  0,
                                                  DWARF_ABBREV_ARRAY_TYPE,
                                                  DW_TAG_array_type,
                                                  1,
                                                  DW_AT_type,
                                                  DW_FORM_ref4,
                                                  DW_AT_sibling,
                                                  DW_FORM_ref4,
                                                  0,
                                                  0,
                                                  DWARF_ABBREV_SUBRANGE_TYPE,
                                                  DW_TAG_subrange_type,
                                                  0,
                                                  DW_AT_type,
                                                  DW_FORM_ref4,
                                                  DW_AT_upper_bound,
                                                  DW_FORM_udata,
                                                  0,
                                                  0,
                                                  DWARF_ABBREV_TYPEDEF,
                                                  DW_TAG_typedef,
                                                  0,
                                                  DW_AT_name,
                                                  DW_FORM_strp,
                                                  DW_AT_decl_file,
                                                  DW_FORM_udata,
                                                  DW_AT_decl_line,
                                                  DW_FORM_udata,
                                                  DW_AT_type,
                                                  DW_FORM_ref4,
                                                  0,
                                                  0,
                                                  DWARF_ABBREV_ENUMERATOR_SIGNED,
                                                  DW_TAG_enumerator,
                                                  0,
                                                  DW_AT_name,
                                                  DW_FORM_strp,
                                                  DW_AT_const_value,
                                                  DW_FORM_sdata,
                                                  0,
                                                  0,
                                                  DWARF_ABBREV_ENUMERATOR_UNSIGNED,
                                                  DW_TAG_enumerator,
                                                  0,
                                                  DW_AT_name,
                                                  DW_FORM_strp,
                                                  DW_AT_const_value,
                                                  DW_FORM_udata,
                                                  0,
                                                  0,
                                                  DWARF_ABBREV_ENUMERATION_TYPE,
                                                  DW_TAG_enumeration_type,
                                                  1,
                                                  DW_AT_name,
                                                  DW_FORM_strp,
                                                  DW_AT_encoding,
                                                  DW_FORM_data1,
                                                  DW_AT_byte_size,
                                                  DW_FORM_data1,
                                                  DW_AT_type,
                                                  DW_FORM_ref4,
                                                  DW_AT_decl_file,
                                                  DW_FORM_udata,
                                                  DW_AT_decl_line,
                                                  DW_FORM_udata,
                                                  DW_AT_sibling,
                                                  DW_FORM_ref4,
                                                  0,
                                                  0,
                                                  DWARF_ABBREV_MEMBER,
                                                  DW_TAG_member,
                                                  0,
                                                  DW_AT_name,
                                                  DW_FORM_strp,
                                                  DW_AT_decl_file,
                                                  DW_FORM_udata,
                                                  DW_AT_decl_line,
                                                  DW_FORM_udata,
                                                  DW_AT_type,
                                                  DW_FORM_ref4,
                                                  DW_AT_data_member_location,
                                                  DW_FORM_udata,
                                                  0,
                                                  0,
                                                  DWARF_ABBREV_MEMBER_BF,
                                                  DW_TAG_member,
                                                  0,
                                                  DW_AT_name,
                                                  DW_FORM_strp,
                                                  DW_AT_decl_file,
                                                  DW_FORM_udata,
                                                  DW_AT_decl_line,
                                                  DW_FORM_udata,
                                                  DW_AT_type,
                                                  DW_FORM_ref4,
                                                  DW_AT_bit_size,
                                                  DW_FORM_udata,
                                                  DW_AT_data_bit_offset,
                                                  DW_FORM_udata,
                                                  0,
                                                  0,
                                                  DWARF_ABBREV_STRUCTURE_TYPE,
                                                  DW_TAG_structure_type,
                                                  1,
                                                  DW_AT_name,
                                                  DW_FORM_strp,
                                                  DW_AT_byte_size,
                                                  DW_FORM_udata,
                                                  DW_AT_decl_file,
                                                  DW_FORM_udata,
                                                  DW_AT_decl_line,
                                                  DW_FORM_udata,
                                                  DW_AT_sibling,
                                                  DW_FORM_ref4,
                                                  0,
                                                  0,
                                                  DWARF_ABBREV_STRUCTURE_EMPTY_TYPE,
                                                  DW_TAG_structure_type,
                                                  0,
                                                  DW_AT_name,
                                                  DW_FORM_strp,
                                                  DW_AT_byte_size,
                                                  DW_FORM_udata,
                                                  DW_AT_decl_file,
                                                  DW_FORM_udata,
                                                  DW_AT_decl_line,
                                                  DW_FORM_udata,
                                                  0,
                                                  0,
                                                  DWARF_ABBREV_UNION_TYPE,
                                                  DW_TAG_union_type,
                                                  1,
                                                  DW_AT_name,
                                                  DW_FORM_strp,
                                                  DW_AT_byte_size,
                                                  DW_FORM_udata,
                                                  DW_AT_decl_file,
                                                  DW_FORM_udata,
                                                  DW_AT_decl_line,
                                                  DW_FORM_udata,
                                                  DW_AT_sibling,
                                                  DW_FORM_ref4,
                                                  0,
                                                  0,
                                                  DWARF_ABBREV_UNION_EMPTY_TYPE,
                                                  DW_TAG_union_type,
                                                  0,
                                                  DW_AT_name,
                                                  DW_FORM_strp,
                                                  DW_AT_byte_size,
                                                  DW_FORM_udata,
                                                  DW_AT_decl_file,
                                                  DW_FORM_udata,
                                                  DW_AT_decl_line,
                                                  DW_FORM_udata,
                                                  0,
                                                  0,
                                                  DWARF_ABBREV_SUBPROGRAM_EXTERNAL,
                                                  DW_TAG_subprogram,
                                                  1,
                                                  DW_AT_external,
                                                  DW_FORM_flag,
                                                  DW_AT_name,
                                                  DW_FORM_strp,
                                                  DW_AT_decl_file,
                                                  DW_FORM_udata,
                                                  DW_AT_decl_line,
                                                  DW_FORM_udata,
                                                  DW_AT_type,
                                                  DW_FORM_ref4,
                                                  DW_AT_low_pc,
                                                  DW_FORM_addr,
#if PTR_SIZE == 4
                                                  DW_AT_high_pc,
                                                  DW_FORM_data4,
#else
                                                  DW_AT_high_pc,
                                                  DW_FORM_data8,
#endif
                                                  DW_AT_sibling,
                                                  DW_FORM_ref4,
                                                  DW_AT_frame_base,
                                                  DW_FORM_exprloc,
                                                  0,
                                                  0,
                                                  DWARF_ABBREV_SUBPROGRAM_STATIC,
                                                  DW_TAG_subprogram,
                                                  1,
                                                  DW_AT_name,
                                                  DW_FORM_strp,
                                                  DW_AT_decl_file,
                                                  DW_FORM_udata,
                                                  DW_AT_decl_line,
                                                  DW_FORM_udata,
                                                  DW_AT_type,
                                                  DW_FORM_ref4,
                                                  DW_AT_low_pc,
                                                  DW_FORM_addr,
#if PTR_SIZE == 4
                                                  DW_AT_high_pc,
                                                  DW_FORM_data4,
#else
                                                  DW_AT_high_pc,
                                                  DW_FORM_data8,
#endif
                                                  DW_AT_sibling,
                                                  DW_FORM_ref4,
                                                  DW_AT_frame_base,
                                                  DW_FORM_exprloc,
                                                  0,
                                                  0,
                                                  DWARF_ABBREV_LEXICAL_BLOCK,
                                                  DW_TAG_lexical_block,
                                                  1,
                                                  DW_AT_low_pc,
                                                  DW_FORM_addr,
#if PTR_SIZE == 4
                                                  DW_AT_high_pc,
                                                  DW_FORM_data4,
#else
                                                  DW_AT_high_pc,
                                                  DW_FORM_data8,
#endif
                                                  0,
                                                  0,
                                                  DWARF_ABBREV_LEXICAL_EMPTY_BLOCK,
                                                  DW_TAG_lexical_block,
                                                  0,
                                                  DW_AT_low_pc,
                                                  DW_FORM_addr,
#if PTR_SIZE == 4
                                                  DW_AT_high_pc,
                                                  DW_FORM_data4,
#else
                                                  DW_AT_high_pc,
                                                  DW_FORM_data8,
#endif
                                                  0,
                                                  0,
                                                  DWARF_ABBREV_SUBROUTINE_TYPE,
                                                  DW_TAG_subroutine_type,
                                                  1,
                                                  DW_AT_type,
                                                  DW_FORM_ref4,
                                                  DW_AT_sibling,
                                                  DW_FORM_ref4,
                                                  0,
                                                  0,
                                                  DWARF_ABBREV_SUBROUTINE_EMPTY_TYPE,
                                                  DW_TAG_subroutine_type,
                                                  0,
                                                  DW_AT_type,
                                                  DW_FORM_ref4,
                                                  0,
                                                  0,
                                                  DWARF_ABBREV_FORMAL_PARAMETER2,
                                                  DW_TAG_formal_parameter,
                                                  0,
                                                  DW_AT_type,
                                                  DW_FORM_ref4,
                                                  0,
                                                  0,
                                                  DWARF_ABBREV_COMPILE_UNIT_RANGES,
                                                  DW_TAG_compile_unit,
                                                  1,
                                                  DW_AT_producer,
                                                  DW_FORM_strp,
                                                  DW_AT_language,
                                                  DW_FORM_data1,
                                                  DW_AT_name,
                                                  DW_FORM_line_strp,
                                                  DW_AT_comp_dir,
                                                  DW_FORM_line_strp,
                                                  DW_AT_ranges,
                                                  DW_FORM_sec_offset,
                                                  DW_AT_stmt_list,
                                                  DW_FORM_sec_offset,
                                                  0,
                                                  0,
                                                  DWARF_ABBREV_VARIABLE_LOCAL_LOCLIST,
                                                  DW_TAG_variable,
                                                  0,
                                                  DW_AT_name,
                                                  DW_FORM_strp,
                                                  DW_AT_type,
                                                  DW_FORM_ref4,
                                                  DW_AT_location,
                                                  DW_FORM_sec_offset,
                                                  0,
                                                  0,
                                                  DWARF_ABBREV_FORMAL_PARAMETER_LOCLIST,
                                                  DW_TAG_formal_parameter,
                                                  0,
                                                  DW_AT_name,
                                                  DW_FORM_strp,
                                                  DW_AT_type,
                                                  DW_FORM_ref4,
                                                  DW_AT_location,
                                                  DW_FORM_sec_offset,
                                                  0,
                                                  0,
                                                  0};

static const unsigned char dwarf_line_opcodes[] = {0, 1, 1, 1, 1, 0, 0, 0, 1, 0, 0, 1};

/* ------------------------------------------------------------------------- */
/* debug state */

struct _tccdbg
{

  int last_line_num, new_file;
  int section_sym;

  int debug_next_type;

  struct _debug_hash
  {
    int debug_type;
    Sym *type;
  } *debug_hash;

  struct _debug_anon_hash
  {
    Sym *type;
    int n_debug_type;
    int *debug_type;
  } *debug_anon_hash;

  int n_debug_hash;
  int n_debug_anon_hash;

  struct _debug_info
  {
    int start;
    int end;
    int n_sym;
    struct debug_sym
    {
      int type;
      unsigned long value;
      int vreg;
      int size;
      char *str;
      Section *sec;
      int sym_index;
      int info;
      int file;
      int line;
    } *sym;
    struct _debug_info *child, *next, *last, *parent;
  } *debug_info, *debug_info_root;

  struct
  {
    int info;
    int abbrev;
    int line;
    int ranges;
    int str;
    int line_str;
  } dwarf_sym;

  /* Structure to track text sections for -ffunction-sections support */
  struct dwarf_text_section_struct
  {
    Section *section; /* The .text.funcname section */
    int sym_index;    /* Symbol for relocations */
  } *dwarf_text_sections;
  int n_dwarf_text_sections;
  int max_dwarf_text_sections;

  /* Structure to track set_address relocations in line program */
  struct dwarf_line_reloc_struct
  {
    int line_data_offset; /* Offset in line_data where relocation goes */
    int sym_index;        /* Section symbol for relocation */
    int addend;           /* Relocation addend (section offset) */
  } *dwarf_line_relocs;
  int n_dwarf_line_relocs;
  int max_dwarf_line_relocs;

  struct
  {
    int start;
    int dir_size;
    char **dir_table;
    int filename_size;
    struct dwarf_filename_struct
    {
      int dir_entry;
      char *name;
    } *filename_table;
    int line_size;
    int line_max_size;
    unsigned char *line_data;
    int cur_file;
    int last_file;
    int last_pc;
    int last_line;
    Section *cur_section; /* Currently active text section for line info */
  } dwarf_line;

  struct
  {
    int start;
    Sym *func;
    int line;
    int func_section_sym; /* Section symbol for current function (for -ffunction-sections) */
    int prologue_end; /* ind at the end of the current function's prologue, 0 before it */
    int loclists_header; /* 1 + offset of this unit's .debug_loclists header, 0 none yet */
    int base_type_used[N_DEFAULT_DEBUG];
  } dwarf_info;

  /* Call-frame information of the function being generated (.debug_frame).
   * The backend reports what its code does to SP and the saved registers;
   * this keeps the CFA rule those events imply -- `cfa_reg` + `cfa_off`, and
   * `sp_cfa` = CFA - SP, tracked also while the CFA hangs off the frame
   * pointer -- and buffers the DW_CFA program until tcc_debug_funcend writes
   * the FDE. */
  struct
  {
    unsigned char *ops;
    int len, cap;
    int active;
    int base; /* func_ind the rows count from */
    int pc;   /* address the last row is at */
    int cfa_reg, cfa_off, sp_cfa;
    struct
    {
      int cfa_reg, cfa_off, sp_cfa;
    } saved[4];
    int depth;
    int cie_done;
    unsigned long cie_offset;
  } cfi;

  /* test coverage */
  struct
  {
    unsigned long offset;
    unsigned long last_file_name;
    unsigned long last_func_name;
    int ind;
    int line;
  } tcov_data;
};

#define last_line_num s1->dState->last_line_num
#define new_file s1->dState->new_file
#define section_sym s1->dState->section_sym
#define debug_next_type s1->dState->debug_next_type
#define debug_hash s1->dState->debug_hash
#define debug_anon_hash s1->dState->debug_anon_hash
#define n_debug_hash s1->dState->n_debug_hash
#define n_debug_anon_hash s1->dState->n_debug_anon_hash
#define debug_info s1->dState->debug_info
#define debug_info_root s1->dState->debug_info_root
#define dwarf_sym s1->dState->dwarf_sym
#define dwarf_line s1->dState->dwarf_line
#define dwarf_info s1->dState->dwarf_info
#define dwarf_text_sections s1->dState->dwarf_text_sections
#define n_dwarf_text_sections s1->dState->n_dwarf_text_sections
#define max_dwarf_text_sections s1->dState->max_dwarf_text_sections
#define dwarf_line_relocs s1->dState->dwarf_line_relocs
#define n_dwarf_line_relocs s1->dState->n_dwarf_line_relocs
#define max_dwarf_line_relocs s1->dState->max_dwarf_line_relocs
#define tcov_data s1->dState->tcov_data

#define FDE_ENCODING (DW_EH_PE_udata4 | DW_EH_PE_signed | DW_EH_PE_pcrel)

/* ------------------------------------------------------------------------- */
static void put_stabs(TCCState *s1, const char *str, int type, int other, int desc, unsigned long value);

ST_FUNC void tcc_debug_new(TCCState *s1)
{
  int shf = 0;
  if (!s1->dState)
    s1->dState = tcc_mallocz(sizeof *s1->dState);

  /* Stabs removed — always use DWARF */
  if (!s1->dwarf)
    s1->dwarf = DEFAULT_DWARF_VERSION;

#ifdef CONFIG_TCC_BACKTRACE
  /* include stab info with standalone backtrace support */
  if (s1->do_debug && s1->output_type == TCC_OUTPUT_MEMORY)
    s1->do_backtrace = 1;
  if (s1->do_backtrace)
    shf = SHF_ALLOC; /* have debug data available at runtime */
#endif

  s1->dwlo = s1->nb_sections;
  dwarf_info_section = new_section(s1, ".debug_info", SHT_PROGBITS, shf);
  dwarf_abbrev_section = new_section(s1, ".debug_abbrev", SHT_PROGBITS, shf);
  dwarf_line_section = new_section(s1, ".debug_line", SHT_PROGBITS, shf);
  dwarf_aranges_section = new_section(s1, ".debug_aranges", SHT_PROGBITS, shf);
  dwarf_ranges_section = new_section(s1, ".debug_ranges", SHT_PROGBITS, shf);
#if defined TCC_TARGET_ARM_THUMB
  /* Inside [dwlo, dwhi): an FDE's pointer to its CIE is a DWARF-to-DWARF
   * offset, relocated like .debug_info's to .debug_abbrev. */
  dwarf_frame_section = new_section(s1, ".debug_frame", SHT_PROGBITS, shf);
  dwarf_frame_section->sh_addralign = 4;
#endif
  shf |= SHF_MERGE | SHF_STRINGS;
  dwarf_str_section = new_section(s1, ".debug_str", SHT_PROGBITS, shf);
  dwarf_str_section->sh_entsize = 1;
  dwarf_info_section->sh_addralign = dwarf_abbrev_section->sh_addralign = dwarf_line_section->sh_addralign =
      dwarf_aranges_section->sh_addralign = dwarf_ranges_section->sh_addralign = dwarf_str_section->sh_addralign = 1;
#if defined TCC_TARGET_ARM_THUMB
  if (s1->dwarf >= 5)
  {
    /* Plain data: not the string sections' merge flags. */
    s1->dwarf_loclists_section = new_section(s1, ".debug_loclists", SHT_PROGBITS, shf & ~(SHF_MERGE | SHF_STRINGS));
    s1->dwarf_loclists_section->sh_addralign = 1;
  }
#endif
  if (s1->dwarf >= 5)
  {
    dwarf_line_str_section = new_section(s1, ".debug_line_str", SHT_PROGBITS, shf);
    dwarf_line_str_section->sh_entsize = 1;
    dwarf_line_str_section->sh_addralign = 1;
  }
  s1->dwhi = s1->nb_sections;
}

/* put stab debug information — stabs removed, these are no-ops */
static void put_stabs(TCCState *s1, const char *str, int type, int other, int desc, unsigned long value)
{
  (void)s1;
  (void)str;
  (void)type;
  (void)other;
  (void)desc;
  (void)value;
}

static void put_stabs_r(TCCState *s1, const char *str, int type, int other, int desc, unsigned long value, Section *sec,
                        int sym_index)
{
  (void)s1;
  (void)str;
  (void)type;
  (void)other;
  (void)desc;
  (void)value;
  (void)sec;
  (void)sym_index;
}

static void put_stabn(TCCState *s1, int type, int other, int desc, int value)
{
  (void)s1;
  (void)type;
  (void)other;
  (void)desc;
  (void)value;
}

/* ------------------------------------------------------------------------- */
#define dwarf_data1(s, data) (*(uint8_t *)section_ptr_add((s), 1) = (data))
#define dwarf_data2(s, data) write16le(section_ptr_add((s), 2), (data))
#define dwarf_data4(s, data) write32le(section_ptr_add((s), 4), (data))
#define dwarf_data8(s, data) write64le(section_ptr_add((s), 8), (data))

static int dwarf_get_section_sym(Section *s)
{
  TCCState *s1 = s->s1;
  return put_elf_sym(symtab_section, 0, 0, ELFW(ST_INFO)(STB_LOCAL, STT_SECTION), 0, s->sh_num, NULL);
}

static void dwarf_reloc(Section *s, int sym, int rel)
{
  TCCState *s1 = s->s1;
  put_elf_reloca(symtab_section, s, s->data_offset, rel, sym, 0);
}

static void dwarf_string(Section *s, Section *dw, int sym, const char *str)
{
  TCCState *s1 = s->s1;
  int offset, len;
  char *ptr;

  len = strlen(str) + 1;
  offset = dw->data_offset;
  ptr = section_ptr_add(dw, len);
  memmove(ptr, str, len);
  put_elf_reloca(symtab_section, s, s->data_offset, R_DATA_32DW, sym, PTR_SIZE == 4 ? 0 : offset);
  dwarf_data4(s, PTR_SIZE == 4 ? offset : 0);
}

static void dwarf_strp(Section *s, const char *str)
{
  TCCState *s1 = s->s1;
  dwarf_string(s, dwarf_str_section, dwarf_sym.str, str);
}

static void dwarf_line_strp(Section *s, const char *str)
{
  TCCState *s1 = s->s1;
  dwarf_string(s, dwarf_line_str_section, dwarf_sym.line_str, str);
}

static void dwarf_line_op(TCCState *s1, unsigned char op)
{
  if (dwarf_line.line_size >= dwarf_line.line_max_size)
  {
    dwarf_line.line_max_size += 1024;
    dwarf_line.line_data = (unsigned char *)tcc_realloc(dwarf_line.line_data, dwarf_line.line_max_size);
  }
  dwarf_line.line_data[dwarf_line.line_size++] = op;
}

/* Register a text section for debug tracking (-ffunction-sections support).
 * Returns the symbol index for relocations to this section.
 */
static int dwarf_register_text_section(TCCState *s1, Section *sec)
{
  int i, sym_index;

  /* Check if already registered */
  for (i = 0; i < n_dwarf_text_sections; i++)
    if (dwarf_text_sections[i].section == sec)
      return dwarf_text_sections[i].sym_index;

  /* Create symbol for this section */
  sym_index = put_elf_sym(symtab_section, 0, 0, ELFW(ST_INFO)(STB_LOCAL, STT_SECTION), 0, sec->sh_num, NULL);

  /* Add to array */
  if (n_dwarf_text_sections >= max_dwarf_text_sections)
  {
    max_dwarf_text_sections += 16;
    dwarf_text_sections = (struct dwarf_text_section_struct *)tcc_realloc(
        dwarf_text_sections, max_dwarf_text_sections * sizeof(struct dwarf_text_section_struct));
  }
  dwarf_text_sections[n_dwarf_text_sections].section = sec;
  dwarf_text_sections[n_dwarf_text_sections].sym_index = sym_index;
  n_dwarf_text_sections++;

  return sym_index;
}

/* Record a relocation needed in the line program.
 * line_data_offset is the offset in line_data where the address placeholder is.
 * sym_index is the section symbol for the relocation.
 */
static void dwarf_add_line_reloc(TCCState *s1, int line_data_offset, int sym_index, int addend)
{
  if (n_dwarf_line_relocs >= max_dwarf_line_relocs)
  {
    max_dwarf_line_relocs += 16;
    dwarf_line_relocs = (struct dwarf_line_reloc_struct *)tcc_realloc(
        dwarf_line_relocs, max_dwarf_line_relocs * sizeof(struct dwarf_line_reloc_struct));
  }
  dwarf_line_relocs[n_dwarf_line_relocs].line_data_offset = line_data_offset;
  dwarf_line_relocs[n_dwarf_line_relocs].sym_index = sym_index;
  dwarf_line_relocs[n_dwarf_line_relocs].addend = addend;
  n_dwarf_line_relocs++;
}

static void dwarf_file(TCCState *s1)
{
  int i, j;
  char *filename;
  int index_offset = s1->dwarf < 5;

  if (!strcmp(file->filename, "<command line>"))
  {
    dwarf_line.cur_file = 1;
    return;
  }
  filename = strrchr(file->filename, '/');
  if (filename == NULL)
  {
    for (i = 1; i < dwarf_line.filename_size; i++)
      if (dwarf_line.filename_table[i].dir_entry == 0 && strcmp(dwarf_line.filename_table[i].name, file->filename) == 0)
      {
        dwarf_line.cur_file = i + index_offset;
        return;
      }
    i = -index_offset;
    filename = file->filename;
  }
  else
  {
    char *undo = filename;
    char *dir = file->filename;

    *filename++ = '\0';
    for (i = 0; i < dwarf_line.dir_size; i++)
      if (strcmp(dwarf_line.dir_table[i], dir) == 0)
      {
        for (j = 1; j < dwarf_line.filename_size; j++)
          if (dwarf_line.filename_table[j].dir_entry - index_offset == i &&
              strcmp(dwarf_line.filename_table[j].name, filename) == 0)
          {
            *undo = '/';
            dwarf_line.cur_file = j + index_offset;
            return;
          }
        break;
      }
    if (i == dwarf_line.dir_size)
    {
      dwarf_line.dir_size++;
      dwarf_line.dir_table = (char **)tcc_realloc(dwarf_line.dir_table, dwarf_line.dir_size * sizeof(char *));
      dwarf_line.dir_table[i] = tcc_strdup(dir);
    }
    *undo = '/';
  }
  dwarf_line.filename_table = (struct dwarf_filename_struct *)tcc_realloc(
      dwarf_line.filename_table, (dwarf_line.filename_size + 1) * sizeof(struct dwarf_filename_struct));
  dwarf_line.filename_table[dwarf_line.filename_size].dir_entry = i + index_offset;
  dwarf_line.filename_table[dwarf_line.filename_size].name = tcc_strdup(filename);
  dwarf_line.cur_file = dwarf_line.filename_size++ + index_offset;
  return;
}

static int dwarf_uleb128_size(unsigned long long value)
{
  int size = 0;

  do
  {
    value >>= 7;
    size++;
  } while (value != 0);
  return size;
}

static int dwarf_sleb128_size(long long value)
{
  int size = 0;
  long long end = value >> 63;
  unsigned char last = end & 0x40;
  unsigned char byte;

  do
  {
    byte = value & 0x7f;
    value >>= 7;
    size++;
  } while (value != end || (byte & 0x40) != last);
  return size;
}

static void dwarf_uleb128(Section *s, unsigned long long value)
{
  do
  {
    unsigned char byte = value & 0x7f;

    value >>= 7;
    dwarf_data1(s, byte | (value ? 0x80 : 0));
  } while (value != 0);
}

static void dwarf_sleb128(Section *s, long long value)
{
  int more;
  long long end = value >> 63;
  unsigned char last = end & 0x40;

  do
  {
    unsigned char byte = value & 0x7f;

    value >>= 7;
    more = value != end || (byte & 0x40) != last;
    dwarf_data1(s, byte | (0x80 * more));
  } while (more);
}

extern uint32_t pushed_registers;
extern int allocated_stack_size;

static void dwarf_uleb128_op(TCCState *s1, unsigned long long value)
{
  do
  {
    unsigned char byte = value & 0x7f;

    value >>= 7;
    dwarf_line_op(s1, byte | (value ? 0x80 : 0));
  } while (value != 0);
}

static void dwarf_sleb128_op(TCCState *s1, long long value)
{
  int more;
  long long end = value >> 63;
  unsigned char last = end & 0x40;

  do
  {
    unsigned char byte = value & 0x7f;

    value >>= 7;
    more = value != end || (byte & 0x40) != last;
    dwarf_line_op(s1, byte | (0x80 * more));
  } while (more);
}

#if TCC_EH_FRAME
ST_FUNC void tcc_eh_frame_start(TCCState *s1)
{
  if (!s1->unwind_tables)
    return;

#if defined TCC_TARGET_ARM_THUMB
  if (!s1->arm_extab_section)
    s1->arm_extab_section = new_section(s1, ".ARM.extab", SHT_PROGBITS, SHF_ALLOC);
  if (!s1->arm_exidx_section)
    s1->arm_exidx_section = new_section(s1, ".ARM.exidx", SHT_ARM_EXIDX, SHF_ALLOC);
  if (s1->arm_exidx_section)
  {
    s1->arm_exidx_section->sh_addralign = 4;
    s1->arm_exidx_section->sh_entsize = 8;
    s1->arm_exidx_section->link = text_section;
  }
  if (s1->arm_extab_section)
  {
    s1->arm_extab_section->sh_addralign = 4;
  }
#endif
  eh_frame_section = new_section(s1, ".eh_frame", SHT_PROGBITS, SHF_ALLOC);

  s1->eh_start = eh_frame_section->data_offset;
  dwarf_data4(eh_frame_section, 0);   // length
  dwarf_data4(eh_frame_section, 0);   // CIE ID
  dwarf_data1(eh_frame_section, 1);   // Version
  dwarf_data1(eh_frame_section, 'z'); // Augmentation String
  dwarf_data1(eh_frame_section, 'R');
  dwarf_data1(eh_frame_section, 0);
#if defined TCC_TARGET_I386
  dwarf_uleb128(eh_frame_section, 1);  // code_alignment_factor
  dwarf_sleb128(eh_frame_section, -4); // data_alignment_factor
  dwarf_uleb128(eh_frame_section, 8);  // return address column
  dwarf_uleb128(eh_frame_section, 1);  // Augmentation len
  dwarf_data1(eh_frame_section, FDE_ENCODING);
  dwarf_data1(eh_frame_section, DW_CFA_def_cfa);
  dwarf_uleb128(eh_frame_section, 4);               // r4 (esp)
  dwarf_uleb128(eh_frame_section, 4);               // ofs 4
  dwarf_data1(eh_frame_section, DW_CFA_offset + 8); // r8 (eip)
  dwarf_uleb128(eh_frame_section, 1);               // cfa-4
#elif defined TCC_TARGET_X86_64
  dwarf_uleb128(eh_frame_section, 1);  // code_alignment_factor
  dwarf_sleb128(eh_frame_section, -8); // data_alignment_factor
  dwarf_uleb128(eh_frame_section, 16); // return address column
  dwarf_uleb128(eh_frame_section, 1);  // Augmentation len
  dwarf_data1(eh_frame_section, FDE_ENCODING);
  dwarf_data1(eh_frame_section, DW_CFA_def_cfa);
  dwarf_uleb128(eh_frame_section, 7);                // r7 (rsp)
  dwarf_uleb128(eh_frame_section, 8);                // ofs 8
  dwarf_data1(eh_frame_section, DW_CFA_offset + 16); // r16 (rip)
  dwarf_uleb128(eh_frame_section, 1);                // cfa-8
#elif defined TCC_TARGET_ARM_THUMB
  dwarf_uleb128(eh_frame_section, 2);  // code_alignment_factor
  dwarf_sleb128(eh_frame_section, -4); // data_alignment_factor
  dwarf_uleb128(eh_frame_section, 14); // return address column
  dwarf_uleb128(eh_frame_section, 1);  // Augmentation len
  dwarf_data1(eh_frame_section, FDE_ENCODING);
  dwarf_data1(eh_frame_section, DW_CFA_def_cfa);
  dwarf_uleb128(eh_frame_section, 13); // r13 (sp)
  dwarf_uleb128(eh_frame_section, 0);  // ofs 0
#elif defined TCC_TARGET_ARM
  /* TODO: arm must be compiled with: -funwind-tables */
  /* arm also uses .ARM.extab and .ARM.exidx sections */
  dwarf_uleb128(eh_frame_section, 2);  // code_alignment_factor
  dwarf_sleb128(eh_frame_section, -4); // data_alignment_factor
  dwarf_uleb128(eh_frame_section, 14); // return address column
  dwarf_uleb128(eh_frame_section, 1);  // Augmentation len
  dwarf_data1(eh_frame_section, FDE_ENCODING);
  dwarf_data1(eh_frame_section, DW_CFA_def_cfa);
  dwarf_uleb128(eh_frame_section, 13); // r13 (sp)
  dwarf_uleb128(eh_frame_section, 0);  // ofs 0
#elif defined TCC_TARGET_ARM64
  dwarf_uleb128(eh_frame_section, 4);  // code_alignment_factor
  dwarf_sleb128(eh_frame_section, -8); // data_alignment_factor
  dwarf_uleb128(eh_frame_section, 30); // return address column
  dwarf_uleb128(eh_frame_section, 1);  // Augmentation len
  dwarf_data1(eh_frame_section, FDE_ENCODING);
  dwarf_data1(eh_frame_section, DW_CFA_def_cfa);
  dwarf_uleb128(eh_frame_section, 31); // x31 (sp)
  dwarf_uleb128(eh_frame_section, 0);  // ofs 0
#elif defined TCC_TARGET_RISCV64
  eh_frame_section->data[s1->eh_start + 8] = 3; // version = 3
  dwarf_uleb128(eh_frame_section, 1);           // code_alignment_factor
  dwarf_sleb128(eh_frame_section, -4);          // data_alignment_factor
  dwarf_uleb128(eh_frame_section, 1);           // return address column
  dwarf_uleb128(eh_frame_section, 1);           // Augmentation len
  dwarf_data1(eh_frame_section, FDE_ENCODING);
  dwarf_data1(eh_frame_section, DW_CFA_def_cfa);
  dwarf_uleb128(eh_frame_section, 2); // r2 (sp)
  dwarf_uleb128(eh_frame_section, 0); // ofs 0
#endif
  while ((eh_frame_section->data_offset - s1->eh_start) & 3)
    dwarf_data1(eh_frame_section, DW_CFA_nop);
  write32le(eh_frame_section->data + s1->eh_start, // length
            eh_frame_section->data_offset - s1->eh_start - 4);
}

#ifdef TCC_TARGET_X86_64
/* One FDE: every function has the same rbp frame, so only its place and size
 * vary. */
static void x86_64_fde(TCCState *s1, Section *sec, addr_t start, int size)
{
  const unsigned long fde_start = eh_frame_section->data_offset;
  dwarf_data4(eh_frame_section, 0);                             // length
  dwarf_data4(eh_frame_section, fde_start - s1->eh_start + 4); // CIE Pointer
  /* RELA: the function's offset is the addend, not the field's contents */
  put_elf_reloca(symtab_section, eh_frame_section, eh_frame_section->data_offset, R_X86_64_PC32,
                 dwarf_get_section_sym(sec), start);
  dwarf_data4(eh_frame_section, 0);    // PC Begin
  dwarf_data4(eh_frame_section, size); // PC Range
  dwarf_data1(eh_frame_section, 0);    // Augmentation Length
  dwarf_data1(eh_frame_section, DW_CFA_advance_loc + 1);
  dwarf_data1(eh_frame_section, DW_CFA_def_cfa_offset);
  dwarf_uleb128(eh_frame_section, 16);
  dwarf_data1(eh_frame_section, DW_CFA_offset + 6); // r6 (rbp)
  dwarf_uleb128(eh_frame_section, 2);               // cfa-16
  dwarf_data1(eh_frame_section, DW_CFA_advance_loc + 3);
  dwarf_data1(eh_frame_section, DW_CFA_def_cfa_register);
  dwarf_uleb128(eh_frame_section, 6); // r6 (rbp)
  dwarf_data1(eh_frame_section, DW_CFA_advance_loc4);
  dwarf_data4(eh_frame_section, size - 5);
  dwarf_data1(eh_frame_section, DW_CFA_def_cfa);
  dwarf_uleb128(eh_frame_section, 7); // r7 (rsp)
  dwarf_uleb128(eh_frame_section, 8); // ofs 8
  while ((eh_frame_section->data_offset - fde_start) & 3)
    dwarf_data1(eh_frame_section, DW_CFA_nop);
  write32le(eh_frame_section->data + fde_start, eh_frame_section->data_offset - fde_start - 4);
}

typedef struct
{
  int shndx;
  addr_t value, size;
} X86Fde;

static int x86_fde_cmp(const void *a, const void *b)
{
  const X86Fde *x = a, *y = b;
  if (x->shndx != y->shndx)
    return x->shndx < y->shndx ? -1 : 1;
  return x->value < y->value ? -1 : x->value > y->value;
}

/* The FDEs, from the function symbols as the TU leaves them.  Written as each
 * body was generated they went stale: late reopt erases a body and emits it
 * again, identical code folding drops one, gc_unreferenced_statics removes
 * one -- each moving the code after it -- and an FDE's place is a RELA addend
 * none of them adjusts.  GNU ld refuses the overlapping ranges
 * (.eh_frame_hdr).  A folded function shares its survivor's address: one FDE. */
static void x86_64_fdes(TCCState *s1)
{
  const int n = symtab_section->data_offset / sizeof(ElfW(Sym));
  X86Fde *v = tcc_malloc(sizeof(X86Fde) * (n ? n : 1));
  int k = 0;
  for (int i = 1; i < n; i++)
  {
    const ElfW(Sym) *e = (const ElfW(Sym) *)symtab_section->data + i;
    if (ELFW(ST_TYPE)(e->st_info) != STT_FUNC || e->st_size == 0 || e->st_shndx == SHN_UNDEF ||
        e->st_shndx >= s1->nb_sections || !s1->sections[e->st_shndx] ||
        !(s1->sections[e->st_shndx]->sh_flags & SHF_EXECINSTR))
      continue;
    v[k].shndx = e->st_shndx;
    v[k].value = e->st_value;
    v[k].size = e->st_size;
    k++;
  }
  tcc_qsort(v, k, sizeof(X86Fde), x86_fde_cmp);
  for (int i = 0; i < k; i++)
    if (i == 0 || v[i].shndx != v[i - 1].shndx || v[i].value >= v[i - 1].value + v[i - 1].size)
      x86_64_fde(s1, s1->sections[v[i].shndx], v[i].value, (int)v[i].size);
    else
      v[i] = v[i - 1]; /* inside the previous one (an alias): skip it */
  tcc_free(v);
}
#endif

static void tcc_debug_frame_end(TCCState *s1, int size)
{
  int eh_section_sym;
  unsigned long fde_start;

  if (!eh_frame_section)
    return;
#ifdef TCC_TARGET_X86_64
  return; /* x86_64_fdes, at the end of the TU */
#endif
  eh_section_sym = dwarf_get_section_sym(text_section);
  fde_start = eh_frame_section->data_offset;
  dwarf_data4(eh_frame_section, 0); // length
  dwarf_data4(eh_frame_section,
              fde_start - s1->eh_start + 4); // CIE Pointer
#if defined TCC_TARGET_I386
  dwarf_reloc(eh_frame_section, eh_section_sym, R_386_PC32);
#elif defined TCC_TARGET_X86_64
  /* RELA: the function's offset is the addend, not the field's contents
   * (as dwarf_string does for PTR_SIZE 8). */
  put_elf_reloca(symtab_section, eh_frame_section, eh_frame_section->data_offset, R_X86_64_PC32, eh_section_sym,
                 func_ind);
#elif defined TCC_TARGET_ARM
  dwarf_reloc(eh_frame_section, eh_section_sym, R_ARM_REL32);
#elif defined TCC_TARGET_ARM64
  dwarf_reloc(eh_frame_section, eh_section_sym, R_AARCH64_PREL32);
#elif defined TCC_TARGET_RISCV64
  dwarf_reloc(eh_frame_section, eh_section_sym, R_RISCV_32_PCREL);
#endif
  dwarf_data4(eh_frame_section, PTR_SIZE == 4 ? func_ind : 0); // PC Begin
  dwarf_data4(eh_frame_section, size);     // PC Range
  dwarf_data1(eh_frame_section, 0);        // Augmentation Length
#if defined TCC_TARGET_I386
  dwarf_data1(eh_frame_section, DW_CFA_advance_loc + 1);
  dwarf_data1(eh_frame_section, DW_CFA_def_cfa_offset);
  dwarf_uleb128(eh_frame_section, 8);
  dwarf_data1(eh_frame_section, DW_CFA_offset + 5); // r5 (ebp)
  dwarf_uleb128(eh_frame_section, 2);               // cfa-8
  dwarf_data1(eh_frame_section, DW_CFA_advance_loc + 2);
  dwarf_data1(eh_frame_section, DW_CFA_def_cfa_register);
  dwarf_uleb128(eh_frame_section, 5); // r5 (ebp)
  dwarf_data1(eh_frame_section, DW_CFA_advance_loc4);
  dwarf_data4(eh_frame_section, size - 5);
  dwarf_data1(eh_frame_section, DW_CFA_restore + 5); // r5 (ebp)
  dwarf_data1(eh_frame_section, DW_CFA_def_cfa);
  dwarf_uleb128(eh_frame_section, 4); // r4 (esp)
  dwarf_uleb128(eh_frame_section, 4); // ofs 4
#elif defined TCC_TARGET_X86_64
  dwarf_data1(eh_frame_section, DW_CFA_advance_loc + 1);
  dwarf_data1(eh_frame_section, DW_CFA_def_cfa_offset);
  dwarf_uleb128(eh_frame_section, 16);
  dwarf_data1(eh_frame_section, DW_CFA_offset + 6); // r6 (rbp)
  dwarf_uleb128(eh_frame_section, 2);               // cfa-16
  dwarf_data1(eh_frame_section, DW_CFA_advance_loc + 3);
  dwarf_data1(eh_frame_section, DW_CFA_def_cfa_register);
  dwarf_uleb128(eh_frame_section, 6); // r6 (rbp)
  dwarf_data1(eh_frame_section, DW_CFA_advance_loc4);
  dwarf_data4(eh_frame_section, size - 5);
  dwarf_data1(eh_frame_section, DW_CFA_def_cfa);
  dwarf_uleb128(eh_frame_section, 7); // r7 (rsp)
  dwarf_uleb128(eh_frame_section, 8); // ofs 8
#elif defined TCC_TARGET_ARM_THUMB
  {
    uint32_t mask = pushed_registers;
    int stack_size = allocated_stack_size;
    int uses_fp;
    int push_count;
    int push_bytes;
    int cfa_offset;

    if (mask & (1u << 15))
    {
      mask &= ~(1u << 15);
      mask |= (1u << 14);
    }

    uses_fp = (mask & (1u << 11)) != 0;
    push_count = dwarf_arm_thumb_count_bits(mask);
    push_bytes = push_count * 4;
    cfa_offset = push_bytes + (stack_size > 0 ? stack_size : 0);

    if (uses_fp)
    {
      dwarf_data1(eh_frame_section, DW_CFA_def_cfa_register);
      dwarf_uleb128(eh_frame_section, 11); // r11 (fp)
      dwarf_data1(eh_frame_section, DW_CFA_def_cfa_offset);
      dwarf_uleb128(eh_frame_section, push_bytes);
    }
    else
    {
      dwarf_data1(eh_frame_section, DW_CFA_def_cfa_offset);
      dwarf_uleb128(eh_frame_section, cfa_offset);
    }

    dwarf_arm_thumb_emit_offsets(eh_frame_section, mask);
  }
#elif defined TCC_TARGET_ARM
  /* TODO */
  dwarf_data1(eh_frame_section, DW_CFA_advance_loc + 2);
  dwarf_data1(eh_frame_section, DW_CFA_def_cfa_offset);
  dwarf_uleb128(eh_frame_section, 8);
  dwarf_data1(eh_frame_section, DW_CFA_offset + 14); // r14 (lr)
  dwarf_uleb128(eh_frame_section, 1);
  dwarf_data1(eh_frame_section, DW_CFA_offset + 11); // r11 (fp)
  dwarf_uleb128(eh_frame_section, 2);
  dwarf_data1(eh_frame_section, DW_CFA_advance_loc4);
  dwarf_data4(eh_frame_section, size / 2 - 5);
  dwarf_data1(eh_frame_section, DW_CFA_def_cfa_register);
  dwarf_uleb128(eh_frame_section, 11); // r11 (fp)
#elif defined TCC_TARGET_ARM64
  dwarf_data1(eh_frame_section, DW_CFA_advance_loc + 1);
  dwarf_data1(eh_frame_section, DW_CFA_def_cfa_offset);
  dwarf_uleb128(eh_frame_section, 224);
  dwarf_data1(eh_frame_section, DW_CFA_offset + 29); // x29 (fp)
  dwarf_uleb128(eh_frame_section, 28);               // cfa-224
  dwarf_data1(eh_frame_section, DW_CFA_offset + 30); // x30 (lr)
  dwarf_uleb128(eh_frame_section, 27);               // cfa-216
  dwarf_data1(eh_frame_section, DW_CFA_advance_loc + 3);
  dwarf_data1(eh_frame_section, DW_CFA_def_cfa_offset);
  dwarf_uleb128(eh_frame_section, 224 + ((-loc + 15) & ~15));
  dwarf_data1(eh_frame_section, DW_CFA_advance_loc4);
  dwarf_data4(eh_frame_section, size / 4 - 5);
  dwarf_data1(eh_frame_section, DW_CFA_restore + 30); // x30 (lr)
  dwarf_data1(eh_frame_section, DW_CFA_restore + 29); // x29 (fp)
  dwarf_data1(eh_frame_section, DW_CFA_def_cfa_offset);
  dwarf_uleb128(eh_frame_section, 0);
#elif defined TCC_TARGET_RISCV64
  dwarf_data1(eh_frame_section, DW_CFA_advance_loc + 4);
  dwarf_data1(eh_frame_section, DW_CFA_def_cfa_offset);
  dwarf_uleb128(eh_frame_section, 16); // ofs 16
  dwarf_data1(eh_frame_section, DW_CFA_advance_loc + 8);
  dwarf_data1(eh_frame_section, DW_CFA_offset + 1); // r1 (ra, lr)
  dwarf_uleb128(eh_frame_section, 2);               // cfa-8
  dwarf_data1(eh_frame_section, DW_CFA_offset + 8); // r8 (s0, fp)
  dwarf_uleb128(eh_frame_section, 4);               // cfa-16
  dwarf_data1(eh_frame_section, DW_CFA_advance_loc + 8);
  dwarf_data1(eh_frame_section, DW_CFA_def_cfa);
  dwarf_uleb128(eh_frame_section, 8); // r8 (s0, fp)
  dwarf_uleb128(eh_frame_section, 0); // ofs 0
  dwarf_data1(eh_frame_section, DW_CFA_advance_loc4);
  while (size >= 4 && read32le(cur_text_section->data + func_ind + size - 4) != 0x00008067)
    size -= 4;
  dwarf_data4(eh_frame_section, size - 36);
  dwarf_data1(eh_frame_section, DW_CFA_def_cfa);
  dwarf_uleb128(eh_frame_section, 2);  // r2 (r2, sp)
  dwarf_uleb128(eh_frame_section, 16); // ofs 16
  dwarf_data1(eh_frame_section, DW_CFA_advance_loc + 4);
  dwarf_data1(eh_frame_section, DW_CFA_restore + 1); // r1 (lr)
  dwarf_data1(eh_frame_section, DW_CFA_advance_loc + 4);
  dwarf_data1(eh_frame_section, DW_CFA_restore + 8); // r8 (s0, fp)
  dwarf_data1(eh_frame_section, DW_CFA_advance_loc + 4);
  dwarf_data1(eh_frame_section, DW_CFA_def_cfa_offset);
  dwarf_uleb128(eh_frame_section, 0); // ofs 0
#endif
#if defined TCC_TARGET_ARM_THUMB
  if (s1->arm_exidx_section && s1->arm_extab_section)
  {
    int text_sym = dwarf_get_section_sym(text_section);
    put_elf_reloc(symtab_section, s1->arm_exidx_section, s1->arm_exidx_section->data_offset, R_ARM_PREL31, text_sym);
    dwarf_data4(s1->arm_exidx_section, func_ind);
    arm_ehabi_emit_function_entry(s1);
  }
#endif
  while ((eh_frame_section->data_offset - fde_start) & 3)
    dwarf_data1(eh_frame_section, DW_CFA_nop);
  write32le(eh_frame_section->data + fde_start, // length
            eh_frame_section->data_offset - fde_start - 4);
}

ST_FUNC void tcc_eh_frame_end(TCCState *s1)
{
  if (!eh_frame_section)
    return;
#ifdef TCC_TARGET_X86_64
  x86_64_fdes(s1);
#endif
  dwarf_data4(eh_frame_section, 0);
}

struct eh_search_table
{
  uint32_t pc_offset;
  uint32_t fde_offset;
};

static int sort_eh_table(const void *a, const void *b)
{
  uint32_t pc1 = ((const struct eh_search_table *)a)->pc_offset;
  uint32_t pc2 = ((const struct eh_search_table *)b)->pc_offset;

  return pc1 < pc2 ? -1 : pc1 > pc2 ? 1 : 0;
}

ST_FUNC void tcc_eh_frame_hdr(TCCState *s1, int final)
{
  int count = 0, offset;
  unsigned long count_offset, tab_offset;
  unsigned char *ln, *end;
  unsigned int last_cie_offset = 0xffffffff;

  if (!eh_frame_section || !eh_frame_section->data_offset)
    return;
  if (final && !eh_frame_hdr_section)
    return;
  if (final == 0)
    eh_frame_hdr_section = new_section(s1, ".eh_frame_hdr", SHT_PROGBITS, SHF_ALLOC);
  eh_frame_hdr_section->data_offset = 0;
  dwarf_data1(eh_frame_hdr_section, 1); // Version
  // Pointer Encoding Format
  dwarf_data1(eh_frame_hdr_section, DW_EH_PE_sdata4 | DW_EH_PE_pcrel);
  // Count Encoding Format
  dwarf_data1(eh_frame_hdr_section, DW_EH_PE_udata4 | DW_EH_PE_absptr);
  // Table Encoding Format
  dwarf_data1(eh_frame_hdr_section, DW_EH_PE_sdata4 | DW_EH_PE_datarel);
  offset = eh_frame_section->sh_addr - eh_frame_hdr_section->sh_addr - eh_frame_hdr_section->data_offset;
  dwarf_data4(eh_frame_hdr_section, offset); // eh_frame_ptr
  // Count
  count_offset = eh_frame_hdr_section->data_offset;
  dwarf_data4(eh_frame_hdr_section, 0);
  tab_offset = eh_frame_hdr_section->data_offset;
  ln = eh_frame_section->data;
  end = eh_frame_section->data + eh_frame_section->data_offset;
  while (ln < end)
  {
    unsigned char *fde = ln, *rd = ln;
    unsigned int cie_offset, version, length = dwarf_read_4(rd, end);
    unsigned int pc_offset, fde_offset;

    if (length == 0)
      goto next;
    cie_offset = dwarf_read_4(rd, end);
    if (cie_offset == 0)
      goto next;
    if (cie_offset != last_cie_offset)
    {
      unsigned char *cie = rd - cie_offset + 4;

      if (cie < eh_frame_section->data)
        goto next;
      version = dwarf_read_1(cie, end);
      if ((version == 1 || version == 3) && dwarf_read_1(cie, end) == 'z' && // Augmentation String
          dwarf_read_1(cie, end) == 'R' && dwarf_read_1(cie, end) == 0)
      {
        dwarf_read_uleb128(&cie, end); // code_alignment_factor
        dwarf_read_sleb128(&cie, end); // data_alignment_factor
        dwarf_read_1(cie, end);        // return address column
        if (dwarf_read_uleb128(&cie, end) == 1 && dwarf_read_1(cie, end) == FDE_ENCODING)
        {
          last_cie_offset = cie_offset;
        }
        else
          goto next;
      }
      else
        goto next;
    }
    fde_offset = eh_frame_section->sh_addr + (fde - eh_frame_section->data) - eh_frame_hdr_section->sh_addr;
    pc_offset = dwarf_read_4(rd, end) + fde_offset + 8;
    /* Keep only the first FDE for a given PC start (e.g. crt1.o's _start
       instead of a duplicate emitted later by x86_64_fdes). */
    {
      int dup = 0;
      const struct eh_search_table *tab = (const struct eh_search_table *)(eh_frame_hdr_section->data + tab_offset);
      for (int j = 0; j < count; j++)
        if (tab[j].pc_offset == pc_offset)
        {
          dup = 1;
          break;
        }
      if (dup)
        goto next;
    }
    count++;
    dwarf_data4(eh_frame_hdr_section, pc_offset);
    dwarf_data4(eh_frame_hdr_section, fde_offset);
  next:
    ln += length + 4;
  }
  add32le(eh_frame_hdr_section->data + count_offset, count);
  tcc_qsort(eh_frame_hdr_section->data + tab_offset, count, sizeof(struct eh_search_table), sort_eh_table);
}
#endif

/* start of translation unit info */
ST_FUNC void tcc_debug_start(TCCState *s1)
{
  int i;
  char buf[512];
  char *filename;

  /* we might currently #include the <command-line> */
  filename = file->prev ? file->prev->filename : file->filename;

  /* an elf symbol of type STT_FILE must be put so that STB_LOCAL
     symbols can be safely used */
  put_elf_sym(symtab_section, 0, 0, ELFW(ST_INFO)(STB_LOCAL, STT_FILE), 0, SHN_ABS, filename);

  if (s1->do_debug)
  {

    new_file = last_line_num = 0;
    debug_next_type = N_DEFAULT_DEBUG;
    debug_hash = NULL;
    debug_anon_hash = NULL;
    n_debug_hash = 0;
    n_debug_anon_hash = 0;

    getcwd(buf, sizeof(buf));
#ifdef _WIN32
    normalize_slashes(buf);
#endif

    if (s1->dwarf)
    {
      int start_abbrev;
      unsigned char *ptr;
      char *undo;

      /* dwarf_abbrev */
      start_abbrev = dwarf_abbrev_section->data_offset;
      ptr = section_ptr_add(dwarf_abbrev_section, sizeof(dwarf_abbrev_init));
      memcpy(ptr, dwarf_abbrev_init, sizeof(dwarf_abbrev_init));

      if (s1->dwarf < 5)
      {
        while (*ptr)
        {
          ptr += 3;
          while (*ptr)
          {
            if (ptr[1] == DW_FORM_line_strp)
              ptr[1] = DW_FORM_strp;
            if (s1->dwarf < 4)
            {
              /* These are compatable for DW_TAG_compile_unit
                 DW_AT_stmt_list. */
              if (ptr[1] == DW_FORM_sec_offset)
                ptr[1] = DW_FORM_data4;
              /* This code uses only size < 0x80 so these are
                 compatible. */
              if (ptr[1] == DW_FORM_exprloc)
                ptr[1] = DW_FORM_block1;
            }
            ptr += 2;
          }
          ptr += 2;
        }
      }

      dwarf_sym.info = dwarf_get_section_sym(dwarf_info_section);
      dwarf_sym.abbrev = dwarf_get_section_sym(dwarf_abbrev_section);
      dwarf_sym.line = dwarf_get_section_sym(dwarf_line_section);
      dwarf_sym.ranges = dwarf_get_section_sym(dwarf_ranges_section);
      dwarf_sym.str = dwarf_get_section_sym(dwarf_str_section);
      if (tcc_state->dwarf >= 5)
        dwarf_sym.line_str = dwarf_get_section_sym(dwarf_line_str_section);
      else
      {
        dwarf_line_str_section = dwarf_str_section;
        dwarf_sym.line_str = dwarf_sym.str;
      }
      section_sym = dwarf_get_section_sym(text_section);

      /* dwarf_info */
      dwarf_info.start = dwarf_info_section->data_offset;
      dwarf_data4(dwarf_info_section, 0);         // size
      dwarf_data2(dwarf_info_section, s1->dwarf); // version
      if (s1->dwarf >= 5)
      {
        dwarf_data1(dwarf_info_section, DW_UT_compile); // unit type
        dwarf_data1(dwarf_info_section, PTR_SIZE);
        dwarf_reloc(dwarf_info_section, dwarf_sym.abbrev, R_DATA_32DW);
        dwarf_data4(dwarf_info_section, start_abbrev);
      }
      else
      {
        dwarf_reloc(dwarf_info_section, dwarf_sym.abbrev, R_DATA_32DW);
        dwarf_data4(dwarf_info_section, start_abbrev);
        dwarf_data1(dwarf_info_section, PTR_SIZE);
      }

      {
        int use_ranges = s1->function_sections;

        dwarf_data1(dwarf_info_section, use_ranges ? DWARF_ABBREV_COMPILE_UNIT_RANGES : DWARF_ABBREV_COMPILE_UNIT);
        dwarf_strp(dwarf_info_section, "tcc " TCC_VERSION);
        dwarf_data1(dwarf_info_section, s1->cversion == 201112 ? DW_LANG_C11 : DW_LANG_C99);
        dwarf_line_strp(dwarf_info_section, filename);
        dwarf_line_strp(dwarf_info_section, buf);
        if (use_ranges)
        {
          dwarf_reloc(dwarf_info_section, dwarf_sym.ranges, R_DATA_32DW);
          dwarf_data4(dwarf_info_section, dwarf_ranges_section->data_offset); // ranges
        }
        else
        {
          dwarf_reloc(dwarf_info_section, section_sym, R_DATA_PTR);
#if PTR_SIZE == 4
          dwarf_data4(dwarf_info_section, ind); // low pc
          dwarf_data4(dwarf_info_section, 0);   // high pc
#else
          dwarf_data8(dwarf_info_section, ind); // low pc
          dwarf_data8(dwarf_info_section, 0);   // high pc
#endif
        }
        dwarf_reloc(dwarf_info_section, dwarf_sym.line, R_DATA_32DW);
        dwarf_data4(dwarf_info_section,
                    dwarf_line_section->data_offset); // stmt_list
      }

      /* dwarf_line */
      dwarf_line.start = dwarf_line_section->data_offset;
      dwarf_data4(dwarf_line_section, 0);         // length
      dwarf_data2(dwarf_line_section, s1->dwarf); // version
      if (s1->dwarf >= 5)
      {
        dwarf_data1(dwarf_line_section, PTR_SIZE); // address size
        dwarf_data1(dwarf_line_section, 0);        // segment selector
      }
      dwarf_data4(dwarf_line_section, 0); // prologue Length
      dwarf_data1(dwarf_line_section, DWARF_MIN_INSTR_LEN);
      if (s1->dwarf >= 4)
        dwarf_data1(dwarf_line_section, 1); // maximum ops per instruction
      dwarf_data1(dwarf_line_section, 1);   // Initial value of 'is_stmt'
      dwarf_data1(dwarf_line_section, DWARF_LINE_BASE);
      dwarf_data1(dwarf_line_section, DWARF_LINE_RANGE);
      dwarf_data1(dwarf_line_section, DWARF_OPCODE_BASE);
      ptr = section_ptr_add(dwarf_line_section, sizeof(dwarf_line_opcodes));
      memcpy(ptr, dwarf_line_opcodes, sizeof(dwarf_line_opcodes));
      undo = strrchr(filename, '/');
      if (undo)
        *undo = 0;
      dwarf_line.dir_size = 1 + (undo != NULL);
      dwarf_line.dir_table = (char **)tcc_malloc(sizeof(char *) * dwarf_line.dir_size);
      dwarf_line.dir_table[0] = tcc_strdup(buf);
      if (undo)
        dwarf_line.dir_table[1] = tcc_strdup(filename);
      dwarf_line.filename_size = 2;
      dwarf_line.filename_table = (struct dwarf_filename_struct *)tcc_malloc(2 * sizeof(struct dwarf_filename_struct));
      dwarf_line.filename_table[0].dir_entry = 0;
      if (undo)
      {
        dwarf_line.filename_table[0].name = tcc_strdup(undo + 1);
        dwarf_line.filename_table[1].dir_entry = 1;
        dwarf_line.filename_table[1].name = tcc_strdup(undo + 1);
        *undo = '/';
      }
      else
      {
        dwarf_line.filename_table[0].name = tcc_strdup(filename);
        dwarf_line.filename_table[1].dir_entry = 0;
        dwarf_line.filename_table[1].name = tcc_strdup(filename);
      }
      dwarf_line.line_size = dwarf_line.line_max_size = 0;
      dwarf_line.line_data = NULL;
      dwarf_line.cur_file = 1;
      dwarf_line.last_file = 0;
      dwarf_line.last_pc = 0;
      dwarf_line.last_line = 1;
      dwarf_line.cur_section = NULL; /* Initialize current section lazily */

      /* Initialize text sections tracking */
      n_dwarf_text_sections = 0;
      max_dwarf_text_sections = 0;
      dwarf_text_sections = NULL;

      /* Initialize line program relocation tracking */
      n_dwarf_line_relocs = 0;
      max_dwarf_line_relocs = 0;
      dwarf_line_relocs = NULL;

      /* Defer registering text sections and emitting set_address until
       * the first line entry is produced. This avoids spurious ranges
       * for sections that are not part of this CU.
       */
      memset(&dwarf_info.base_type_used, 0, sizeof(dwarf_info.base_type_used));
    }
    else
    {
      /* file info: full path + filename */
      pstrcat(buf, sizeof(buf), "/");
      section_sym =
          put_elf_sym(symtab_section, 0, 0, ELFW(ST_INFO)(STB_LOCAL, STT_SECTION), 0, text_section->sh_num, NULL);
      put_stabs_r(s1, buf, N_SO, 0, 0, text_section->data_offset, text_section, section_sym);
      put_stabs_r(s1, filename, N_SO, 0, 0, text_section->data_offset, text_section, section_sym);
      for (i = 0; i < N_DEFAULT_DEBUG; i++)
        put_stabs(s1, default_debug[i].name, N_LSYM, 0, 0, 0);
    }
    /* we're currently 'including' the <command line> */
    tcc_debug_bincl(s1);
  }
}

/* put end of translation unit info */
ST_FUNC void tcc_debug_end(TCCState *s1)
{
  if (s1->dState && dwarf_info.loclists_header)
  {
    Section *ll = s1->dwarf_loclists_section;
    unsigned long at = dwarf_info.loclists_header - 1;
    write32le(ll->data + at, ll->data_offset - at - 4);
    dwarf_info.loclists_header = 0;
  }
  if (s1->dState)
  {
    tcc_free(s1->dState->cfi.ops);
    s1->dState->cfi.ops = NULL;
    s1->dState->cfi.len = s1->dState->cfi.cap = 0;
  }
  if (!s1->do_debug || debug_next_type == 0)
    return;

  if (debug_info_root)
    tcc_debug_funcend(s1, 0); /* free stuff in case of errors */

  if (s1->dwarf)
  {
    int i, j;
    int start_aranges;
    unsigned char *ptr;
    int text_size = text_section->data_offset;
    int use_ranges = s1->function_sections;

    /* dwarf_info */
    for (i = 0; i < n_debug_anon_hash; i++)
    {
      Sym *t = debug_anon_hash[i].type;
      int pos = dwarf_info_section->data_offset;

      dwarf_data1(dwarf_info_section,
                  IS_UNION(t->type.t) ? DWARF_ABBREV_UNION_EMPTY_TYPE : DWARF_ABBREV_STRUCTURE_EMPTY_TYPE);
      dwarf_strp(dwarf_info_section, (t->v & ~SYM_STRUCT) >= SYM_FIRST_ANOM ? "" : get_tok_str(t->v, NULL));
      dwarf_uleb128(dwarf_info_section, 0);
      dwarf_uleb128(dwarf_info_section, dwarf_line.cur_file);
      dwarf_uleb128(dwarf_info_section, file->line_num);
      for (j = 0; j < debug_anon_hash[i].n_debug_type; j++)
        write32le(dwarf_info_section->data + debug_anon_hash[i].debug_type[j], pos - dwarf_info.start);
      tcc_free(debug_anon_hash[i].debug_type);
    }
    tcc_free(debug_anon_hash);
    dwarf_data1(dwarf_info_section, 0);
    ptr = dwarf_info_section->data + dwarf_info.start;
    write32le(ptr, dwarf_info_section->data_offset - dwarf_info.start - 4);
    if (!use_ranges)
      write32le(ptr + 25 + (s1->dwarf >= 5) + PTR_SIZE, text_size);

    /* dwarf_aranges - generate entries for all text sections */
    start_aranges = dwarf_aranges_section->data_offset;
    dwarf_data4(dwarf_aranges_section, 0); // size
    dwarf_data2(dwarf_aranges_section, 2); // version
    dwarf_reloc(dwarf_aranges_section, dwarf_sym.info, R_DATA_32DW);
    dwarf_data4(dwarf_aranges_section, 0); // dwarf_info
#if PTR_SIZE == 4
    dwarf_data1(dwarf_aranges_section, 4); // address size
#else
    dwarf_data1(dwarf_aranges_section, 8); // address size
#endif
    dwarf_data1(dwarf_aranges_section, 0); // segment selector size
    dwarf_data4(dwarf_aranges_section, 0); // padding

    /* Emit address range for each registered text section */
    for (i = 0; i < n_dwarf_text_sections; i++)
    {
      Section *sec = dwarf_text_sections[i].section;
      int sec_sym = dwarf_text_sections[i].sym_index;
      int sec_size = sec->data_offset;

      if (sec_size > 0)
      {
        dwarf_reloc(dwarf_aranges_section, sec_sym, R_DATA_PTR);
#if PTR_SIZE == 4
        dwarf_data4(dwarf_aranges_section, 0);        // Begin (reloc fills this)
        dwarf_data4(dwarf_aranges_section, sec_size); // Size
#else
        dwarf_data8(dwarf_aranges_section, 0);        // Begin (reloc fills this)
        dwarf_data8(dwarf_aranges_section, sec_size); // Size
#endif
      }
    }

    /* Terminator entry */
#if PTR_SIZE == 4
    dwarf_data4(dwarf_aranges_section, 0); // End list
    dwarf_data4(dwarf_aranges_section, 0); // End list
#else
    dwarf_data8(dwarf_aranges_section, 0); // End list
    dwarf_data8(dwarf_aranges_section, 0); // End list
#endif
    ptr = dwarf_aranges_section->data + start_aranges;
    write32le(ptr, dwarf_aranges_section->data_offset - start_aranges - 4);

    /* dwarf_ranges - generate entries for all text sections when using ranges */
    if (use_ranges)
    {
      for (i = 0; i < n_dwarf_text_sections; i++)
      {
        Section *sec = dwarf_text_sections[i].section;
        int sec_sym = dwarf_text_sections[i].sym_index;
        int sec_size = sec->data_offset;

        if (sec_size > 0)
        {
          put_elf_reloca(symtab_section, dwarf_ranges_section, dwarf_ranges_section->data_offset, R_DATA_PTR, sec_sym,
                         0);
#if PTR_SIZE == 4
          dwarf_data4(dwarf_ranges_section, 0); // Begin (reloc fills this)
#if SHT_RELX == SHT_RELA
          put_elf_reloca(symtab_section, dwarf_ranges_section, dwarf_ranges_section->data_offset, R_DATA_PTR, sec_sym,
                         sec_size);
          dwarf_data4(dwarf_ranges_section, 0); // End (reloc + size)
#else
          put_elf_reloca(symtab_section, dwarf_ranges_section, dwarf_ranges_section->data_offset, R_DATA_PTR, sec_sym,
                         0);
          dwarf_data4(dwarf_ranges_section, sec_size); // End (reloc + size)
#endif
#else
          dwarf_data8(dwarf_ranges_section, 0); // Begin (reloc fills this)
#if SHT_RELX == SHT_RELA
          put_elf_reloca(symtab_section, dwarf_ranges_section, dwarf_ranges_section->data_offset, R_DATA_PTR, sec_sym,
                         sec_size);
          dwarf_data8(dwarf_ranges_section, 0); // End (reloc + size)
#else
          put_elf_reloca(symtab_section, dwarf_ranges_section, dwarf_ranges_section->data_offset, R_DATA_PTR, sec_sym,
                         0);
          dwarf_data8(dwarf_ranges_section, sec_size); // End (reloc + size)
#endif
#endif
        }
      }
      /* Terminator entry */
#if PTR_SIZE == 4
      dwarf_data4(dwarf_ranges_section, 0);
      dwarf_data4(dwarf_ranges_section, 0);
#else
      dwarf_data8(dwarf_ranges_section, 0);
      dwarf_data8(dwarf_ranges_section, 0);
#endif
    }

    /* dwarf_line */
    if (s1->dwarf >= 5)
    {
      dwarf_data1(dwarf_line_section, 1); /* col */
      dwarf_uleb128(dwarf_line_section, DW_LNCT_path);
      dwarf_uleb128(dwarf_line_section, DW_FORM_line_strp);
      dwarf_uleb128(dwarf_line_section, dwarf_line.dir_size);
      for (i = 0; i < dwarf_line.dir_size; i++)
        dwarf_line_strp(dwarf_line_section, dwarf_line.dir_table[i]);
      dwarf_data1(dwarf_line_section, 2); /* col */
      dwarf_uleb128(dwarf_line_section, DW_LNCT_path);
      dwarf_uleb128(dwarf_line_section, DW_FORM_line_strp);
      dwarf_uleb128(dwarf_line_section, DW_LNCT_directory_index);
      dwarf_uleb128(dwarf_line_section, DW_FORM_udata);
      dwarf_uleb128(dwarf_line_section, dwarf_line.filename_size);
      for (i = 0; i < dwarf_line.filename_size; i++)
      {
        dwarf_line_strp(dwarf_line_section, dwarf_line.filename_table[i].name);
        dwarf_uleb128(dwarf_line_section, dwarf_line.filename_table[i].dir_entry);
      }
    }
    else
    {
      int len;

      for (i = 0; i < dwarf_line.dir_size; i++)
      {
        len = strlen(dwarf_line.dir_table[i]) + 1;
        ptr = section_ptr_add(dwarf_line_section, len);
        memmove(ptr, dwarf_line.dir_table[i], len);
      }
      dwarf_data1(dwarf_line_section, 0); /* end dir */
      for (i = 0; i < dwarf_line.filename_size; i++)
      {
        len = strlen(dwarf_line.filename_table[i].name) + 1;
        ptr = section_ptr_add(dwarf_line_section, len);
        memmove(ptr, dwarf_line.filename_table[i].name, len);
        dwarf_uleb128(dwarf_line_section, dwarf_line.filename_table[i].dir_entry);
        dwarf_uleb128(dwarf_line_section, 0); /* time */
        dwarf_uleb128(dwarf_line_section, 0); /* size */
      }
      dwarf_data1(dwarf_line_section, 0); /* end file */
    }
    for (i = 0; i < dwarf_line.dir_size; i++)
      tcc_free(dwarf_line.dir_table[i]);
    tcc_free(dwarf_line.dir_table);
    for (i = 0; i < dwarf_line.filename_size; i++)
      tcc_free(dwarf_line.filename_table[i].name);
    tcc_free(dwarf_line.filename_table);

    dwarf_line_op(s1, 0);    // extended
    dwarf_uleb128_op(s1, 1); // extended size
    dwarf_line_op(s1, DW_LNE_end_sequence);
    i = (s1->dwarf >= 5) * 2;
    write32le(&dwarf_line_section->data[dwarf_line.start + 6 + i],
              dwarf_line_section->data_offset - dwarf_line.start - (10 + i));

    /* Copy line program data with relocations at recorded positions.
     * Process in segments between relocation points.
     */
    {
      int line_data_pos = 0; /* Current position in line_data */
      int reloc_idx = 0;     /* Current relocation index */
      int dest_base;         /* Base offset in dwarf_line_section */

      dest_base = dwarf_line_section->data_offset;
      ptr = section_ptr_add(dwarf_line_section, dwarf_line.line_size);

      while (line_data_pos < dwarf_line.line_size)
      {
        int next_reloc_pos;
        int copy_len;

        /* Find next relocation position, or end of data */
        if (reloc_idx < n_dwarf_line_relocs)
          next_reloc_pos = dwarf_line_relocs[reloc_idx].line_data_offset;
        else
          next_reloc_pos = dwarf_line.line_size;

        /* Copy data up to (but not including) the relocation position */
        copy_len = next_reloc_pos - line_data_pos;
        if (copy_len > 0)
        {
          memmove(ptr + line_data_pos, dwarf_line.line_data + line_data_pos, copy_len);
          line_data_pos += copy_len;
        }

        /* Emit relocation if we're at a relocation point */
        if (reloc_idx < n_dwarf_line_relocs && line_data_pos == dwarf_line_relocs[reloc_idx].line_data_offset)
        {
          put_elf_reloca(symtab_section, dwarf_line_section, dest_base + line_data_pos, R_DATA_PTR,
                         dwarf_line_relocs[reloc_idx].sym_index, dwarf_line_relocs[reloc_idx].addend);
          reloc_idx++;
        }
      }
    }

    tcc_free(dwarf_line.line_data);
    write32le(dwarf_line_section->data + dwarf_line.start, dwarf_line_section->data_offset - dwarf_line.start - 4);

    /* Free text sections tracking */
    tcc_free(dwarf_text_sections);
    dwarf_text_sections = NULL;
    n_dwarf_text_sections = 0;

    /* Free line relocs tracking */
    tcc_free(dwarf_line_relocs);
    dwarf_line_relocs = NULL;
    n_dwarf_line_relocs = 0;
  }
  else
  {
    put_stabs_r(s1, NULL, N_SO, 0, 0, text_section->data_offset, text_section, section_sym);
  }
  tcc_free(debug_hash);
  debug_next_type = 0;
}

static BufferedFile *put_new_file(TCCState *s1)
{
  BufferedFile *f = file;
  /* use upper file if from inline ":asm:" */
  if (f->filename[0] == ':')
    f = f->prev;
  if (f && new_file)
  {
    new_file = last_line_num = 0;
    if (s1->dwarf)
      dwarf_file(s1);
    else
      put_stabs_r(s1, f->filename, N_SOL, 0, 0, ind, text_section, section_sym);
  }
  return f;
}

/* put alternative filename */
ST_FUNC void tcc_debug_newfile(TCCState *s1)
{
  if (!s1->do_debug)
    return;
  if (s1->dwarf)
    dwarf_file(s1);
  new_file = 1;
}

/* begin of #include */
ST_FUNC void tcc_debug_bincl(TCCState *s1)
{
  if (!s1->do_debug)
    return;
  if (s1->dwarf)
    dwarf_file(s1);
  else
    put_stabs(s1, file->filename, N_BINCL, 0, 0, 0);
  new_file = 1;
}

/* end of #include */
ST_FUNC void tcc_debug_eincl(TCCState *s1)
{
  if (!s1->do_debug)
    return;
  if (s1->dwarf)
    dwarf_file(s1);
  else
    put_stabn(s1, N_EINCL, 0, 0, 0);
  new_file = 1;
}

/* Emit DW_LNE_set_address with relocation to current section.
 * This is called when entering a new text section for -ffunction-sections.
 */
static void dwarf_emit_set_address(TCCState *s1, Section *sec, int offset)
{
  int i, sec_sym;
  int reloc_offset;
  int reloc_addend;
  int data_addend;

  /* Use the section symbol for relocation without registering it for CU ranges */
  sec_sym = dwarf_get_section_sym(sec);

  /* Emit DW_LNE_set_address extended opcode:
   * 0x00 (extended opcode marker)
   * uleb128 length (1 + PTR_SIZE)
   * DW_LNE_set_address
   * address (PTR_SIZE bytes with relocation)
   */
  dwarf_line_op(s1, 0);               /* extended opcode */
  dwarf_uleb128_op(s1, 1 + PTR_SIZE); /* length */
  dwarf_line_op(s1, DW_LNE_set_address);

  /* Record the position in line_data where the relocation should be applied */
  reloc_offset = dwarf_line.line_size;
#if SHT_RELX == SHT_RELA
  reloc_addend = offset;
  data_addend = 0;
#else
  reloc_addend = 0;
  data_addend = offset;
#endif
  dwarf_add_line_reloc(s1, reloc_offset, sec_sym, reloc_addend);

  /* Store offset for REL; zero for RELA (reloc addend holds offset) */
  for (i = 0; i < PTR_SIZE; i++)
    dwarf_line_op(s1, (data_addend >> (i * 8)) & 0xff);

  /* Reset PC tracking since we just set an absolute address */
  dwarf_line.last_pc = offset;
  dwarf_line.cur_section = sec;
}

/* generate line number info */
/* Late-reopt compaction support (erase_text_range in tccgen.c): the DWARF
 * line program is buffered in dwarf_line.line_data until the flush in
 * tcc_debug_end, so the erase's walk over flushed reloc sections never
 * sees its DW_LNE_set_address anchors — leaving the first body's rows to
 * alias the re-emitted body once the section tail shifts down.  Patch the
 * buffered anchors here, mirroring the flushed-reloc rules: anchors past
 * the erased range shift down with the tail; anchors inside it belong to
 * the first compile and are retargeted to `tomb_sym` (a local SHN_ABS
 * symbol at 0xFF000000) with the intra-body offset preserved, so the dead
 * sequence stays monotone and never overlaps real addresses.  Rows that
 * follow an anchor advance by in-opcode deltas and ride along with it.
 * Finally, if the erased section is the line state's current section,
 * force a fresh set_address for the next row: a delta from the erased
 * body's last_pc would anchor the re-emitted code to stale offsets. */
ST_FUNC void tcc_debug_line_erase_range(TCCState *s1, Section *sec, addr_t start, addr_t size, addr_t shift,
                                        int tomb_sym)
{
  int i;
  ElfW(Sym) * syms;
  int num_syms;
  if (!s1->dwarf || !symtab_section || !symtab_section->data)
    return;
  syms = (ElfW(Sym) *)symtab_section->data;
  num_syms = symtab_section->data_offset / sizeof(ElfW(Sym));
  for (i = 0; i < n_dwarf_line_relocs; i++)
  {
    struct dwarf_line_reloc_struct *lr = &dwarf_line_relocs[i];
    addr_t a;
    if (lr->sym_index <= 0 || lr->sym_index >= num_syms)
      continue;
    if (syms[lr->sym_index].st_shndx != sec->sh_num ||
        ELFW(ST_TYPE)(syms[lr->sym_index].st_info) != STT_SECTION)
      continue;
#if SHT_RELX == SHT_RELA
    a = (addr_t)lr->addend;
    if (a >= start + size)
      lr->addend = a - shift;
    else if (a >= start)
    {
      lr->sym_index = tomb_sym;
      lr->addend = a - start;
    }
#else
    if (lr->line_data_offset + PTR_SIZE > dwarf_line.line_size)
      continue;
    a = read32le(dwarf_line.line_data + lr->line_data_offset);
    if (a >= start + size)
      write32le(dwarf_line.line_data + lr->line_data_offset, a - shift);
    else if (a >= start)
    {
      lr->sym_index = tomb_sym;
      write32le(dwarf_line.line_data + lr->line_data_offset, (uint32_t)(a - start));
    }
#endif
  }
  if (dwarf_line.cur_section == sec)
    dwarf_line.cur_section = NULL;
}

ST_FUNC void tcc_debug_line(TCCState *s1)
{
  BufferedFile *f;

  if (!s1->do_debug)
    return;
  /* In IR mode, line info is emitted during code generation via
   * tcc_debug_line_num */
  if (s1->ir)
    return;
  /* Check for valid executable section (allows -ffunction-sections) */
  if (!cur_text_section || nocode_wanted)
    return;
  if (!(cur_text_section->sh_flags & SHF_EXECINSTR))
    return;
  f = put_new_file(s1);
  if (!f)
    return;
  if (last_line_num == f->line_num)
    return;
  last_line_num = f->line_num;

  if (s1->dwarf)
  {
    /* Check if we switched to a different text section */
    if (dwarf_line.cur_section != cur_text_section)
    {
      /* Emit DW_LNE_set_address for new section */
      dwarf_emit_set_address(s1, cur_text_section, ind);
    }

    int len_pc = (ind - dwarf_line.last_pc) / DWARF_MIN_INSTR_LEN;
    int len_line = f->line_num - dwarf_line.last_line;
    int n = len_pc * DWARF_LINE_RANGE + len_line + DWARF_OPCODE_BASE - DWARF_LINE_BASE;

    if (dwarf_line.cur_file != dwarf_line.last_file)
    {
      dwarf_line.last_file = dwarf_line.cur_file;
      dwarf_line_op(s1, DW_LNS_set_file);
      dwarf_uleb128_op(s1, dwarf_line.cur_file);
    }

    /* Handle the case where both PC and line advance */
    if (len_pc > 0 && len_line >= DWARF_LINE_BASE && len_line < (DWARF_LINE_BASE + DWARF_LINE_RANGE) &&
        n >= DWARF_OPCODE_BASE && n <= 255)
    {
      dwarf_line_op(s1, n);
    }
    /* Handle cases where we need separate operations */
    else
    {
      /* Advance PC first if needed */
      if (len_pc > 0)
      {
        dwarf_line_op(s1, DW_LNS_advance_pc);
        dwarf_uleb128_op(s1, len_pc);
      }
      /* Then advance line if needed */
      if (len_line != 0)
      {
        dwarf_line_op(s1, DW_LNS_advance_line);
        dwarf_sleb128_op(s1, len_line);
      }
      /* Always emit copy to create a new line table entry */
      if (len_pc > 0 || len_line != 0)
      {
        dwarf_line_op(s1, DW_LNS_copy);
      }
    }
    dwarf_line.last_pc = ind;
    dwarf_line.last_line = f->line_num;
  }
  else
  {
    if (func_ind != -1)
    {
      put_stabn(s1, N_SLINE, 0, f->line_num, ind - func_ind);
    }
    else
    {
      /* from tcc_assemble */
      put_stabs_r(s1, NULL, N_SLINE, 0, f->line_num, ind, cur_text_section, section_sym);
    }
  }
}

/* generate line number info with explicit line number (for IR codegen) */
ST_FUNC void tcc_debug_line_num(TCCState *s1, int line_num)
{
  if (!s1->do_debug)
    return;
  /* Check for valid executable section (allows -ffunction-sections) */
  if (!cur_text_section || nocode_wanted)
    return;
  if (!(cur_text_section->sh_flags & SHF_EXECINSTR))
    return;
  if (line_num == 0)
    return;
  if (last_line_num == line_num)
    return;
  last_line_num = line_num;

  if (s1->dwarf)
  {
    /* Check if we switched to a different text section */
    if (dwarf_line.cur_section != cur_text_section)
    {
      /* Emit DW_LNE_set_address for new section */
      dwarf_emit_set_address(s1, cur_text_section, ind);
    }

    /* DWARF line info - same as tcc_debug_line but with explicit line_num */
    int len_pc = (ind - dwarf_line.last_pc) / DWARF_MIN_INSTR_LEN;
    int len_line = line_num - dwarf_line.last_line;
    int n = len_pc * DWARF_LINE_RANGE + len_line + DWARF_OPCODE_BASE - DWARF_LINE_BASE;

    /* Handle the case where both PC and line advance */
    if (len_pc > 0 && len_line >= DWARF_LINE_BASE && len_line < (DWARF_LINE_BASE + DWARF_LINE_RANGE) &&
        n >= DWARF_OPCODE_BASE && n <= 255)
    {
      dwarf_line_op(s1, n);
    }
    /* Handle cases where we need separate operations */
    else
    {
      /* Advance PC first if needed */
      if (len_pc > 0)
      {
        dwarf_line_op(s1, DW_LNS_advance_pc);
        dwarf_uleb128_op(s1, len_pc);
      }
      /* Then advance line if needed */
      if (len_line != 0)
      {
        dwarf_line_op(s1, DW_LNS_advance_line);
        dwarf_sleb128_op(s1, len_line);
      }
      /* Always emit copy to create a new line table entry */
      if (len_pc > 0 || len_line != 0)
      {
        dwarf_line_op(s1, DW_LNS_copy);
      }
    }
    dwarf_line.last_pc = ind;
    dwarf_line.last_line = line_num;
  }
  else
  {
    if (func_ind != -1)
    {
      put_stabn(s1, N_SLINE, 0, line_num, ind - func_ind);
    }
  }
}

static void tcc_debug_stabs(TCCState *s1, const char *str, int type, unsigned long value, Section *sec, int sym_index,
                            int info, int vreg, int size)
{
  struct debug_sym *s;

  if (debug_info)
  {
    debug_info->sym =
        (struct debug_sym *)tcc_realloc(debug_info->sym, sizeof(struct debug_sym) * (debug_info->n_sym + 1));
    s = debug_info->sym + debug_info->n_sym++;
    s->type = type;
    s->value = value;
    s->vreg = vreg;
    s->size = size;
    s->str = tcc_strdup(str);
    s->sec = sec;
    s->sym_index = sym_index;
    s->info = info;
    s->file = dwarf_line.cur_file;
    s->line = file->line_num;
  }
  else if (sec)
    put_stabs_r(s1, str, type, 0, 0, value, sec, sym_index);
  else
    put_stabs(s1, str, type, 0, 0, value);
}

static int dwarf_loc_reg_op_len(int regno)
{
  /* Negative register numbers are invalid in DWARF.  Treat them as
     contributing no bytes so the length stays consistent with what
     dwarf_emit_reg_op() actually emits for the same input (nothing). */
  if (regno < 0)
  {
#ifdef TCC_DWARF_STRICT
    tcc_error_noabort("invalid DWARF register %d", regno);
#endif
    return 0;
  }
  if (regno <= 31)
    return 1;
  return 1 + dwarf_uleb128_size((unsigned long long)regno);
}

static void dwarf_emit_reg_op(Section *sec, int regno)
{
  /* Emit nothing for an invalid (negative) register; see the length helper. */
  if (regno < 0)
  {
#ifdef TCC_DWARF_STRICT
    tcc_error_noabort("invalid DWARF register %d", regno);
#endif
    return;
  }
  if (regno <= 31)
  {
    dwarf_data1(sec, DW_OP_reg0 + regno);
    return;
  }
  dwarf_data1(sec, DW_OP_regx);
  dwarf_uleb128(sec, (unsigned long long)regno);
}

static int dwarf_reg_piece_size_for_sym(const struct debug_sym *s)
{
  int piece_size = 0;
  if (s && s->size > 0)
    piece_size = s->size / 2;
  if (piece_size <= 0)
    piece_size = (PTR_SIZE >= 8) ? 8 : 4;
  return piece_size;
}

static int dwarf_loc_regpair_len(int reg0, int reg1, int piece_size)
{
  return dwarf_loc_reg_op_len(reg0) + 1 + dwarf_uleb128_size((unsigned long long)piece_size) +
         dwarf_loc_reg_op_len(reg1) + 1 + dwarf_uleb128_size((unsigned long long)piece_size);
}

static void dwarf_emit_regpair_expr(Section *sec, int reg0, int reg1, int piece_size)
{
  dwarf_emit_reg_op(sec, reg0);
  dwarf_data1(sec, DW_OP_piece);
  dwarf_uleb128(sec, (unsigned long long)piece_size);
  dwarf_emit_reg_op(sec, reg1);
  dwarf_data1(sec, DW_OP_piece);
  dwarf_uleb128(sec, (unsigned long long)piece_size);
}

/* One DW_LLE_start_length entry: [lo, hi) of the current function, the value
 * in reg0 (and reg1, a pair of pieces). */
static void dwarf_loclist_entry(TCCState *s1, Section *ll, int lo, int hi, int reg0, int reg1, int piece_size)
{
  if (hi <= lo)
    return;
  dwarf_data1(ll, DW_LLE_start_length);
  dwarf_reloc(ll, dwarf_info.func_section_sym, R_DATA_PTR);
  dwarf_data4(ll, lo);
  dwarf_uleb128(ll, hi - lo);
  if (reg1 >= 0)
  {
    dwarf_uleb128(ll, dwarf_loc_regpair_len(reg0, reg1, piece_size));
    dwarf_emit_regpair_expr(ll, reg0, reg1, piece_size);
  }
  else
  {
    dwarf_uleb128(ll, dwarf_loc_reg_op_len(reg0));
    dwarf_emit_reg_op(ll, reg0);
  }
}

/* The code address of IR instruction `i`, or -1 where codegen left none. */
static int dwarf_code_of(TCCIRState *ir, uint32_t i)
{
  if (!ir->ir_to_code_mapping || i >= (uint32_t)ir->ir_to_code_mapping_size)
    return -1;
  return ir->ir_to_code_mapping[i] == 0xFFFFFFFFu ? -1 : (int)ir->ir_to_code_mapping[i];
}

/* A location list for a variable the allocator keeps in a register: the
 * register only over the interval it holds the value (a parameter, before
 * that, in the register it arrived in, through the prologue), nothing
 * elsewhere -- where a single DW_OP_reg would show whatever the register
 * holds later.  Returns 1 + the list's offset in .debug_loclists, 0 when no
 * list can be made (no code map, or an empty range). */
static unsigned long dwarf_loclist_for(TCCState *s1, const struct debug_sym *s, const IRLiveInterval *iv, int reg0,
                                       int reg1, int body)
{
  Section *ll = s1->dwarf_loclists_section;
  TCCIRState *ir = s1->ir;
  int piece_size = dwarf_reg_piece_size_for_sym(s);
  int body_lo, body_hi, entry_hi, start = -1;
  unsigned long off;
  if (!ll || !ir || !ir->ir_to_code_mapping)
    return 0;
  body_lo = dwarf_code_of(ir, iv->start);
  body_hi = dwarf_code_of(ir, iv->end + 1 < (uint32_t)ir->next_instruction_index ? iv->end + 1
                                                                                  : (uint32_t)ir->next_instruction_index);
  entry_hi = dwarf_info.prologue_end > func_ind ? dwarf_info.prologue_end : func_ind;
  if (body_lo < 0 || body_hi < 0)
    return 0;
  if (body_lo < entry_hi)
    body_lo = entry_hi;
  if (!body)
    body_hi = body_lo; /* only where it arrived: the prologue */
  if (body_hi <= body_lo && !(s->type == N_PSYM && iv->incoming_reg0 >= 0 && entry_hi > func_ind))
    return 0;
  if (!dwarf_info.loclists_header)
  {
    dwarf_info.loclists_header = ll->data_offset + 1;
    dwarf_data4(ll, 0); /* unit length, tcc_debug_end */
    dwarf_data1(ll, 5);
    dwarf_data1(ll, 0);
    dwarf_data1(ll, PTR_SIZE);
    dwarf_data1(ll, 0); /* segment selector size */
    dwarf_data4(ll, 0); /* offset entry count */
  }
  off = ll->data_offset;
  if (s->type == N_PSYM && iv->incoming_reg0 >= 0)
  {
    start = func_ind;
    dwarf_loclist_entry(s1, ll, start, entry_hi, iv->incoming_reg0, iv->incoming_reg1 >= 0 ? iv->incoming_reg1 : -1,
                        piece_size);
  }
  if (body)
    dwarf_loclist_entry(s1, ll, body_lo, body_hi, reg0, reg1 != PREG_NONE ? reg1 : -1, piece_size);
  dwarf_data1(ll, DW_LLE_end_of_list);
  return off + 1;
}

ST_FUNC void tcc_debug_stabn(TCCState *s1, int type, int value)
{
  if (!s1->do_debug)
    return;
  if (type == N_LBRAC)
  {
    struct _debug_info *info = (struct _debug_info *)tcc_mallocz(sizeof(*info));

    info->start = value;
    info->parent = debug_info;
    if (debug_info)
    {
      if (debug_info->child)
      {
        if (debug_info->child->last)
          debug_info->child->last->next = info;
        else
          debug_info->child->next = info;
        debug_info->child->last = info;
      }
      else
        debug_info->child = info;
    }
    else
      debug_info_root = info;
    debug_info = info;
  }
  else
  {
    debug_info->end = value;
    debug_info = debug_info->parent;
  }
}

static int tcc_debug_find(TCCState *s1, Sym *t, int dwarf)
{
  int i;

  if (!debug_info && dwarf && (t->type.t & VT_BTYPE) == VT_STRUCT && t->c == -1)
  {
    for (i = 0; i < n_debug_anon_hash; i++)
      if (t == debug_anon_hash[i].type)
        return 0;
    debug_anon_hash =
        (struct _debug_anon_hash *)tcc_realloc(debug_anon_hash, (n_debug_anon_hash + 1) * sizeof(*debug_anon_hash));
    debug_anon_hash[n_debug_anon_hash].n_debug_type = 0;
    debug_anon_hash[n_debug_anon_hash].debug_type = NULL;
    debug_anon_hash[n_debug_anon_hash++].type = t;
    return 0;
  }
  for (i = 0; i < n_debug_hash; i++)
    if (t == debug_hash[i].type)
      return debug_hash[i].debug_type;
  return -1;
}

static int tcc_get_dwarf_info(TCCState *s1, Sym *s);

static void tcc_debug_check_anon(TCCState *s1, Sym *t, int debug_type)
{
  int i;

  if (!debug_info && (t->type.t & VT_BTYPE) == VT_STRUCT && t->type.ref->c == -1)
    for (i = 0; i < n_debug_anon_hash; i++)
      if (t->type.ref == debug_anon_hash[i].type)
      {
        debug_anon_hash[i].debug_type =
            tcc_realloc(debug_anon_hash[i].debug_type, (debug_anon_hash[i].n_debug_type + 1) * sizeof(int));
        debug_anon_hash[i].debug_type[debug_anon_hash[i].n_debug_type++] = debug_type;
      }
}

ST_FUNC void tcc_debug_fix_anon(TCCState *s1, CType *t)
{
  int i, j, debug_type;

  if (!(s1->do_debug & 2) || !s1->dwarf || debug_info)
    return;

  if ((t->t & VT_BTYPE) == VT_STRUCT && t->ref->c != -1)
    for (i = 0; i < n_debug_anon_hash; i++)
      if (t->ref == debug_anon_hash[i].type)
      {
        Sym sym = {0};
        sym.type = *t;

        /* Trick to not hash this struct */
        debug_info = (struct _debug_info *)t;
        debug_type = tcc_get_dwarf_info(s1, &sym);
        debug_info = NULL;
        for (j = 0; j < debug_anon_hash[i].n_debug_type; j++)
          write32le(dwarf_info_section->data + debug_anon_hash[i].debug_type[j], debug_type - dwarf_info.start);
        tcc_free(debug_anon_hash[i].debug_type);
        n_debug_anon_hash--;
        for (; i < n_debug_anon_hash; i++)
          debug_anon_hash[i] = debug_anon_hash[i + 1];
      }
}

static int tcc_debug_add(TCCState *s1, Sym *t, int dwarf)
{
  int offset = dwarf ? dwarf_info_section->data_offset : ++debug_next_type;
  debug_hash = (struct _debug_hash *)tcc_realloc(debug_hash, (n_debug_hash + 1) * sizeof(*debug_hash));
  debug_hash[n_debug_hash].debug_type = offset;
  debug_hash[n_debug_hash++].type = t;
  return offset;
}

static void tcc_debug_remove(TCCState *s1, Sym *t)
{
  int i;

  for (i = 0; i < n_debug_hash; i++)
    if (t == debug_hash[i].type)
    {
      n_debug_hash--;
      for (; i < n_debug_hash; i++)
        debug_hash[i] = debug_hash[i + 1];
    }
}

#define STRUCT_NODEBUG(s)                                                                                              \
  (s->a.nodebug ||                                                                                                     \
   ((s->v & ~SYM_FIELD) >= SYM_FIRST_ANOM &&                                                                           \
    ((s->type.t & VT_BTYPE) == VT_BYTE || (s->type.t & VT_BTYPE) == VT_BOOL || (s->type.t & VT_BTYPE) == VT_SHORT ||   \
     (s->type.t & VT_BTYPE) == VT_INT || (s->type.t & VT_BTYPE) == VT_LLONG)))

static void tcc_get_debug_info(TCCState *s1, Sym *s, CString *result)
{
  int type;
  int n = 0;
  int debug_type = -1;
  Sym *t = s;
  CString str;

  for (;;)
  {
    type = t->type.t & ~(VT_STORAGE | VT_CONSTANT | VT_VOLATILE | VT_VLA);
    if ((type & VT_BTYPE) != VT_BYTE)
      type &= ~VT_DEFSIGN;
    if (type == VT_PTR || type == (VT_PTR | VT_ARRAY))
      n++, t = t->type.ref;
    else
      break;
  }
  if ((type & VT_BTYPE) == VT_STRUCT)
  {
    Sym *e = t;

    t = t->type.ref;
    debug_type = tcc_debug_find(s1, t, 0);
    if (debug_type == -1)
    {
      debug_type = tcc_debug_add(s1, t, 0);
      cstr_new(&str);
      cstr_printf(&str, "%s:T%d=%c%d", (t->v & ~SYM_STRUCT) >= SYM_FIRST_ANOM ? "" : get_tok_str(t->v, NULL),
                  debug_type, IS_UNION(t->type.t) ? 'u' : 's', (int)t->c);
      while (t->next)
      {
        int pos, size, align;

        t = t->next;
        if (STRUCT_NODEBUG(t))
          continue;
        cstr_printf(&str, "%s:", get_tok_str(t->v, NULL));
        tcc_get_debug_info(s1, t, &str);
        if (t->type.t & VT_BITFIELD)
        {
          pos = t->c * 8 + BIT_POS(t->type.t);
          size = BIT_SIZE(t->type.t);
        }
        else
        {
          pos = t->c * 8;
          size = type_size(&t->type, &align) * 8;
        }
        cstr_printf(&str, ",%d,%d;", pos, size);
      }
      cstr_printf(&str, ";");
      tcc_debug_stabs(s1, str.data, N_LSYM, 0, NULL, 0, 0, -1, 0);
      cstr_free(&str);
      if (debug_info)
        tcc_debug_remove(s1, e);
    }
  }
  else if (IS_ENUM(type))
  {
    Sym *e = t = t->type.ref;

    debug_type = tcc_debug_find(s1, t, 0);
    if (debug_type == -1)
    {
      debug_type = tcc_debug_add(s1, t, 0);
      cstr_new(&str);
      cstr_printf(&str, "%s:T%d=e", (t->v & ~SYM_STRUCT) >= SYM_FIRST_ANOM ? "" : get_tok_str(t->v, NULL), debug_type);
      while (t->next)
      {
        t = t->next;
        cstr_printf(&str, "%s:", (t->v & ~SYM_FIELD) >= SYM_FIRST_ANOM ? "" : get_tok_str(t->v, NULL));
        cstr_printf(&str, e->type.t & VT_UNSIGNED ? "%u," : "%d,", (int)sym_enum_val(t));
      }
      cstr_printf(&str, ";");
      tcc_debug_stabs(s1, str.data, N_LSYM, 0, NULL, 0, 0, -1, 0);
      cstr_free(&str);
      if (debug_info)
        tcc_debug_remove(s1, e);
    }
  }
  else if ((type & VT_BTYPE) != VT_FUNC)
  {
    type &= ~VT_STRUCT_MASK;
    for (debug_type = 1; debug_type <= N_DEFAULT_DEBUG; debug_type++)
      if (default_debug[debug_type - 1].type == type)
        break;
    if (debug_type > N_DEFAULT_DEBUG)
      return;
  }
  if (n > 0)
    cstr_printf(result, "%d=", ++debug_next_type);
  t = s;
  for (;;)
  {
    type = t->type.t & ~(VT_STORAGE | VT_CONSTANT | VT_VOLATILE | VT_VLA);
    if ((type & VT_BTYPE) != VT_BYTE)
      type &= ~VT_DEFSIGN;
    if (type == VT_PTR)
      cstr_printf(result, "%d=*", ++debug_next_type);
    else if (type == (VT_PTR | VT_ARRAY))
      cstr_printf(result, "%d=ar1;0;%lld;", ++debug_next_type, (long long)t->type.ref->c - 1);
    else if (type == VT_FUNC)
    {
      cstr_printf(result, "%d=f", ++debug_next_type);
      tcc_get_debug_info(s1, t->type.ref, result);
      return;
    }
    else
      break;
    t = t->type.ref;
  }
  cstr_printf(result, "%d", debug_type);
}

static int tcc_get_dwarf_info(TCCState *s1, Sym *s)
{
  int type;
  int debug_type = -1;
  Sym *e, *t = s;
  int i;
  int last_pos = -1;
  int retval;

  if (new_file)
    put_new_file(s1);
  for (;;)
  {
    type = t->type.t & ~(VT_STORAGE | VT_CONSTANT | VT_VOLATILE | VT_VLA);
    if ((type & VT_BTYPE) != VT_BYTE)
      type &= ~VT_DEFSIGN;
    if (type == VT_PTR || type == (VT_PTR | VT_ARRAY))
      t = t->type.ref;
    else
      break;
  }
  if ((type & VT_BTYPE) == VT_STRUCT)
  {
    t = t->type.ref;
    debug_type = tcc_debug_find(s1, t, 1);
    if (debug_type == -1)
    {
      int pos_sib = 0, i, *pos_type;

      debug_type = tcc_debug_add(s1, t, 1);
      e = t;
      i = 0;
      while (e->next)
      {
        e = e->next;
        if (STRUCT_NODEBUG(e))
          continue;
        i++;
      }
      pos_type = (int *)tcc_malloc(i * sizeof(int));
      dwarf_data1(dwarf_info_section, IS_UNION(t->type.t)
                                          ? t->next ? DWARF_ABBREV_UNION_TYPE : DWARF_ABBREV_UNION_EMPTY_TYPE
                                      : t->next ? DWARF_ABBREV_STRUCTURE_TYPE
                                                : DWARF_ABBREV_STRUCTURE_EMPTY_TYPE);
      dwarf_strp(dwarf_info_section, (t->v & ~SYM_STRUCT) >= SYM_FIRST_ANOM ? "" : get_tok_str(t->v, NULL));
      dwarf_uleb128(dwarf_info_section, t->c);
      dwarf_uleb128(dwarf_info_section, dwarf_line.cur_file);
      dwarf_uleb128(dwarf_info_section, file->line_num);
      if (t->next)
      {
        pos_sib = dwarf_info_section->data_offset;
        dwarf_data4(dwarf_info_section, 0);
      }
      e = t;
      i = 0;
      while (e->next)
      {
        e = e->next;
        if (STRUCT_NODEBUG(e))
          continue;
        dwarf_data1(dwarf_info_section, e->type.t & VT_BITFIELD ? DWARF_ABBREV_MEMBER_BF : DWARF_ABBREV_MEMBER);
        dwarf_strp(dwarf_info_section, get_tok_str(e->v, NULL));
        dwarf_uleb128(dwarf_info_section, dwarf_line.cur_file);
        dwarf_uleb128(dwarf_info_section, file->line_num);
        pos_type[i++] = dwarf_info_section->data_offset;
        dwarf_data4(dwarf_info_section, 0);
        if (e->type.t & VT_BITFIELD)
        {
          int pos = e->c * 8 + BIT_POS(e->type.t);
          int size = BIT_SIZE(e->type.t);

          dwarf_uleb128(dwarf_info_section, size);
          dwarf_uleb128(dwarf_info_section, pos);
        }
        else
          dwarf_uleb128(dwarf_info_section, e->c);
      }
      if (t->next)
      {
        dwarf_data1(dwarf_info_section, 0);
        write32le(dwarf_info_section->data + pos_sib, dwarf_info_section->data_offset - dwarf_info.start);
      }
      e = t;
      i = 0;
      while (e->next)
      {
        e = e->next;
        if (STRUCT_NODEBUG(e))
          continue;
        type = tcc_get_dwarf_info(s1, e);
        tcc_debug_check_anon(s1, e, pos_type[i]);
        write32le(dwarf_info_section->data + pos_type[i++], type - dwarf_info.start);
      }
      tcc_free(pos_type);
      if (debug_info)
        tcc_debug_remove(s1, t);
    }
  }
  else if (IS_ENUM(type))
  {
    t = t->type.ref;
    debug_type = tcc_debug_find(s1, t, 1);
    if (debug_type == -1)
    {
      int pos_sib, pos_type;
      Sym sym = {0};
      sym.type.t = VT_INT | (type & VT_UNSIGNED);

      pos_type = tcc_get_dwarf_info(s1, &sym);
      debug_type = tcc_debug_add(s1, t, 1);
      dwarf_data1(dwarf_info_section, DWARF_ABBREV_ENUMERATION_TYPE);
      dwarf_strp(dwarf_info_section, (t->v & ~SYM_STRUCT) >= SYM_FIRST_ANOM ? "" : get_tok_str(t->v, NULL));
      dwarf_data1(dwarf_info_section, type & VT_UNSIGNED ? DW_ATE_unsigned : DW_ATE_signed);
      dwarf_data1(dwarf_info_section, 4);
      dwarf_data4(dwarf_info_section, pos_type - dwarf_info.start);
      dwarf_uleb128(dwarf_info_section, dwarf_line.cur_file);
      dwarf_uleb128(dwarf_info_section, file->line_num);
      pos_sib = dwarf_info_section->data_offset;
      dwarf_data4(dwarf_info_section, 0);
      e = t;
      while (e->next)
      {
        e = e->next;
        dwarf_data1(dwarf_info_section,
                    type & VT_UNSIGNED ? DWARF_ABBREV_ENUMERATOR_UNSIGNED : DWARF_ABBREV_ENUMERATOR_SIGNED);
        dwarf_strp(dwarf_info_section, (e->v & ~SYM_FIELD) >= SYM_FIRST_ANOM ? "" : get_tok_str(e->v, NULL));
        if (type & VT_UNSIGNED)
          dwarf_uleb128(dwarf_info_section, sym_enum_val(e));
        else
          dwarf_sleb128(dwarf_info_section, sym_enum_val(e));
      }
      dwarf_data1(dwarf_info_section, 0);
      write32le(dwarf_info_section->data + pos_sib, dwarf_info_section->data_offset - dwarf_info.start);
      if (debug_info)
        tcc_debug_remove(s1, t);
    }
  }
  else if ((type & VT_BTYPE) != VT_FUNC)
  {
    type &= ~(VT_STRUCT_MASK | VT_COMPLEX);
    for (i = 1; i <= N_DEFAULT_DEBUG; i++)
      if (default_debug[i - 1].type == type)
        break;
    if (i > N_DEFAULT_DEBUG)
      return 0;
    debug_type = dwarf_info.base_type_used[i - 1];
    if (debug_type == 0)
    {
      char name[100];

      debug_type = dwarf_info_section->data_offset;
      dwarf_data1(dwarf_info_section, DWARF_ABBREV_BASE_TYPE);
      dwarf_uleb128(dwarf_info_section, default_debug[i - 1].size);
      dwarf_data1(dwarf_info_section, default_debug[i - 1].encoding);
      char *colon;

      strncpy(name, default_debug[i - 1].name, sizeof(name) - 1);
      name[sizeof(name) - 1] = 0;
      colon = (char *)strchr(name, ':');
      if (colon)
        *colon = 0;
      dwarf_strp(dwarf_info_section, name);
      dwarf_info.base_type_used[i - 1] = debug_type;
    }
  }
  retval = debug_type;
  e = NULL;
  t = s;
  for (;;)
  {
    type = t->type.t & ~(VT_STORAGE | VT_CONSTANT | VT_VOLATILE | VT_VLA);
    if ((type & VT_BTYPE) != VT_BYTE)
      type &= ~VT_DEFSIGN;
    if (type == VT_PTR)
    {
      i = dwarf_info_section->data_offset;
      if (retval == debug_type)
        retval = i;
      dwarf_data1(dwarf_info_section, DWARF_ABBREV_POINTER);
      dwarf_data1(dwarf_info_section, PTR_SIZE);
      if (last_pos != -1)
      {
        tcc_debug_check_anon(s1, e, last_pos);
        write32le(dwarf_info_section->data + last_pos, i - dwarf_info.start);
      }
      last_pos = dwarf_info_section->data_offset;
      e = t->type.ref;
      dwarf_data4(dwarf_info_section, 0);
    }
    else if (type == (VT_PTR | VT_ARRAY))
    {
      int sib_pos, sub_type;
#if LONG_SIZE == 4
      Sym sym = {0};
      sym.type.t = VT_LONG | VT_INT | VT_UNSIGNED;
#else
      Sym sym = {0};
      sym.type.t = VT_LLONG | VT_LONG | VT_UNSIGNED;
#endif

      sub_type = tcc_get_dwarf_info(s1, &sym);
      i = dwarf_info_section->data_offset;
      if (retval == debug_type)
        retval = i;
      dwarf_data1(dwarf_info_section, DWARF_ABBREV_ARRAY_TYPE);
      if (last_pos != -1)
      {
        tcc_debug_check_anon(s1, e, last_pos);
        write32le(dwarf_info_section->data + last_pos, i - dwarf_info.start);
      }
      last_pos = dwarf_info_section->data_offset;
      e = t->type.ref;
      dwarf_data4(dwarf_info_section, 0);
      sib_pos = dwarf_info_section->data_offset;
      dwarf_data4(dwarf_info_section, 0);
      for (;;)
      {
        dwarf_data1(dwarf_info_section, DWARF_ABBREV_SUBRANGE_TYPE);
        dwarf_data4(dwarf_info_section, sub_type - dwarf_info.start);
        dwarf_uleb128(dwarf_info_section, t->type.ref->c - 1);
        s = t->type.ref;
        type = s->type.t & ~(VT_STORAGE | VT_CONSTANT | VT_VOLATILE);
        if (type != (VT_PTR | VT_ARRAY))
          break;
        t = s;
      }
      dwarf_data1(dwarf_info_section, 0);
      write32le(dwarf_info_section->data + sib_pos, dwarf_info_section->data_offset - dwarf_info.start);
    }
    else if (type == VT_FUNC)
    {
      int sib_pos = 0, *pos_type;
      Sym *f;

      i = dwarf_info_section->data_offset;
      debug_type = tcc_get_dwarf_info(s1, t->type.ref);
      if (retval == debug_type)
        retval = i;
      dwarf_data1(dwarf_info_section,
                  sym_first(t->type.ref) ? DWARF_ABBREV_SUBROUTINE_TYPE : DWARF_ABBREV_SUBROUTINE_EMPTY_TYPE);
      if (last_pos != -1)
      {
        tcc_debug_check_anon(s1, e, last_pos);
        write32le(dwarf_info_section->data + last_pos, i - dwarf_info.start);
      }
      last_pos = dwarf_info_section->data_offset;
      e = t->type.ref;
      dwarf_data4(dwarf_info_section, 0);
      if (sym_first(t->type.ref))
      {
        sib_pos = dwarf_info_section->data_offset;
        dwarf_data4(dwarf_info_section, 0);
      }
      f = t->type.ref;
      sym_first(f); /* the loop steps from the type Sym to its parameters */
      i = 0;
      while (f->next)
      {
        f = f->next;
        i++;
      }
      pos_type = (int *)tcc_malloc(i * sizeof(int));
      f = t->type.ref;
      sym_first(f); /* the loop steps from the type Sym to its parameters */
      i = 0;
      while (f->next)
      {
        f = f->next;
        dwarf_data1(dwarf_info_section, DWARF_ABBREV_FORMAL_PARAMETER2);
        pos_type[i++] = dwarf_info_section->data_offset;
        dwarf_data4(dwarf_info_section, 0);
      }
      if (sym_first(t->type.ref))
      {
        dwarf_data1(dwarf_info_section, 0);
        write32le(dwarf_info_section->data + sib_pos, dwarf_info_section->data_offset - dwarf_info.start);
      }
      f = t->type.ref;
      sym_first(f); /* the loop steps from the type Sym to its parameters */
      i = 0;
      while (f->next)
      {
        f = f->next;
        type = tcc_get_dwarf_info(s1, f);
        tcc_debug_check_anon(s1, f, pos_type[i]);
        write32le(dwarf_info_section->data + pos_type[i++], type - dwarf_info.start);
      }
      tcc_free(pos_type);
    }
    else
    {
      if (last_pos != -1)
      {
        tcc_debug_check_anon(s1, e, last_pos);
        write32le(dwarf_info_section->data + last_pos, debug_type - dwarf_info.start);
      }
      break;
    }
    t = t->type.ref;
  }
  return retval;
}

static void tcc_debug_finish(TCCState *s1, struct _debug_info *cur)
{
  while (cur)
  {
    struct _debug_info *next = cur->next;
    int i;

    if (s1->dwarf)
    {

      for (i = cur->n_sym - 1; i >= 0; i--)
      {
        struct debug_sym *s = &cur->sym[i];

        unsigned long abbrev_at = dwarf_info_section->data_offset;
        dwarf_data1(dwarf_info_section, s->type == N_PSYM    ? DWARF_ABBREV_FORMAL_PARAMETER
                                        : s->type == N_GSYM  ? DWARF_ABBREV_VARIABLE_EXTERNAL
                                        : s->type == N_STSYM ? DWARF_ABBREV_VARIABLE_STATIC
                                                             : DWARF_ABBREV_VARIABLE_LOCAL);
        dwarf_strp(dwarf_info_section, s->str);
        if (s->type == N_GSYM || s->type == N_STSYM)
        {
          dwarf_uleb128(dwarf_info_section, s->file);
          dwarf_uleb128(dwarf_info_section, s->line);
        }
        dwarf_data4(dwarf_info_section, s->info - dwarf_info.start);
        if (s->type == N_GSYM || s->type == N_STSYM)
        {
          /* global/static */
          if (s->type == N_GSYM)
            dwarf_data1(dwarf_info_section, 1);
          dwarf_data1(dwarf_info_section, PTR_SIZE + 1);
          dwarf_data1(dwarf_info_section, DW_OP_addr);
          if (s->type == N_STSYM)
            dwarf_reloc(dwarf_info_section, section_sym, R_DATA_PTR);
#if PTR_SIZE == 4
          dwarf_data4(dwarf_info_section, s->value);
#else
          dwarf_data8(dwarf_info_section, s->value);
#endif
        }
        else
        {
          /* param/local */
          int use_reg_location = 0;
          int reg0 = PREG_NONE;
          int reg1 = PREG_NONE;
          long long fb_offset = (long long)s->value;
          /* Where the value is nowhere tcc can name, the location is empty: a
           * debugger reports it optimised out instead of reading old bytes. */
          int has_location = 1;
          IRLiveInterval *list_interval = NULL; /* allocated register: a location list */
          int list_body = 1;                    /* 0: a parameter only in its incoming register */

          if (s1->ir && s->vreg < 0 && s->type != N_PSYM)
          {
            /* A memory local keeps its frontend offset (-g turns frame relayout
             * off) -- as long as its slot is still in use at all. */
            has_location = tcc_ir_frame_range_referenced(s1->ir, (int)fb_offset, s->size > 0 ? s->size : 1);
          }
          if (s1->ir && s->vreg >= 0)
          {
            IRLiveInterval *interval = tcc_ir_get_live_interval(s1->ir, s->vreg);
            if (!interval)
              has_location = 0;
            else
            {
              int r0 = interval->allocation.r0;
              int r1 = interval->allocation.r1;
              int r0_spilled = (r0 != PREG_NONE) && (r0 & PREG_SPILLED);
              int r1_spilled = (r1 != PREG_NONE) && (r1 & PREG_SPILLED);

              if (interval->allocation.offset != 0)
                fb_offset = interval->allocation.offset;

              if (r0 != PREG_NONE && !r0_spilled)
              {
                reg0 = r0;
                reg1 = r1_spilled ? PREG_NONE : r1;
                use_reg_location = 1;
                list_interval = interval;
              }
              else if (r0 == PREG_NONE && r1 != PREG_NONE && !r1_spilled)
              {
                reg0 = r1;
                reg1 = PREG_NONE;
                use_reg_location = 1;
              }
              else if (r0 == PREG_NONE && interval->incoming_reg0 >= 0)
              {
                reg0 = interval->incoming_reg0;
                reg1 = interval->incoming_reg1;
                use_reg_location = 1;
                list_interval = interval;
                list_body = 0;
              }
              else if (interval->allocation.offset == 0)
              {
                /* No register, no spill slot: the allocator never placed it,
                 * and the frontend offset it was born with is someone else's. */
                has_location = 0;
              }
            }
          }

          unsigned long list = 0;
          if (has_location && list_interval && s1->dwarf >= 5)
            list = dwarf_loclist_for(s1, s, list_interval, reg0, reg1, list_body);

          if (list)
          {
            dwarf_info_section->data[abbrev_at] =
                s->type == N_PSYM ? DWARF_ABBREV_FORMAL_PARAMETER_LOCLIST : DWARF_ABBREV_VARIABLE_LOCAL_LOCLIST;
            dwarf_reloc(dwarf_info_section, dwarf_get_section_sym(s1->dwarf_loclists_section), R_DATA_32DW);
            dwarf_data4(dwarf_info_section, list - 1);
          }
          else if (!has_location)
          {
            dwarf_data1(dwarf_info_section, 0);
          }
          else if (use_reg_location && reg0 != PREG_NONE)
          {
            if (reg1 != PREG_NONE && reg1 >= 0)
            {
              int piece_size = dwarf_reg_piece_size_for_sym(s);
              int expr_len = dwarf_loc_regpair_len(reg0, reg1, piece_size);
              dwarf_data1(dwarf_info_section, expr_len);
              dwarf_emit_regpair_expr(dwarf_info_section, reg0, reg1, piece_size);
            }
            else
            {
              int expr_len = dwarf_loc_reg_op_len(reg0);
              dwarf_data1(dwarf_info_section, expr_len);
              dwarf_emit_reg_op(dwarf_info_section, reg0);
            }
          }
          else
          {
            dwarf_data1(dwarf_info_section, dwarf_sleb128_size(fb_offset) + 1);
            dwarf_data1(dwarf_info_section, DW_OP_fbreg);
            dwarf_sleb128(dwarf_info_section, fb_offset);
          }
        }
        tcc_free(s->str);
      }
      tcc_free(cur->sym);
      dwarf_data1(dwarf_info_section, cur->child ? DWARF_ABBREV_LEXICAL_BLOCK : DWARF_ABBREV_LEXICAL_EMPTY_BLOCK);
      /* Use the function's section symbol (for -ffunction-sections support) */
      dwarf_reloc(dwarf_info_section, dwarf_info.func_section_sym, R_DATA_PTR);
#if PTR_SIZE == 4
      dwarf_data4(dwarf_info_section, func_ind + cur->start);
      dwarf_data4(dwarf_info_section, cur->end - cur->start);
#else
      dwarf_data8(dwarf_info_section, func_ind + cur->start);
      dwarf_data8(dwarf_info_section, cur->end - cur->start);
#endif
      tcc_debug_finish(s1, cur->child);
      if (cur->child)
        dwarf_data1(dwarf_info_section, 0);
    }
    else
    {
      for (i = 0; i < cur->n_sym; i++)
      {
        struct debug_sym *s = &cur->sym[i];

        if (s->sec)
          put_stabs_r(s1, s->str, s->type, 0, 0, s->value, s->sec, s->sym_index);
        else
          put_stabs(s1, s->str, s->type, 0, 0, s->value);
        tcc_free(s->str);
      }
      tcc_free(cur->sym);
      put_stabn(s1, N_LBRAC, 0, 0, cur->start);
      tcc_debug_finish(s1, cur->child);
      put_stabn(s1, N_RBRAC, 0, 0, cur->end);
    }
    tcc_free(cur);
    cur = next;
  }
}

ST_FUNC void tcc_add_debug_info(TCCState *s1, int param, Sym *s, Sym *e)
{
  CString debug_str;

  if (!(s1->do_debug & 2))
    return;

  cstr_new(&debug_str);
  for (; s != e; s = s->prev)
  {
    if (!s->v || (((s->r & VT_VALMASK) != VT_LOCAL) && ((s->r & VT_VALMASK) != VT_LLOCAL) && !(s->r & VT_PARAM)))
      continue;
    if (s1->dwarf)
    {
      int align = 0;
      int sz = type_size(&s->type, &align);
      if (sz < 0)
        sz = 0;
      tcc_debug_stabs(s1, get_tok_str(s->v, NULL), param ? N_PSYM : N_LSYM, s->c, NULL, 0, tcc_get_dwarf_info(s1, s),
                      s->vreg, sz);
    }
    else
    {
      cstr_reset(&debug_str);
      cstr_printf(&debug_str, "%s:%s", get_tok_str(s->v, NULL), param ? "p" : "");
      tcc_get_debug_info(s1, s, &debug_str);
      tcc_debug_stabs(s1, debug_str.data, param ? N_PSYM : N_LSYM, s->c, NULL, 0, 0, s->vreg, 0);
    }
  }
  cstr_free(&debug_str);
}

/* Save debug state before compiling nested functions */
ST_FUNC void tcc_debug_save_state(TCCState *s1, void **saved_info, void **saved_root)
{
  if (!s1->dState)
  {
    *saved_info = NULL;
    *saved_root = NULL;
    return;
  }
  *saved_info = (void *)debug_info;
  *saved_root = (void *)debug_info_root;
}

/* Restore debug state after compiling nested functions */
ST_FUNC void tcc_debug_restore_state(TCCState *s1, void *saved_info, void *saved_root)
{
  if (!s1->dState)
    return;
  debug_info = (struct _debug_info *)saved_info;
  debug_info_root = (struct _debug_info *)saved_root;
}

/* put function symbol */
/* ---- Call-frame information (.debug_frame) ---------------------------
 *
 * Thumb only: the backend calls these as it emits a prologue, an epilogue,
 * a tail call's frame teardown or an SP adjustment, and tcc_debug_funcend
 * writes the FDE.  One CIE per object: CFA = SP on entry, return address in
 * LR (r14), code alignment 2 (Thumb halfwords), data alignment -4. */

#define cfi s1->dState->cfi

static int cfi_on(TCCState *s1)
{
  return s1->do_debug && s1->dwarf && dwarf_frame_section && s1->dState && cfi.active;
}

static void cfi_byte(TCCState *s1, int b)
{
  if (cfi.len == cfi.cap)
  {
    cfi.cap = cfi.cap ? cfi.cap * 2 : 64;
    cfi.ops = tcc_realloc(cfi.ops, cfi.cap);
  }
  cfi.ops[cfi.len++] = (unsigned char)b;
}

static void cfi_uleb(TCCState *s1, unsigned long v)
{
  do
  {
    int b = v & 0x7f;
    v >>= 7;
    cfi_byte(s1, b | (v ? 0x80 : 0));
  } while (v);
}

/* A row at the current address: advance the location to `ind`. */
static void cfi_advance(TCCState *s1)
{
  int delta = (ind - cfi.pc) / 2;
  if (delta <= 0)
    return;
  if (delta < 0x40)
    cfi_byte(s1, DW_CFA_advance_loc | delta);
  else if (delta < 0x100)
  {
    cfi_byte(s1, DW_CFA_advance_loc1);
    cfi_byte(s1, delta);
  }
  else if (delta < 0x10000)
  {
    cfi_byte(s1, DW_CFA_advance_loc2);
    cfi_byte(s1, delta & 0xff);
    cfi_byte(s1, delta >> 8);
  }
  else
  {
    cfi_byte(s1, DW_CFA_advance_loc4);
    cfi_byte(s1, delta & 0xff);
    cfi_byte(s1, (delta >> 8) & 0xff);
    cfi_byte(s1, (delta >> 16) & 0xff);
    cfi_byte(s1, (delta >> 24) & 0xff);
  }
  cfi.pc += delta * 2;
}

static void cfi_def_cfa_offset(TCCState *s1)
{
  cfi_byte(s1, DW_CFA_def_cfa_offset);
  cfi_uleb(s1, cfi.cfa_off);
}

/* A register the unwinder restores: r4-r11 and LR. r0-r3 and r12 pushed for
 * alignment or as scratch hold nothing the caller needs back. */
static int cfi_callee_saved(int reg)
{
  return (reg >= 4 && reg <= 11) || reg == 14;
}

ST_FUNC void tcc_debug_cfi_sp_moved(TCCState *s1, int delta)
{
  if (!cfi_on(s1) || !delta)
    return;
  cfi.sp_cfa -= delta;
  if (cfi.cfa_reg != 13)
    return; /* the CFA hangs off the frame pointer: SP is free to move */
  cfi_advance(s1);
  cfi.cfa_off = cfi.sp_cfa;
  cfi_def_cfa_offset(s1);
}

ST_FUNC void tcc_debug_cfi_push(TCCState *s1, unsigned mask)
{
  int reg, k = 0, n = __builtin_popcount(mask & 0xffff);
  if (!cfi_on(s1) || !n)
    return;
  cfi_advance(s1);
  cfi.sp_cfa += 4 * n;
  if (cfi.cfa_reg == 13)
  {
    cfi.cfa_off = cfi.sp_cfa;
    cfi_def_cfa_offset(s1);
  }
  /* PUSH stores the lowest register at the lowest address, the new SP. */
  for (reg = 0; reg < 16; reg++)
  {
    if (!(mask & (1u << reg)))
      continue;
    if (cfi_callee_saved(reg))
    {
      cfi_byte(s1, DW_CFA_offset | reg);
      cfi_uleb(s1, (cfi.sp_cfa - 4 * k) / 4);
    }
    k++;
  }
}

ST_FUNC void tcc_debug_cfi_pop(TCCState *s1, unsigned mask)
{
  int reg, n = __builtin_popcount(mask & 0xffff);
  if (!cfi_on(s1) || !n)
    return;
  cfi_advance(s1);
  cfi.sp_cfa -= 4 * n;
  for (reg = 0; reg < 16; reg++)
    if ((mask & (1u << reg)) && cfi_callee_saved(reg))
      cfi_byte(s1, DW_CFA_restore | reg);
  if (cfi.cfa_reg == 13)
  {
    cfi.cfa_off = cfi.sp_cfa;
    cfi_def_cfa_offset(s1);
  }
}

/* The CFA is computed from `reg` from here on, which holds SP's value now:
 * r7 after the prologue's `add r7, sp, #0`; r13 again after the epilogue's
 * `mov sp, r7`. */
ST_FUNC void tcc_debug_cfi_frame_pointer(TCCState *s1, int reg)
{
  if (!cfi_on(s1))
    return;
  cfi_advance(s1);
  if (reg == 13 && cfi.cfa_reg != 13)
    cfi.sp_cfa = cfi.cfa_off;
  cfi.cfa_reg = reg;
  cfi.cfa_off = cfi.sp_cfa;
  cfi_byte(s1, DW_CFA_def_cfa);
  cfi_uleb(s1, reg);
  cfi_uleb(s1, cfi.cfa_off);
}

/* Around code that leaves the function (a tail call's teardown, a noreturn
 * call's own frame): what follows it runs with the body's frame again. */
ST_FUNC void tcc_debug_cfi_remember_state(TCCState *s1)
{
  if (!cfi_on(s1) || cfi.depth == (int)(sizeof cfi.saved / sizeof cfi.saved[0]))
    return;
  cfi_advance(s1);
  cfi.saved[cfi.depth].cfa_reg = cfi.cfa_reg;
  cfi.saved[cfi.depth].cfa_off = cfi.cfa_off;
  cfi.saved[cfi.depth].sp_cfa = cfi.sp_cfa;
  cfi.depth++;
  cfi_byte(s1, DW_CFA_remember_state);
}

ST_FUNC void tcc_debug_cfi_restore_state(TCCState *s1)
{
  if (!cfi_on(s1) || !cfi.depth)
    return;
  cfi_advance(s1);
  cfi.depth--;
  cfi.cfa_reg = cfi.saved[cfi.depth].cfa_reg;
  cfi.cfa_off = cfi.saved[cfi.depth].cfa_off;
  cfi.sp_cfa = cfi.saved[cfi.depth].sp_cfa;
  cfi_byte(s1, DW_CFA_restore_state);
}

static void cfi_pad(Section *sec, unsigned long start)
{
  while ((sec->data_offset - start) & 3)
    dwarf_data1(sec, DW_CFA_nop);
}

/* The FDE of the function just generated, and this object's CIE before the
 * first one.  `size` is the function's length. */
static void cfi_emit_fde(TCCState *s1, int size)
{
  Section *sec = dwarf_frame_section;
  unsigned long start;
  if (!cfi_on(s1))
    return;
  cfi.active = 0;
  if (cfi.base != func_ind || cfi.depth)
    return; /* the function moved after it started, or a state was left open */
  if (!cfi.cie_done)
  {
    cfi.cie_offset = sec->data_offset;
    start = sec->data_offset;
    dwarf_data4(sec, 0);          /* length, below */
    dwarf_data4(sec, 0xffffffff); /* CIE id */
    dwarf_data1(sec, 1);          /* version */
    dwarf_data1(sec, 0);          /* augmentation "" */
    dwarf_uleb128(sec, 2);        /* code alignment: Thumb halfwords */
    dwarf_sleb128(sec, -4);       /* data alignment */
    dwarf_data1(sec, 14);         /* return address: LR */
    dwarf_data1(sec, DW_CFA_def_cfa);
    dwarf_uleb128(sec, 13);
    dwarf_uleb128(sec, 0);
    cfi_pad(sec, start);
    write32le(sec->data + start, sec->data_offset - start - 4);
    cfi.cie_done = 1;
  }
  start = sec->data_offset;
  dwarf_data4(sec, 0); /* length, below */
  dwarf_reloc(sec, dwarf_get_section_sym(sec), R_DATA_32DW);
  dwarf_data4(sec, cfi.cie_offset);
  dwarf_reloc(sec, dwarf_info.func_section_sym, R_DATA_PTR);
  dwarf_data4(sec, func_ind);
  dwarf_data4(sec, size);
  if (cfi.len)
  {
    section_ptr_add(sec, cfi.len);
    memcpy(sec->data + sec->data_offset - cfi.len, cfi.ops, cfi.len);
  }
  cfi_pad(sec, start);
  write32le(sec->data + start, sec->data_offset - start - 4);
}

ST_FUNC void tcc_debug_funcstart(TCCState *s1, Sym *sym)
{
  CString debug_str;
  BufferedFile *f;

  if (!s1->do_debug)
    return;
  debug_info_root = NULL;
  debug_info = NULL;
  tcc_debug_stabn(s1, N_LBRAC, ind - func_ind);
  f = put_new_file(s1);
  if (!f)
    return;

  if (s1->dwarf)
  {
    tcc_debug_line(s1);
    dwarf_info.func = sym;
    dwarf_info.line = file->line_num;
    dwarf_info.prologue_end = 0;
    /* Record the section symbol for this function (needed for -ffunction-sections) */
    dwarf_info.func_section_sym = dwarf_register_text_section(s1, cur_text_section);
    if (dwarf_frame_section)
    {
      cfi.active = 1;
      cfi.len = 0;
      cfi.depth = 0;
      cfi.base = cfi.pc = func_ind;
      cfi.cfa_reg = 13;
      cfi.cfa_off = cfi.sp_cfa = 0;
    }
    if (s1->do_backtrace)
    {
      int i, len;

      dwarf_line_op(s1, 0); // extended
      dwarf_uleb128_op(s1, strlen(funcname) + 2);
      dwarf_line_op(s1, DW_LNE_hi_user - 1);
      len = strlen(funcname) + 1;
      for (i = 0; i < len; i++)
        dwarf_line_op(s1, funcname[i]);
    }
  }
  else
  {
    cstr_new(&debug_str);
    cstr_printf(&debug_str, "%s:%c", funcname, sym->type.t & VT_STATIC ? 'f' : 'F');
    tcc_get_debug_info(s1, sym->type.ref, &debug_str);
    put_stabs_r(s1, debug_str.data, N_FUN, 0, f->line_num, 0, cur_text_section, sym->c);
    cstr_free(&debug_str);
    tcc_debug_line(s1);
  }
}

ST_FUNC void tcc_debug_prolog_epilog(TCCState *s1, int value)
{
  if (!s1->do_debug)
    return;
  if (value == 0 && s1->dState)
    dwarf_info.prologue_end = ind;
  if (s1->dwarf)
  {
    dwarf_line_op(s1, value == 0 ? DW_LNS_set_prologue_end : DW_LNS_set_epilogue_begin);
    /* For prologue end, immediately emit a line table row to materialize
     * the prologue_end flag at the current PC. Without this, the flag
     * remains pending and only gets applied to the next line entry, which
     * may be far into the function body if many instructions share the
     * same source line as the function declaration. */
    if (value == 0)
    {
      int len_pc = (ind - dwarf_line.last_pc) / DWARF_MIN_INSTR_LEN;
      if (len_pc > 0)
      {
        dwarf_line_op(s1, DW_LNS_advance_pc);
        dwarf_uleb128_op(s1, len_pc);
      }
      dwarf_line_op(s1, DW_LNS_copy);
      dwarf_line.last_pc = ind;
    }
  }
}

/* put function size */
ST_FUNC void tcc_debug_funcend(TCCState *s1, int size)
{
  /* lldb does not like function end and next function start at same pc */
  int min_instr_len;

#if TCC_EH_FRAME
  tcc_debug_frame_end(s1, size);
#endif
  if (!s1->do_debug)
    return;
  min_instr_len = dwarf_line.last_pc == ind ? 0 : DWARF_MIN_INSTR_LEN;
  ind -= min_instr_len;
  tcc_debug_line(s1);
  ind += min_instr_len;
  tcc_debug_stabn(s1, N_RBRAC, size);
  if (s1->dwarf)
  {
    int func_sib = 0;
    Sym *sym = dwarf_info.func;
    int n_debug_info = tcc_get_dwarf_info(s1, sym->type.ref);

    dwarf_data1(dwarf_info_section,
                sym->type.t & VT_STATIC ? DWARF_ABBREV_SUBPROGRAM_STATIC : DWARF_ABBREV_SUBPROGRAM_EXTERNAL);
    if ((sym->type.t & VT_STATIC) == 0)
      dwarf_data1(dwarf_info_section, 1);
    dwarf_strp(dwarf_info_section, funcname);
    dwarf_uleb128(dwarf_info_section, dwarf_line.cur_file);
    dwarf_uleb128(dwarf_info_section, dwarf_info.line);
    tcc_debug_check_anon(s1, sym->type.ref, dwarf_info_section->data_offset);
    dwarf_data4(dwarf_info_section, n_debug_info - dwarf_info.start);
    /* Use the function's section symbol (for -ffunction-sections support) */
    dwarf_reloc(dwarf_info_section, dwarf_info.func_section_sym, R_DATA_PTR);
#if PTR_SIZE == 4
    dwarf_data4(dwarf_info_section, func_ind); // low_pc
    dwarf_data4(dwarf_info_section, size);     // high_pc
#else
    dwarf_data8(dwarf_info_section, func_ind); // low_pc
    dwarf_data8(dwarf_info_section, size);     // high_pc
#endif
    func_sib = dwarf_info_section->data_offset;
    dwarf_data4(dwarf_info_section, 0); // sibling
#if defined TCC_TARGET_ARM_THUMB
    if (s1->need_frame_pointer)
    {
      /* r7 is the frame's bottom; variables sit at their (negative) frame
       * offsets from its top. */
      int top = tcc_gen_machine_frame_top_offset();
      dwarf_data1(dwarf_info_section, 1 + dwarf_sleb128_size(top));
      dwarf_data1(dwarf_info_section, DW_OP_breg7);
      dwarf_sleb128(dwarf_info_section, top);
    }
    else
    {
      /* No frame pointer: SP stays where the prologue left it for the body,
       * and the variables' offsets are from the frame top above it. */
      int top = tcc_gen_machine_frame_top_offset();
      dwarf_data1(dwarf_info_section, 1 + dwarf_sleb128_size(top));
      dwarf_data1(dwarf_info_section, DW_OP_breg13);
      dwarf_sleb128(dwarf_info_section, top);
    }
#else
    dwarf_data1(dwarf_info_section, 1);
#endif
#if defined(TCC_TARGET_I386)
    dwarf_data1(dwarf_info_section, DW_OP_reg5); // ebp
#elif defined(TCC_TARGET_X86_64)
    dwarf_data1(dwarf_info_section, DW_OP_reg6); // rbp
#elif defined TCC_TARGET_ARM_THUMB
#elif defined TCC_TARGET_ARM
    dwarf_data1(dwarf_info_section, DW_OP_reg13); // sp
#elif defined TCC_TARGET_ARM64
    dwarf_data1(dwarf_info_section, DW_OP_reg29); // reg 29
#elif defined TCC_TARGET_RISCV64
    dwarf_data1(dwarf_info_section, DW_OP_reg8); // r8(s0)
#else
    dwarf_data1(dwarf_info_section, DW_OP_call_frame_cfa);
#endif
    tcc_debug_finish(s1, debug_info_root);
    dwarf_data1(dwarf_info_section, 0);
    write32le(dwarf_info_section->data + func_sib, dwarf_info_section->data_offset - dwarf_info.start);
    cfi_emit_fde(s1, size);
  }
  else
  {
    tcc_debug_finish(s1, debug_info_root);
  }
  debug_info_root = 0;
}

ST_FUNC void tcc_debug_extern_sym(TCCState *s1, Sym *sym, int sh_num, int sym_bind, int sym_type)
{
  if (!(s1->do_debug & 2))
    return;

  if (sym_type == STT_FUNC || sym->v >= SYM_FIRST_ANOM)
    return;
  if (s1->dwarf)
  {
    int debug_type;

    debug_type = tcc_get_dwarf_info(s1, sym);
    dwarf_data1(dwarf_info_section,
                sym_bind == STB_GLOBAL ? DWARF_ABBREV_VARIABLE_EXTERNAL : DWARF_ABBREV_VARIABLE_STATIC);
    dwarf_strp(dwarf_info_section, get_tok_str(sym->v, NULL));
    dwarf_uleb128(dwarf_info_section, dwarf_line.cur_file);
    dwarf_uleb128(dwarf_info_section, file->line_num);
    tcc_debug_check_anon(s1, sym, dwarf_info_section->data_offset);
    dwarf_data4(dwarf_info_section, debug_type - dwarf_info.start);
    if (sym_bind == STB_GLOBAL)
      dwarf_data1(dwarf_info_section, 1);
    dwarf_data1(dwarf_info_section, PTR_SIZE + 1);
    dwarf_data1(dwarf_info_section, DW_OP_addr);
    greloca(dwarf_info_section, sym, dwarf_info_section->data_offset, R_DATA_PTR, 0);
#if PTR_SIZE == 4
    dwarf_data4(dwarf_info_section, 0);
#else
    dwarf_data8(dwarf_info_section, 0);
#endif
  }
  else
  {
    Section *s = sh_num == SHN_COMMON ? common_section : s1->sections[sh_num];
    CString str;

    cstr_new(&str);
    cstr_printf(&str, "%s:%c", get_tok_str(sym->v, NULL), sym_bind == STB_GLOBAL ? 'G' : func_ind != -1 ? 'V' : 'S');
    tcc_get_debug_info(s1, sym, &str);
    if (sym_bind == STB_GLOBAL)
      tcc_debug_stabs(s1, str.data, N_GSYM, 0, NULL, 0, 0, -1, 0);
    else
      tcc_debug_stabs(s1, str.data, (sym->type.t & VT_STATIC) && data_section == s ? N_STSYM : N_LCSYM, 0, s, sym->c, 0,
                      -1, 0);
    cstr_free(&str);
  }
}

ST_FUNC void tcc_debug_typedef(TCCState *s1, Sym *sym)
{
  if (!(s1->do_debug & 2))
    return;

  if (s1->dwarf)
  {
    int debug_type;

    debug_type = tcc_get_dwarf_info(s1, sym);
    if (debug_type != -1)
    {
      dwarf_data1(dwarf_info_section, DWARF_ABBREV_TYPEDEF);
      dwarf_strp(dwarf_info_section, get_tok_str(sym->v, NULL));
      dwarf_uleb128(dwarf_info_section, dwarf_line.cur_file);
      dwarf_uleb128(dwarf_info_section, file->line_num);
      tcc_debug_check_anon(s1, sym, dwarf_info_section->data_offset);
      dwarf_data4(dwarf_info_section, debug_type - dwarf_info.start);
    }
  }
  else
  {
    CString str;
    cstr_new(&str);
    cstr_printf(&str, "%s:t", (sym->v & ~SYM_FIELD) >= SYM_FIRST_ANOM ? "" : get_tok_str(sym->v, NULL));
    tcc_get_debug_info(s1, sym, &str);
    tcc_debug_stabs(s1, str.data, N_LSYM, 0, NULL, 0, 0, -1, 0);
    cstr_free(&str);
  }
}

/* ------------------------------------------------------------------------- */
/* for section layout see lib/tcov.c */

ST_FUNC void tcc_tcov_block_end(TCCState *s1, int line);

ST_FUNC void tcc_tcov_block_begin(TCCState *s1)
{
  SValue sv;
  void *ptr;
  unsigned long last_offset = tcov_data.offset;

  tcc_tcov_block_end(tcc_state, 0);
  if (s1->test_coverage == 0 || nocode_wanted)
    return;

  if (tcov_data.last_file_name == 0 ||
      strcmp((const char *)(tcov_section->data + tcov_data.last_file_name), file->true_filename) != 0)
  {
    char wd[1024];
    CString cstr;

    if (tcov_data.last_func_name)
      section_ptr_add(tcov_section, 1);
    if (tcov_data.last_file_name)
      section_ptr_add(tcov_section, 1);
    tcov_data.last_func_name = 0;
    cstr_new(&cstr);
    if (file->true_filename[0] == '/')
    {
      tcov_data.last_file_name = tcov_section->data_offset;
      cstr_printf(&cstr, "%s", file->true_filename);
    }
    else
    {
      getcwd(wd, sizeof(wd));
      tcov_data.last_file_name = tcov_section->data_offset + strlen(wd) + 1;
      cstr_printf(&cstr, "%s/%s", wd, file->true_filename);
    }
    ptr = section_ptr_add(tcov_section, cstr.size + 1);
    strcpy((char *)ptr, cstr.data);
#ifdef _WIN32
    normalize_slashes((char *)ptr);
#endif
    cstr_free(&cstr);
  }
  if (tcov_data.last_func_name == 0 ||
      strcmp((const char *)(tcov_section->data + tcov_data.last_func_name), funcname) != 0)
  {
    size_t len;

    if (tcov_data.last_func_name)
      section_ptr_add(tcov_section, 1);
    tcov_data.last_func_name = tcov_section->data_offset;
    len = strlen(funcname);
    ptr = section_ptr_add(tcov_section, len + 1);
    strcpy((char *)ptr, funcname);
    section_ptr_add(tcov_section, -tcov_section->data_offset & 7);
    ptr = section_ptr_add(tcov_section, 8);
    write64le(ptr, file->line_num);
  }
  if (ind == tcov_data.ind && tcov_data.line == file->line_num)
    tcov_data.offset = last_offset;
  else
  {
    Sym label = {0};
    label.type.t = VT_LLONG | VT_STATIC;

    ptr = section_ptr_add(tcov_section, 16);
    tcov_data.line = file->line_num;
    write64le(ptr, (tcov_data.line << 8) | 0xff);
    put_extern_sym(&label, tcov_section, ((unsigned char *)ptr - tcov_section->data) + 8, 0);
    sv.type = label.type;
    sv.r = VT_SYM | VT_LVAL | VT_CONST;
    sv.c.i = 0;
    sv.sym = &label;
#if defined TCC_TARGET_I386 || defined TCC_TARGET_X86_64 || defined TCC_TARGET_ARM || defined TCC_TARGET_ARM64 ||      \
    defined TCC_TARGET_RISCV64
    gen_increment_tcov(&sv);
#else
    vpushv(&sv);
    inc(0, TOK_INC);
    vpop();
#endif
    tcov_data.offset = (unsigned char *)ptr - tcov_section->data;
    tcov_data.ind = ind;
  }
}

ST_FUNC void tcc_tcov_block_end(TCCState *s1, int line)
{
  if (s1->test_coverage == 0)
    return;
  if (line == -1)
    line = tcov_data.line;
  if (tcov_data.offset)
  {
    void *ptr = tcov_section->data + tcov_data.offset;
    unsigned long long nline = line ? line : file->line_num;

    write64le(ptr, (read64le(ptr) & 0xfffffffffull) | (nline << 36));
    tcov_data.offset = 0;
  }
}

ST_FUNC void tcc_tcov_check_line(TCCState *s1, int start)
{
  if (s1->test_coverage == 0)
    return;
  if (tcov_data.line != file->line_num)
  {
    if ((tcov_data.line + 1) != file->line_num)
    {
      tcc_tcov_block_end(s1, -1);
      if (start)
        tcc_tcov_block_begin(s1);
    }
    else
      tcov_data.line = file->line_num;
  }
}

ST_FUNC void tcc_tcov_start(TCCState *s1)
{
  if (s1->test_coverage == 0)
    return;
  if (!s1->dState)
    s1->dState = tcc_mallocz(sizeof *s1->dState);
  memset(&tcov_data, 0, sizeof(tcov_data));
  if (tcov_section == NULL)
  {
    tcov_section = new_section(tcc_state, ".tcov", SHT_PROGBITS, SHF_ALLOC | SHF_WRITE);
    section_ptr_add(tcov_section, 4); // pointer to executable name
  }
}

ST_FUNC void tcc_tcov_end(TCCState *s1)
{
  if (s1->test_coverage == 0)
    return;
  if (tcov_data.last_func_name)
  {
    section_ptr_add(tcov_section, 1);
    /* NUL-terminate the preceding function name.  section_ptr_add() only
       reserves the byte; it does not initialize it. */
    ((char *)tcov_section->data)[tcov_section->data_offset - 1] = '\0';
  }
  if (tcov_data.last_file_name)
  {
    section_ptr_add(tcov_section, 1);
    /* NUL-terminate the preceding file name. */
    ((char *)tcov_section->data)[tcov_section->data_offset - 1] = '\0';
  }
}

ST_FUNC void tcc_tcov_reset_ind(TCCState *s1)
{
  tcov_data.ind = 0;
}

/* ------------------------------------------------------------------------- */
#undef last_line_num
#undef new_file
#undef section_sym
#undef debug_next_type
#undef debug_hash
#undef n_debug_hash
#undef debug_anon_hash
#undef n_debug_anon_hash
#undef debug_info
#undef debug_info_root
#undef dwarf_sym
#undef dwarf_line
#undef dwarf_info
#undef tcov_data
