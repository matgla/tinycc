/*
 *  ELF file handling for TCC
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

/* ELF: writing executables, shared objects, raw binaries and objects,
 * including section garbage collection and function-section coalescing. */

#include "tccelf_priv.h"
#include <sys/stat.h> /* after tcc.h: it sets _GNU_SOURCE */

/* Create an ELF file on disk.
   This function handle ELF specific layout requirements */
static int tcc_output_elf(TCCState *s1, FILE *f, int phnum, ElfW(Phdr) * phdr)
{
  int i, shnum, offset, size, file_type;
  Section *s;
  ElfW(Ehdr) ehdr;
  ElfW(Shdr) shdr, *sh;

  file_type = s1->output_type;
  shnum = s1->nb_sections;

  memset(&ehdr, 0, sizeof(ehdr));
  if (phnum > 0)
  {
    ehdr.e_phentsize = sizeof(ElfW(Phdr));
    ehdr.e_phnum = phnum;
    ehdr.e_phoff = sizeof(ElfW(Ehdr));
  }

  /* fill header */
  ehdr.e_ident[0] = ELFMAG0;
  ehdr.e_ident[1] = ELFMAG1;
  ehdr.e_ident[2] = ELFMAG2;
  ehdr.e_ident[3] = ELFMAG3;
  ehdr.e_ident[4] = ELFCLASSW;
  ehdr.e_ident[5] = ELFDATA2LSB;
  ehdr.e_ident[6] = EV_CURRENT;

#if TARGETOS_FreeBSD || TARGETOS_FreeBSD_kernel
  ehdr.e_ident[EI_OSABI] = ELFOSABI_FREEBSD;
#elif defined TCC_TARGET_ARM && defined TCC_ARM_EABI
  ehdr.e_flags = EF_ARM_EABI_VER5;
  ehdr.e_flags |= s1->float_abi == ARM_HARD_FLOAT ? EF_ARM_VFP_FLOAT : EF_ARM_SOFT_FLOAT;
#elif defined TCC_TARGET_ARM
  ehdr.e_ident[EI_OSABI] = ELFOSABI_ARM;
#elif defined TCC_TARGET_RISCV64
  /* XXX should be configurable */
  ehdr.e_flags = EF_RISCV_FLOAT_ABI_DOUBLE;
#endif

  if (file_type == TCC_OUTPUT_OBJ)
  {
    ehdr.e_type = ET_REL;
  }
  else
  {
    if (file_type & TCC_OUTPUT_DYN)
      ehdr.e_type = ET_DYN;
    else
      ehdr.e_type = ET_EXEC;
    if (s1->elf_entryname)
      ehdr.e_entry = get_sym_addr(s1, s1->elf_entryname, 1, 0);
    else
      ehdr.e_entry = get_sym_addr(s1, "_start", !!(file_type & TCC_OUTPUT_EXE), 0);
    if (ehdr.e_entry == (addr_t)-1)
      ehdr.e_entry = text_section->sh_addr;
    if (s1->nb_errors)
      return -1;
  }

  tcc_elf_sort_syms(s1, s1->symtab);

  ehdr.e_machine = EM_TCC_TARGET;
  ehdr.e_version = EV_CURRENT;
  ehdr.e_shoff = (sizeof(ElfW(Ehdr)) + phnum * sizeof(ElfW(Phdr)) + 3) & -4;
  ehdr.e_ehsize = sizeof(ElfW(Ehdr));
  ehdr.e_shentsize = sizeof(ElfW(Shdr));
  ehdr.e_shnum = shnum;
  ehdr.e_shstrndx = shnum - 1;

  offset = fwrite(&ehdr, 1, sizeof(ElfW(Ehdr)), f);
  if (phdr)
    offset += fwrite(phdr, 1, phnum * sizeof(ElfW(Phdr)), f);

  /* output section headers */
  while (offset < ehdr.e_shoff)
  {
    fputc(0, f);
    offset++;
  }

  for (i = 0; i < shnum; i++)
  {
    sh = &shdr;
    memset(sh, 0, sizeof(ElfW(Shdr)));
    if (i)
    {
      s = s1->sections[i];
      sh->sh_name = s->sh_name;
      sh->sh_type = s->sh_type;
      sh->sh_flags = s->sh_flags;
      sh->sh_entsize = s->sh_entsize;
      sh->sh_info = s->sh_info;
      if (s->link)
        sh->sh_link = s->link->sh_num;
      sh->sh_addralign = s->sh_addralign;
      sh->sh_addr = s->sh_addr;
      sh->sh_offset = s->sh_offset;
      sh->sh_size = s->sh_size;
    }
    offset += fwrite(sh, 1, sizeof(ElfW(Shdr)), f);
  }

  /* output sections - use streaming for lazy sections to avoid memory allocation */
  for (i = 1; i < s1->nb_sections; i++)
  {
    s = s1->sections[i];
    if (s->sh_type != SHT_NOBITS)
    {
      while (offset < s->sh_offset)
      {
        fputc(0, f);
        offset++;
      }
      size = s->sh_size;
      if (size)
      {
        if (s->spill)
        {
          const unsigned long to_write = size < s->data_offset ? size : s->data_offset;
          if (section_spill_write(s1, s, f, to_write) < 0)
            return -1;
          offset += to_write;
        }
        else if (s->lazy && !s->materialized)
        {
          /* Stream directly from source files without loading into memory */
          section_write_streaming(s1, s, f);
          offset += size;
        }
        else
        {
          /* Already materialized, write from memory */
          const int to_write = size < s->data_allocated ? size : s->data_allocated;
          int written = fwrite(s->data, 1, to_write, f);
          offset += written;
        }
      }
    }
  }
  return 0;
}

static int tcc_output_binary(TCCState *s1, FILE *f)
{
  Section *s;
  int i, offset, size;

  offset = 0;
  for (i = 1; i < s1->nb_sections; i++)
  {
    s = s1->sections[i];
    if (s->sh_type != SHT_NOBITS && (s->sh_flags & SHF_ALLOC))
    {
      while (offset < s->sh_offset)
      {
        fputc(0, f);
        offset++;
      }
      size = s->sh_size;
      if (s->spill)
      {
        if (section_spill_write(s1, s, f, size) < 0)
          return -1;
      }
      else if (s->lazy && !s->materialized)
      {
        /* Stream directly from source files without loading into memory */
        section_write_streaming(s1, s, f);
      }
      else
      {
        fwrite(s->data, 1, size, f);
      }
      offset += size;
    }
  }
  return 0;
}

/* removes output file FILENAME; `-o /dev/null` or a pipe is written, and
   stays (as root unlink would take it away) */
static void output_unlink(const char *filename)
{
  struct stat st;
  if (stat(filename, &st) != 0 || S_ISREG(st.st_mode))
    unlink(filename);
}

/* Write an elf, coff or "binary" file */
static int tcc_write_elf_file(TCCState *s1, const char *filename, int phnum, ElfW(Phdr) * phdr)
{
  int fd, mode, file_type, ret = 0;
  FILE *f;

  file_type = s1->output_type;
  if (file_type == TCC_OUTPUT_OBJ)
    mode = 0666;
  else
    mode = 0777;
  output_unlink(filename);
  fd = open(filename, O_WRONLY | O_CREAT | O_TRUNC | O_BINARY, mode);
  if (fd < 0 || (f = fdopen(fd, "wb")) == NULL)
    return tcc_error_noabort("could not write '%s: %s'", filename, strerror(errno));
  if (s1->verbose)
    printf("<- %s\n", filename);
#ifdef TCC_TARGET_COFF
  if (s1->output_format == TCC_OUTPUT_FORMAT_COFF)
    tcc_output_coff(s1, f);
  else
#endif
#ifdef TCC_TARGET_YAFF
      if (s1->output_format == TCC_OUTPUT_FORMAT_YAFF)
    ret = tcc_output_yaff(s1, f, filename);
  else
#endif
      if (s1->output_format == TCC_OUTPUT_FORMAT_ELF)
    ret = tcc_output_elf(s1, f, phnum, phdr);
  else
    ret = tcc_output_binary(s1, f);
  /* The writers ignore fwrite's result; the stream's error flag is sticky,
     so a short write (full disk, file size limit) shows up here. */
  if (fflush(f) || ferror(f)) {
    ret = tcc_error_noabort("could not write '%s': %s", filename, strerror(errno));
    fclose(f);
  } else if (fclose(f))
    ret = tcc_error_noabort("could not write '%s': %s", filename, strerror(errno));
  /* A writer that reported errors left a half-valid image; never leave it
     where a build would install it. */
  if (ret < 0 || (ret && s1->nb_errors))
    output_unlink(filename);

  return ret;
}

#ifndef ELF_OBJ_ONLY
/* order sections according to sec_order, remove sections
   that we aren't going to output.  */
static void reorder_sections(TCCState *s1, int *sec_order)
{
  int i, nnew, k, *backmap;
  Section **snew, *s;
  ElfW(Sym) * sym;

  backmap = tcc_malloc(s1->nb_sections * sizeof(backmap[0]));
  for (i = 0, nnew = 0, snew = NULL; i < s1->nb_sections; i++)
  {
    k = sec_order[i];
    s = s1->sections[k];
    if (!i || s->sh_name)
    {
      backmap[k] = nnew;
      dynarray_add(&snew, &nnew, s);
    }
    else
    {
      backmap[k] = 0;
      /* just remember to free them later */
      dynarray_add(&s1->priv_sections, &s1->nb_priv_sections, s);
    }
  }
  for (i = 1; i < nnew; i++)
  {
    s = snew[i];
    s->sh_num = i;
    if (s->sh_type == SHT_RELX)
      s->sh_info = backmap[s->sh_info];
    else if (s->sh_type == SHT_SYMTAB || s->sh_type == SHT_DYNSYM)
      for_each_elem(s, 1, sym, ElfW(Sym)) if (sym->st_shndx < s1->nb_sections) sym->st_shndx = backmap[sym->st_shndx];
  }
  tcc_free(s1->sections);
  s1->sections = snew;
  s1->nb_sections = nnew;
  tcc_free(backmap);
}

#ifdef TCC_TARGET_ARM
/* Emit the ARM EABI build-attributes section describing the code we produced.
 * Consumers (ld, gdb, objdump) use it to check ABI compatibility between
 * objects — most importantly Tag_ABI_VFP_args, which says whether FP arguments
 * travel in VFP registers (-mfloat-abi=hard) or GPRs (soft/softfp).
 *
 * Layout (ABI addenda §2.2):
 *   'A' | uint32 vendor_len | "aeabi\0" | 0x01 Tag_File | uint32 sub_len | pairs
 * where vendor_len counts everything after the 'A' (including itself) and
 * sub_len counts the Tag_File byte, its length field and the attribute pairs.
 * Every tag and value we emit is < 128, so each is a one-byte ULEB128. */
static void create_arm_attribute_section(TCCState *s1)
{
  ArmEabiAttrs a;
  arm_get_eabi_attrs(s1, &a);

  unsigned char body[96];
  int n = 0;

  body[n++] = 5; /* Tag_CPU_name (NUL-terminated string) */
  for (const char *p = a.cpu_name; *p; p++)
    body[n++] = (unsigned char)*p;
  body[n++] = 0;
  body[n++] = 6;
  body[n++] = (unsigned char)a.cpu_arch; /* Tag_CPU_arch */
  body[n++] = 7;
  body[n++] = 'M'; /* Tag_CPU_arch_profile: Microcontroller */
  body[n++] = 9;
  body[n++] = 3; /* Tag_THUMB_ISA_use: Yes.  No Tag_ARM_ISA_use:
                  * M-profile has no ARM instruction set. */
  if (a.fp_arch)
  {
    body[n++] = 10;
    body[n++] = (unsigned char)a.fp_arch; /* Tag_FP_arch */
  }
  body[n++] = 18;
  body[n++] = 4; /* Tag_ABI_PCS_wchar_t: 4 */
  body[n++] = 20;
  body[n++] = 1; /* Tag_ABI_FP_denormal: Needed */
  body[n++] = 21;
  body[n++] = 1; /* Tag_ABI_FP_exceptions: Needed */
  body[n++] = 23;
  body[n++] = 3; /* Tag_ABI_FP_number_model: IEEE 754 */
  body[n++] = 24;
  body[n++] = 1; /* Tag_ABI_align_needed: 8-byte */
  body[n++] = 25;
  body[n++] = 1; /* Tag_ABI_align_preserved: 8-byte, except leaf SP */
  body[n++] = 26;
  body[n++] = 2; /* Tag_ABI_enum_size: int (arm-none-eabi-gcc defaults to
                  * 'small' instead — a deliberate, declared difference). */
  if (a.hardfp_use)
  {
    body[n++] = 27;
    body[n++] = (unsigned char)a.hardfp_use; /* Tag_ABI_HardFP_use */
  }
  if (a.vfp_args)
  {
    body[n++] = 28;
    body[n++] = (unsigned char)a.vfp_args; /* Tag_ABI_VFP_args */
  }
  body[n++] = 30;
  body[n++] = 6; /* Tag_ABI_optimization_goals: Aggressive Debug */
  body[n++] = 34;
  body[n++] = 1; /* Tag_CPU_unaligned_access: v6 */

  const int sub_len = 1 + 4 + n;
  const int vendor_len = 4 + 6 + sub_len;

  Section *attr = new_section(s1, ".ARM.attributes", SHT_ARM_ATTRIBUTES, 0);
  attr->sh_addralign = 1;
  unsigned char *ptr = section_ptr_add(attr, 1 + vendor_len);
  int o = 0;
  ptr[o++] = 'A';
  write32le(ptr + o, vendor_len);
  o += 4;
  memcpy(ptr + o, "aeabi", 6);
  o += 6;
  ptr[o++] = 1; /* Tag_File */
  write32le(ptr + o, sub_len);
  o += 4;
  memcpy(ptr + o, body, n);
}
#endif

#if TARGETOS_OpenBSD || TARGETOS_NetBSD
static Section *create_bsd_note_section(TCCState *s1, const char *name, const char *value)
{
  Section *s = find_section(s1, name);

  if (s->data_offset == 0)
  {
    char *ptr = section_ptr_add(s, sizeof(ElfW(Nhdr)) + 8 + 4);
    ElfW(Nhdr) *note = (ElfW(Nhdr) *)ptr;

    s->sh_type = SHT_NOTE;
    note->n_namesz = 8;
    note->n_descsz = 4;
    note->n_type = ELF_NOTE_OS_GNU;
    strcpy(ptr + sizeof(ElfW(Nhdr)), value);
  }
  return s;
}
#endif

static void alloc_sec_names(TCCState *s1, int is_obj);

/* Sections --gc-sections always keeps by name: init/fini arrays and the
 * linker's own special sections.  Dispatches on the second character so the
 * hundreds of .text../.data../.rel... inputs of a link are rejected at once. */
static int gc_root_section_name(const char *name)
{
  static const char *const roots[] = {".init", ".fini", ".init_array", ".fini_array", ".preinit_array", ".ctors",
                                      ".dtors", ".got", ".got.plt", ".plt", ".interp", ".eh_frame",
                                      ".eh_frame_hdr", ".ARM.attributes", ".ARM.exidx"};
  size_t k;
  if (name[0] != '.')
    return 0;
  /* prioritized .init_array.%05d / .fini_array.%05d / .preinit_array.%05d */
  if ((strncmp(name, ".init_array", 11) == 0 && (name[11] == '\0' || name[11] == '.')) ||
      (strncmp(name, ".fini_array", 11) == 0 && (name[11] == '\0' || name[11] == '.')) ||
      (strncmp(name, ".preinit_array", 14) == 0 && (name[14] == '\0' || name[14] == '.')))
    return 1;
  switch (name[1])
  {
  case 'i': case 'f': case 'p': case 'c': case 'd': case 'g': case 'e': case 'A':
    break;
  default:
    return 0;
  }
  for (k = 0; k < sizeof roots / sizeof roots[0]; k++)
    if (roots[k][1] == name[1] && !strcmp(name, roots[k]))
      return 1;
  return 0;
}

/* --gc-sections implementation: remove unused sections */
void gc_sections(TCCState *s1)
{
  int i, sym_index;
  Section *s, *sr;
  ElfW(Sym) * sym, *symtab;
  ElfW_Rel *rel;
  unsigned char *sec_used;
  int nb_syms;
  const char *name;

  /* Allocate array to track which sections are used */
  sec_used = tcc_mallocz(s1->nb_sections);

  /* Always keep certain essential sections */
  for (i = 1; i < s1->nb_sections; i++)
  {
    s = s1->sections[i];
    if (!s)
      continue;
    /* Keep symtab, strtab, shstrtab, and relocation sections */
    if (s->sh_type == SHT_SYMTAB || s->sh_type == SHT_STRTAB || s->sh_type == SHT_HASH || s->sh_type == SHT_DYNSYM ||
        s->sh_type == SHT_GNU_HASH || s->sh_type == SHT_GNU_versym || s->sh_type == SHT_GNU_verneed ||
        s->sh_type == SHT_GNU_verdef || s->sh_type == SHT_RELX || s->sh_type == SHT_DYNAMIC || s->sh_type == SHT_NOTE)
    {
      sec_used[i] = 1;
      continue;
    }
    /* Keep init/fini arrays and special sections */
    if (gc_root_section_name(s->name))
    {
      sec_used[i] = 1;
      continue;
    }
    /* Keep sections marked with KEEP() in linker script */
    if (s1->ld_script)
    {
      /* A per-object section the loader renamed "<name>..<n>" is matched
       * by the name the object gave it. */
      const char *cut = strstr(s->name, "..");
      const char *match = s->name;
      char orig[256];
      if (cut && (size_t)(cut - s->name) < sizeof orig)
      {
        memcpy(orig, s->name, cut - s->name);
        orig[cut - s->name] = 0;
        match = orig;
      }
      if (ld_section_should_keep(s1->ld_script, match))
      {
        sec_used[i] = 1;
        continue;
      }
    }
    /* Keep debug sections if debugging enabled */
    if (s1->do_debug && !strncmp(s->name, ".debug", 6))
    {
      sec_used[i] = 1;
      continue;
    }
    /* Keep sections that are not SHF_ALLOC (like comments) if not allocatable
     */
    if (!(s->sh_flags & SHF_ALLOC))
    {
      sec_used[i] = 1;
      continue;
    }
  }

  /* Mark sections containing entry point and other root symbols */
  symtab = (ElfW(Sym) *)symtab_section->data;
  nb_syms = symtab_section->data_offset / sizeof(ElfW(Sym));

  for (sym_index = 1; sym_index < nb_syms; sym_index++)
  {
    sym = &symtab[sym_index];
    if (sym->st_shndx == SHN_UNDEF || sym->st_shndx >= SHN_LORESERVE)
      continue;
    if (sym->st_shndx >= s1->nb_sections)
      continue;

    name = (char *)symtab_section->link->data + sym->st_name;

    /* Mark entry point section */
    if (s1->elf_entryname && name[0] == s1->elf_entryname[0] && !strcmp(name, s1->elf_entryname))
    {
      sec_used[sym->st_shndx] = 1;
      continue;
    }
    if ((name[0] == '_' || name[0] == 'm') &&
        (!strcmp(name, "_start") || !strcmp(name, "main") || !strcmp(name, "_main") || !strcmp(name, "__start")))
    {
      sec_used[sym->st_shndx] = 1;
      continue;
    }
    /* Mark global/weak symbols that are exported */
    if (s1->rdynamic && ELFW(ST_BIND)(sym->st_info) != STB_LOCAL && !elf_sym_is_module_local(sym))
    {
      sec_used[sym->st_shndx] = 1;
      continue;
    }
    /* Exported symbols are runtime roots: other yasld modules resolve
     * against them with no relocation in this image to witness the use.
     * Collecting one would leave a .dynsym entry pointing at reclaimed
     * bytes -- a silent wrong-address at runtime, not a link error.  The
     * root set is exactly what gets exported: a shared library exports
     * every global that is not hidden or internal (export_global_syms), an
     * executable only the globals a loaded library names
     * (bind_libs_dynsyms; all of them under -rdynamic, rooted above).
     * Rooting every global of an executable too pinned all of tcc, whose
     * globals were all STV_DEFAULT before -fvisibility=hidden worked, and
     * --gc-sections dropped 7.5 KB of the 850 KB that is unreachable from
     * main.  Hidden globals and statics stay collectable.  A -static link
     * has no .dynsym and nothing resolving against it later (the kernel),
     * so there every unreferenced function is collectable. */
    if (!s1->static_link && ELFW(ST_BIND)(sym->st_info) != STB_LOCAL && !elf_sym_is_module_local(sym) &&
        (!(s1->output_type & TCC_OUTPUT_EXE) || tcc_dynsym_find(s1, name)))
    {
      sec_used[sym->st_shndx] = 1;
      continue;
    }
  }

  /* Mark everything reachable through relocations from used sections: a
   * worklist of newly used sections, each scanning only the relocation
   * sections that apply to it (one pass over every relocation in total;
   * repeated full passes until nothing changed reach the same set). */
  {
    int nb = s1->nb_sections, top = 0;
    int *rel_head = tcc_malloc(nb * sizeof(int)); /* section -> first RELX section applying to it */
    int *rel_next = tcc_malloc(nb * sizeof(int));
    int *work = tcc_malloc(nb * sizeof(int));
    for (i = 0; i < nb; i++)
      rel_head[i] = -1;
    for (i = nb - 1; i >= 1; i--)
    {
      sr = s1->sections[i];
      if (!sr || sr->sh_type != SHT_RELX || sr->sh_info >= (unsigned)nb)
        continue;
      rel_next[i] = rel_head[sr->sh_info];
      rel_head[sr->sh_info] = i;
    }
    for (i = 1; i < nb; i++)
      if (sec_used[i])
        work[top++] = i;
    while (top > 0)
    {
      int t = work[--top], r;
      s = s1->sections[t];
      /* References from non-allocated sections must not confer liveness:
       * DWARF describes every function (each .text.<name> is referenced by
       * .rel.debug_info via its section symbol), so following these would
       * pin the whole program and -g would silently disable GC.  Dropped
       * targets get the SHN_ABS tombstone in the sweep instead, which is
       * how debug info for collected code is conventionally marked. */
      if (!s || !(s->sh_flags & SHF_ALLOC))
        continue;
      for (r = rel_head[t]; r >= 0; r = rel_next[r])
      {
        sr = s1->sections[r];
        for_each_elem(sr, 0, rel, ElfW_Rel)
        {
          int shndx;
          sym_index = ELFW(R_SYM)(rel->r_info);
          if (sym_index == 0 || sym_index >= nb_syms)
            continue;
          shndx = symtab[sym_index].st_shndx;
          if (shndx == SHN_UNDEF || shndx >= SHN_LORESERVE || shndx >= nb)
            continue;
          if (!sec_used[shndx])
          {
            sec_used[shndx] = 1;
            work[top++] = shndx;
          }
        }
      }
      if (s->lazy_rels)
      {
        int n, k;
        ElfW_Rel *rels = lazy_rels_read(s1, s, &n);
        for (k = 0; rels && k < n; k++)
        {
          int shndx;
          sym_index = ELFW(R_SYM)(rels[k].r_info);
          if (sym_index == 0 || sym_index >= nb_syms)
            continue;
          shndx = symtab[sym_index].st_shndx;
          if (shndx == SHN_UNDEF || shndx >= SHN_LORESERVE || shndx >= nb)
            continue;
          if (!sec_used[shndx])
          {
            sec_used[shndx] = 1;
            work[top++] = shndx;
          }
        }
        tcc_free(rels);
      }
    }
    tcc_free(rel_head);
    tcc_free(rel_next);
    tcc_free(work);
  }

  /* Also mark relocation sections for used sections */
  for (i = 1; i < s1->nb_sections; i++)
  {
    s = s1->sections[i];
    if (s && s->reloc && sec_used[i])
    {
      sec_used[s->reloc->sh_num] = 1;
    }
  }

  /* Remove unused sections by zeroing their data */
  {
    unsigned char *collected = tcc_mallocz(s1->nb_sections);
    int any_collected = 0;
    for (i = 1; i < s1->nb_sections; i++)
    {
      s = s1->sections[i];
      if (!s)
        continue;
      if (!sec_used[i] && (s->sh_flags & SHF_ALLOC) && s->data_offset > 0)
      {
        if (s1->verbose)
          printf("GC: removing unused section '%s' (%d bytes)\n", s->name, (int)s->data_offset);
        /* Empty the section - it will be skipped in output */
        section_release(s);
        s->sh_size = 0;
        /* Clearing SHF_ALLOC keeps the shell out of layout AND out of
         * coalesce_split_sections, which must not fold a collected
         * .text.<name> back into .text.
         *
         * The linker's own output sections are the exception: they are only
         * emptied.  coalesce_split_sections appends every surviving
         * .text.<name> to text_section, and layout, the veneers and the YAFF
         * writer address all four through these globals.  A collected .text
         * (e.g. archive members pulled in only by dead code, all in plain
         * .text) that lost SHF_ALLOC took the live, coalesced code with it:
         * an image with no code at all, or a layout with no PT_LOAD. */
        if (s != text_section && s != data_section && s != rodata_section && s != bss_section)
          s->sh_flags &= ~SHF_ALLOC;
        collected[i] = 1;
        any_collected = 1;
        if (s->reloc)
        {
          section_release(s->reloc);
          s->reloc->sh_size = 0;
        }
        lazy_rels_free(s);
        /* Free deferred chunks for lazy sections to save memory */
        if (s->lazy && s->has_deferred_chunks)
        {
          free_deferred_chunks(s);
          s->lazy = 0;
          s->has_deferred_chunks = 0;
        }
      }
    }
    /* A symbol still pointing into a collected section would resolve to
     * (stale base + offset).  Exported symbols are rooted above, so only
     * locals and hidden globals land here; give them the DWARF tombstone.
     * SHN_ABS keeps relocate_syms' hands off the value, and 0xFFFFFFFF is
     * unmistakably dead -- 0 is a real code address under -Ttext=0x0, so
     * it must not be the marker. */
    if (any_collected)
    {
      for (sym_index = 1; sym_index < nb_syms; sym_index++)
      {
        sym = &symtab[sym_index];
        if (sym->st_shndx < s1->nb_sections && collected[sym->st_shndx])
        {
          sym->st_value = 0xFFFFFFFF;
          sym->st_shndx = SHN_ABS;
        }
      }
    }
    tcc_free(collected);

    /* An undefined symbol that only collected sections referred to is no
     * longer needed: GNU ld and lld report undefined symbols reached from
     * kept sections only.  The kernel's libc stdio.o calls fcntl() from a
     * function the kernel never uses, and the link failed on it.  Demote such
     * symbols to weak so the undefined-symbol checks let them through; no
     * relocation is left to read their value. */
    if (any_collected)
    {
      unsigned char *referenced = tcc_mallocz(nb_syms);
      for (i = 1; i < s1->nb_sections; i++)
      {
        sr = s1->sections[i];
        if (sr && sr->lazy_rels)
        {
          int n, k;
          ElfW_Rel *rels = lazy_rels_read(s1, sr, &n);
          for (k = 0; rels && k < n; k++)
          {
            sym_index = ELFW(R_SYM)(rels[k].r_info);
            if (sym_index > 0 && sym_index < nb_syms)
              referenced[sym_index] = 1;
          }
          tcc_free(rels);
        }
        if (!sr || sr->sh_type != SHT_RELX || !sr->data_offset)
          continue;
        for_each_elem(sr, 0, rel, ElfW_Rel)
        {
          sym_index = ELFW(R_SYM)(rel->r_info);
          if (sym_index > 0 && sym_index < nb_syms)
            referenced[sym_index] = 1;
        }
      }
      for (sym_index = 1; sym_index < nb_syms; sym_index++)
      {
        sym = &symtab[sym_index];
        if (sym->st_shndx == SHN_UNDEF && !referenced[sym_index] &&
            ELFW(ST_BIND)(sym->st_info) == STB_GLOBAL)
          sym->st_info = ELFW(ST_INFO)(STB_WEAK, ELFW(ST_TYPE)(sym->st_info));
      }
      tcc_free(referenced);
    }
  }

  tcc_free(sec_used);
}

/* The canonical section a split input section folds back into, or NULL.
 * Split inputs are the per-function ".text.<fn>" sections and, under
 * --gc-sections, each object's own .text and data sections (".data..<n>",
 * ".rodata.str..<n>", see gc_private_input_section in tccelf_load.c). */
static Section *split_section_target(TCCState *s1, Section *s, Section **rodata)
{
  static const char *const base[] = {".text", ".data", ".rodata", ".bss"};
  int k;
  if (!(s->sh_flags & SHF_ALLOC) || s == text_section || s == data_section || s == rodata_section ||
      s == bss_section)
    return NULL;
  for (k = 0; k < 4; k++)
  {
    size_t n = strlen(base[k]);
    Section *t;
    if (strncmp(s->name, base[k], n) || s->name[n] != '.')
      continue;
    /* A data section the compiler made (section attribute) keeps its own
     * output section, as before; only the loader's per-object ones fold. */
    if (k != 0 && !strstr(s->name, ".."))
      return NULL;
    if (k == 0)
      t = text_section;
    else if (k == 1)
      t = data_section;
    else if (k == 3)
      t = bss_section;
    else
    {
      /* rodata_section is ".data.ro" on some targets; objects' .rodata
       * merged into a section of its own name there. */
      if (!*rodata)
      {
        if (!strcmp(rodata_section->name, ".rodata"))
          *rodata = rodata_section;
        else if (!(*rodata = section_ht_find(s1, ".rodata")))
          *rodata = new_section(s1, ".rodata", s->sh_type, s->sh_flags);
      }
      t = *rodata;
    }
    if (s == t || s->sh_type != t->sh_type)
      return NULL;
    if (k == 0 && !(s->sh_flags & SHF_EXECINSTR))
      return NULL;
    return t;
  }
  return NULL;
}

/* Fold every split input section (per-function .text.* under
 * -ffunction-sections, per-object .data/.rodata/.bss under --gc-sections;
 * unreferenced ones already emptied by gc_sections) back into its single
 * canonical section before GOT build and layout.
 *
 * Everything downstream of this point -- sbrel classification, layout, the
 * export table and the YAFF writer -- addresses code and data through the
 * section globals (tccyaff.c writes text_section->data as the entire code
 * payload), so coalescing here lets all of it stay ignorant of split
 * sections.  Sections merge in creation order, which is load and emission
 * order, so the resulting layout matches what a non-split build produces.
 *
 * Symbol fixup relies on two properties verified in this tree:
 *  - relocate_syms() adds a section base only for sh_num < SHN_LORESERVE,
 *    so retargeted symbols behave exactly like natively-.text ones;
 *  - DWARF references code via STT_SECTION symbols + addend
 *    (tcc_debug_funcstart records dwarf_register_text_section(cur_text_section)),
 *    so bumping the section symbol's st_value by the merge base keeps every
 *    debug address correct without touching the DWARF bytes. */
static int hot_text_listed(const Section *s, char **names, int count)
{
  if (!count || strncmp(s->name, ".text.", 6) || s->name[6] == '.' || !(s->sh_flags & SHF_EXECINSTR))
    return 0;
  return tcc_name_list_has_unnumbered(names, count, s->name + 6);
}

/* How many of a split input's bytes, from its offset 0, are in memory.  All of
 * them, unless the loader merged an object's .text.<fn> into it by name
 * (defer_split_text): those bytes stay in the object as its chunks, and the
 * ones compiled from source -- a static function named like one of the
 * object's -- are in memory, before or after them.  Both are its code. */
static unsigned long split_bytes_in_memory(const Section *s)
{
  if (!s->data)
    return 0;
  return s->data_allocated < s->data_offset ? s->data_allocated : s->data_offset;
}

static int coalesce_split_sections(TCCState *s1)
{
  int i, g, nnew, nb_inputs = 0, have_split = 0, nb_grow = 0, fd = -1, ret = 0;
  const char *fd_path = NULL;
  addr_t *base_of;
  Section **target_of;
  Section *rodata = NULL;
  int *backmap;
  ElfW(Sym) * sym;
  struct
  {
    Section *target;
    unsigned long bytes, rels, end;
  } grow[4]; /* one per canonical section, see split_section_target */
  /* What is left of an input section once its Section is gone. */
  struct SplitInput
  {
    Section *target;
    unsigned char *data;
    unsigned long data_size; /* of `data`, from offset 0: see split_bytes_in_memory */
    DeferredChunk *chunks;
    unsigned long size;
    addr_t base;
  } *inputs, *in;
  /* Snapshot the section count: put_elf_reloc below can create .rel.text
   * mid-loop, growing s1->nb_sections past the size of the arrays.  New
   * sections are reloc sections (or the canonical .rodata), never merge
   * candidates, so the snapshot loses nothing. */
  int nb_sections = s1->nb_sections;
  int pass, nb_hot_names = 0;
  char **hot_names = NULL;
  SectionSpill *sp = NULL;
  unsigned long text_tail = 0;

  for (i = 1; i < nb_sections && !have_split; i++)
  {
    Section *s = s1->sections[i];
    if (s && (s->sh_flags & SHF_ALLOC) && s->name[0] == '.' && strchr(s->name + 1, '.') &&
        split_section_target(s1, s, &rodata))
      have_split = 1;
  }
  if (!have_split)
    return 0;

  base_of = tcc_mallocz(sizeof(addr_t) * nb_sections);
  target_of = tcc_mallocz(sizeof(Section *) * nb_sections);

  /* Size the canonical sections once: doubling .text as it fills needs the old
   * and the new block at the same time, the largest allocation of a link. */
  for (i = 1; i < nb_sections; i++)
  {
    Section *s = s1->sections[i];
    Section *t;
    if (!s || !(t = split_section_target(s1, s, &rodata)))
      continue;
    nb_inputs++;
    for (g = 0; g < nb_grow && grow[g].target != t; g++)
      ;
    if (g == nb_grow)
    {
      grow[nb_grow].target = t;
      grow[nb_grow].bytes = grow[nb_grow].end = t->data_offset;
      grow[nb_grow++].rels = 0;
    }
    grow[g].bytes += s->data_offset + (s->sh_addralign > 4 ? s->sh_addralign : 4);
    if ((s->reloc && s->reloc->data_offset) || s->lazy_rels)
    {
      /* Created here, in the order the merge below first needs them. */
      if (!grow[g].rels)
        grow[g].rels = section_reloc(symtab_section, t)->data_offset;
      if (s->reloc)
        grow[g].rels += s->reloc->data_offset;
      grow[g].rels += lazy_rels_count(s) * sizeof(ElfW_Rel);
    }
  }
  for (i = 0; i < nb_grow; i++)
    if (grow[i].rels)
      section_reserve_exact(grow[i].target->reloc, grow[i].rels);

  /* Everything but the bytes goes first: places them, moves the relocations and
   * frees the input Sections, which at -O0 are a quarter of a link's heap, so
   * that .text, its largest block, is allocated with all of that gone. */
  inputs = tcc_malloc(sizeof(*inputs) * nb_inputs);
  in = inputs;
  /* --hot-text: the listed functions after everything else, as one block. */
  if (s1->hot_text_file && (s1->output_type == TCC_OUTPUT_EXE || s1->output_type == TCC_OUTPUT_DYN) &&
      s1->text_and_data_separation)
  {
    hot_names = tcc_name_list_read(s1, s1->hot_text_file, "--hot-text", &nb_hot_names);
    /* '=name': in the block, but a caller outside it calls the copy in flash, which
     * is valid code, with no veneer.  For tiny functions called very often from flash. */
    for (i = 0; i < nb_hot_names; i++)
      if (hot_names[i][0] == '=')
      {
        memmove(hot_names[i], hot_names[i] + 1, strlen(hot_names[i]));
        dynarray_add(&s1->hot_text_flash_names, &s1->nb_hot_text_flash_names, tcc_strdup(hot_names[i]));
      }
    tcc_name_list_sort(hot_names, nb_hot_names);
    tcc_name_list_sort(s1->hot_text_flash_names, s1->nb_hot_text_flash_names);
  }
  for (pass = 0; pass < 2; pass++)
  for (i = 1; i < nb_sections; i++)
  {
    Section *s = s1->sections[i];
    Section *t;
    addr_t align;
    if (!s || !(t = split_section_target(s1, s, &rodata)))
      continue;
    if ((t == text_section && hot_text_listed(s, hot_names, nb_hot_names)) != pass)
      continue;
    for (g = 0; grow[g].target != t; g++)
      ;

    /* Thumb literal pools are PC-relative loads with PC aligned down to 4;
     * every function must therefore start 4-aligned, exactly as it would
     * have in a monolithic .text.  Beyond that, a folded section's offset
     * is a multiple of its own sh_addralign: a function's aligned(N)
     * (N > 4) must survive the fold, as it did in a monolithic .text. */
    align = s->sh_addralign ? s->sh_addralign : 1;
    if (t == text_section && align < 4)
      align = 4;
    if (pass && !s1->hot_text_end)
    {
      if (align < 8)
        align = 8; /* the copy keeps the literal pools' word alignment, and more */
      grow[g].end += -grow[g].end & (align - 1);
      s1->hot_text_start = grow[g].end;
    }
    grow[g].end += -grow[g].end & (align - 1);
    if (align > t->sh_addralign)
      t->sh_addralign = align;
    base_of[i] = grow[g].end;
    target_of[i] = t;
    grow[g].end += s->data_offset;
    if (pass)
      s1->hot_text_end = grow[g].end;

    /* Move the section's relocations into the target's, rebased.  Under REL
     * the addends live in the copied bytes, so only r_offset changes; under
     * RELA (x86_64) the addend moves with the entry -- dropping it put every
     * rip-relative reference of a -ffunction-sections link 4 bytes off.
     * Symbol indices are global to symtab and stay valid. */
    if (s->reloc)
    {
      Section *sr = s->reloc;
      if (sr->data_offset)
      {
        int nb = sr->data_offset / sizeof(ElfW_Rel);
        ElfW_Rel *rel = (ElfW_Rel *)sr->data;
        int r;
        for (r = 0; r < nb; r++)
#if SHT_RELX == SHT_RELA
          put_elf_reloca(symtab_section, t, rel[r].r_offset + base_of[i], ELFW(R_TYPE)(rel[r].r_info),
                        ELFW(R_SYM)(rel[r].r_info), rel[r].r_addend);
#else
          put_elf_reloc(symtab_section, t, rel[r].r_offset + base_of[i], ELFW(R_TYPE)(rel[r].r_info),
                        ELFW(R_SYM)(rel[r].r_info));
#endif
      }
      s1->sections[sr->sh_num] = NULL;
      free_section(sr);
      if (!link_arena_owns(s1, sr))
        tcc_free(sr);
    }
    if (s->lazy_rels)
    {
      int nb, r;
      ElfW_Rel *rel = lazy_rels_read(s1, s, &nb);
      if (!rel)
        ret = -1;
      for (r = 0; rel && r < nb; r++)
#if SHT_RELX == SHT_RELA
        put_elf_reloca(symtab_section, t, rel[r].r_offset + base_of[i], ELFW(R_TYPE)(rel[r].r_info),
                      ELFW(R_SYM)(rel[r].r_info), rel[r].r_addend);
#else
        put_elf_reloc(symtab_section, t, rel[r].r_offset + base_of[i], ELFW(R_TYPE)(rel[r].r_info),
                      ELFW(R_SYM)(rel[r].r_info));
#endif
      tcc_free(rel);
      lazy_rels_free(s);
    }

    in->target = t;
    in->base = base_of[i];
    in->size = s->data_offset;
    in->data = s->data;
    in->data_size = split_bytes_in_memory(s);
    in->chunks = s->deferred_head;
    in++;
    s1->sections[i] = NULL;
    s->data = NULL;
    s->deferred_head = s->deferred_tail = NULL;
    free_section(s);
    if (!link_arena_owns(s1, s))
      tcc_free(s);
  }

  /* gc_sections emptied the rest of the arena's sections.  Their symbols are
   * tombstoned, and they would only have been dropped by reorder_sections. */
  if (s1->link_arena)
    for (i = 1; i < s1->nb_sections; i++)
    {
      Section *s = s1->sections[i];
      if (s && link_arena_owns(s1, s) && !s->data_offset && !(s->sh_flags & SHF_ALLOC))
      {
        s1->sections[i] = NULL;
        free_section(s);
      }
    }
  /* Relocations of a section just dropped, if they did not fit in the arena. */
  for (i = 1; i < s1->nb_sections; i++)
  {
    Section *s = s1->sections[i];
    if (s && s->sh_type == SHT_RELX && !s->data_offset && !s1->sections[s->sh_info])
    {
      s1->sections[i] = NULL;
      free_section(s);
      if (!link_arena_owns(s1, s))
        tcc_free(s);
    }
  }

  /* Retarget every symbol defined in a merged section: function symbols
   * (the thumb LSB tag survives the addition), $t/$d mapping markers, and
   * the STT_SECTION symbols DWARF relocates against (st_value 0 -> base).
   * The freed sections leave the table here, as reorder_sections would have
   * dropped them later. */
  backmap = tcc_malloc(sizeof(int) * s1->nb_sections);
  backmap[0] = 0;
  for (i = 1, nnew = 1; i < s1->nb_sections; i++)
  {
    backmap[i] = s1->sections[i] ? nnew : 0;
    if (s1->sections[i])
      s1->sections[nnew++] = s1->sections[i];
  }
  for_each_elem(symtab_section, 1, sym, ElfW(Sym))
  {
    if (sym->st_shndx < nb_sections && target_of[sym->st_shndx])
    {
      sym->st_value += base_of[sym->st_shndx];
      sym->st_shndx = backmap[target_of[sym->st_shndx]->sh_num];
    }
    else if (sym->st_shndx < s1->nb_sections)
      sym->st_shndx = backmap[sym->st_shndx];
  }
  for (i = 1; i < nnew; i++)
  {
    Section *s = s1->sections[i];
    s->sh_num = i;
    if (s->sh_type == SHT_RELX)
      s->sh_info = backmap[s->sh_info];
  }
  s1->nb_sections = nnew;
  section_ht_rebuild(s1);
  tcc_free(backmap);
  tcc_free(base_of);
  tcc_free(target_of);

  /* All gone, unless something kept a section in it: then it stays until exit. */
  if (s1->link_arena)
  {
    for (i = 1; i < s1->nb_sections && !link_arena_owns(s1, s1->sections[i]); i++)
      ;
    if (i == s1->nb_sections)
    {
      tcc_free(s1->link_arena);
      s1->link_arena = NULL;
      s1->link_arena_size = s1->link_arena_used = 0;
    }
  }

  dynarray_reset(&hot_names, &nb_hot_names);
  /* Every relocation left on disk has been read for the last time. */
  dynarray_reset(&s1->reloc_remaps, &s1->nb_reloc_remaps);
#ifdef TCC_TARGET_ARM
  text_tail = arm_hot_text_veneer_bytes(s1) + 8; /* +8: the block's alignment */
  for (i = 0; i < nb_grow; i++)
    if (grow[i].target == text_section)
      grow[i].bytes += text_tail;
#endif
  /* .text in a file (see "Spilled sections" in tccelf.c): what it had before
   * is its first piece, and only what is added after the last one, the veneers,
   * is in memory. */
  if (s1->spill_path && text_section->sh_type != SHT_NOBITS && !text_section->spill)
  {
    for (g = 0; g < nb_grow && grow[g].target != text_section; g++)
      ;
    if (g < nb_grow)
    {
      sp = tcc_mallocz(sizeof *sp);
      sp->fd = sp->src_fd = -1;
      sp->cur = -1;
      sp->path = tcc_strdup(s1->spill_path);
      sp->alloc_pieces = nb_inputs + 1;
      sp->pieces = tcc_malloc(sizeof *sp->pieces * sp->alloc_pieces);
      if (text_section->data_offset)
      {
        SpillPiece *p = &sp->pieces[sp->nb_pieces++];
        p->base = 0;
        p->size = p->data_size = text_section->data_offset;
        p->data = text_section->data;
        p->chunks = NULL;
      }
      text_section->data = NULL;
      text_section->data_allocated = 0;
    }
  }
  for (i = 0; i < nb_grow; i++)
    if (grow[i].target->sh_type != SHT_NOBITS && !(sp && grow[i].target == text_section))
      section_reserve_exact(grow[i].target, grow[i].bytes);
  for (in = inputs; in < inputs + nb_inputs; in++)
  {
    Section *t = in->target;
    if (sp && t == text_section)
    {
      if (in->size)
      {
        SpillPiece *p = &sp->pieces[sp->nb_pieces++];
        p->base = in->base;
        p->size = in->size;
        p->data = in->data;
        p->data_size = in->data_size;
        p->chunks = in->chunks;
      }
      else
        tcc_free(in->data);
      continue;
    }
    t->data_offset = in->base;
    if (in->size && t->sh_type == SHT_NOBITS)
      t->data_offset += in->size;
    else if (in->size)
    {
      unsigned char *p = section_ptr_add(t, in->size);
      if (in->chunks)
      {
        if (in->data_size)
          memcpy(p, in->data, in->data_size);
        if (deferred_chunks_read(s1, &in->chunks, p, &fd, &fd_path) < 0)
        {
          ret = -1;
          break;
        }
      }
      else
        memcpy(p, in->data, in->size);
    }
    tcc_free(in->data);
  }
  for (i = 0; ret == 0 && i < nb_grow; i++)
    grow[i].target->data_offset = grow[i].end;
  if (sp)
  {
    for (g = 0; grow[g].target != text_section; g++)
      ;
    sp->written = tcc_mallocz(sp->nb_pieces + 1);
    text_section->spill = sp;
    text_section->data_base = text_section->data_offset = grow[g].end;
    section_reserve_exact(text_section, grow[g].end + text_tail);
  }
  if (fd >= 0)
    close(fd);
  tcc_free(inputs);
  return ret;
}

#ifdef TCC_TARGET_YAFF
/* yasc error names (frontend/gen/expr/yasc_errors.c): the records every yasc
 * file puts in their own section, which libtcc1's __yasc_error_name scans
 * from __start_yasc_errname to __stop_yasc_errname.  A YAFF module has no
 * place for another section, so the records move to the end of .rodata and
 * the two symbols are defined there -- LOCAL, as __yaff_initfini, so their
 * GOT entries take the R_RELATIVE path.  The records carry no relocations.
 * The section keeps its bytes for the linker's check of the names
 * (tcc_yasc_check_error_names) but leaves the layout. */
static void yaff_merge_yasc_errname(TCCState *s1)
{
  Section *sec = have_section(s1, YASC_ERRNAME_SECTION);
  size_t start, size;
  int i, nb_syms, found_start = 0, found_stop = 0;

  if (!sec || !(sec->sh_flags & SHF_ALLOC))
    return;
  section_materialize(s1, sec);
  size = sec->data_offset;
  if (size)
  {
    section_materialize(s1, rodata_section);
    start = section_add(rodata_section, size, sec->sh_addralign > 4 ? sec->sh_addralign : 4);
    memcpy(rodata_section->data + start - rodata_section->data_base, sec->data, size);
  }
  else
    start = rodata_section->data_offset;

  nb_syms = s1->symtab->data_offset / sizeof(ElfW(Sym));
  for (i = 1; i < nb_syms; ++i)
  {
    ElfW(Sym) *sym = &((ElfW(Sym) *)s1->symtab->data)[i];
    const char *sname = (char *)s1->symtab->link->data + sym->st_name;
    const int is_start = !strcmp(sname, "__start_" YASC_ERRNAME_SECTION);
    if (!is_start && strcmp(sname, "__stop_" YASC_ERRNAME_SECTION))
      continue;
    sym->st_info = ELFW(ST_INFO)(STB_LOCAL, STT_NOTYPE);
    sym->st_value = is_start ? start : start + size;
    sym->st_size = 0;
    sym->st_shndx = rodata_section->sh_num;
    if (is_start)
      found_start = 1;
    else
      found_stop = 1;
  }
  if (!found_start)
    put_elf_sym(s1->symtab, start, 0, ELFW(ST_INFO)(STB_LOCAL, STT_NOTYPE), 0, rodata_section->sh_num,
                "__start_" YASC_ERRNAME_SECTION);
  if (!found_stop)
    put_elf_sym(s1->symtab, start + size, 0, ELFW(ST_INFO)(STB_LOCAL, STT_NOTYPE), 0, rodata_section->sh_num,
                "__stop_" YASC_ERRNAME_SECTION);

  /* out of the layout, of the writer's check and of tcc_add_linker_symbols'
     __start_/__stop_ definitions */
  sec->sh_flags &= ~SHF_ALLOC;
}
#endif

/* Output an elf, coff or binary file */
/* XXX: suppress unneeded sections */
static int elf_output_file(TCCState *s1, const char *filename)
{
  int i, ret, file_type, *sec_order;
  struct dyn_inf dyninf = {0};
  Section *interp, *dynstr, *dynamic;
  int textrel, got_sym, dt_flags_1;

  file_type = s1->output_type;
  s1->nb_errors = 0;
  ret = -1;
  interp = dynstr = dynamic = NULL;
  sec_order = NULL;
  dyninf.roinf = &dyninf._roinf;

#ifdef TCC_TARGET_YAFF
  /* A YAFF module is relocated by yasld through its GOT and the relocations
   * recorded against it.  A -static link builds no GOT unless code needs one
   * and fills the entries with final link-time addresses and no relocations,
   * so the writer either dereferenced the missing GOT (SIGSEGV on any
   * GOT-free -static link, the default output of a YasOS-configured tcc) or
   * produced a module the loader cannot relocate. */
  if (s1->output_format == TCC_OUTPUT_FORMAT_YAFF && s1->static_link)
    return tcc_error_noabort("-static cannot produce a YAFF module; "
                             "use -Wl,-oformat=elf32-littlearm for a static image");
#endif

  /* Load linker script if specified */
  if (s1->linker_script)
  {
    if (tcc_load_linker_script(s1, s1->linker_script) < 0)
      return -1;
    /* Apply linker script symbols early so they're available for resolution.
     * Values for symbols in NOLOAD sections will be updated after layout. */
    ld_apply_symbols(s1, s1->ld_script);
  }

#ifdef TCC_TARGET_ARM
  create_arm_attribute_section(s1);
#endif

#if TARGETOS_OpenBSD
  dyninf.note = create_bsd_note_section(s1, ".note.openbsd.ident", "OpenBSD");
#endif

#if TARGETOS_NetBSD
  dyninf.note = create_bsd_note_section(s1, ".note.netbsd.ident", "NetBSD");
#endif

#if TARGETOS_FreeBSD || TARGETOS_NetBSD
  dyninf.roinf = NULL;
#endif
  /* if linking, also link in runtime libraries (libc, libgcc, etc.) */
  {
    unsigned t = s1->do_bench ? tcc_getclock_us() : 0;
    tcc_add_runtime(s1);
    if (s1->do_bench)
      s1->bench_output_runtime_us += tcc_getclock_us() - t;
  }
  resolve_common_syms(s1);

#ifdef TCC_TARGET_YAFF
  /* Merge .init_array / .fini_array into .data early — before
     build_got_entries() — so that the __yaff_initfini symbol uses the
     R_RELATIVE (local) GOT path, and relocations pointing into the
     merged data are resolved naturally by relocate_sections(). */
  if (s1->output_format == TCC_OUTPUT_FORMAT_YAFF)
  {
    tcc_yaff_prepare_init_fini(s1);
    yaff_merge_yasc_errname(s1);
  }
#endif

  /* Phase 2: Garbage Collection During Loading - mark and load referenced sections */
  if (s1->gc_sections_aggressive)
  {
    tcc_gc_mark_phase(s1);
    tcc_load_referenced_sections(s1);
    tcc_free_lazy_objfiles(s1);
  }

  /* Garbage collect unused sections if requested (skip if aggressive GC already ran) */
  if (s1->gc_sections && !s1->gc_sections_aggressive)
  {
    gc_sections(s1);
  }

  /* Split input sections (.text.<fn>, and each object's own data under
   * --gc-sections) must be folded back into their canonical sections before
   * build_got/layout -- see the comment on coalesce_split_sections.  Runs
   * unconditionally: it is a no-op when no split input exists. */
  /* A .text is written to a file beside the output while it is relocated, not
   * held in memory: see "Spilled sections" in tccelf.c. */
  if (file_type != TCC_OUTPUT_MEMORY)
  {
    s1->spill_path = tcc_malloc(strlen(filename) + 10);
    strcpy(s1->spill_path, filename);
    strcat(s1->spill_path, ".text.tmp");
  }
  if (coalesce_split_sections(s1) < 0)
    goto the_end;

#ifdef TCC_TARGET_ARM
  /* Thumb branches between memory regions the script puts far apart (RAM
   * code calling flash on the RP2350) go through veneers: sized now, before
   * layout fixes the addresses. */
  if (s1->ld_script)
    arm_add_range_veneers(s1);
  arm_add_hot_text_veneers(s1);
#endif

  /* Inputs of a (NOLOAD) output section occupy memory but have no file
   * contents: the RP2350 .ram_vector_table became a PT_LOAD at 0x20000000
   * with bytes in it, which a flasher would try to write. */
  if (s1->ld_script)
  {
    int i;
    for (i = 1; i < s1->nb_sections; i++)
    {
      Section *sec = s1->sections[i];
      int pat = -1, os;
      if (!sec || !(sec->sh_flags & SHF_ALLOC) || sec->sh_type != SHT_PROGBITS)
        continue;
      os = ld_find_output_section_idx(s1, sec->name, &pat);
      if (os >= 0 && os < s1->ld_script->nb_output_sections && s1->ld_script->output_sections[os].noload)
        sec->sh_type = SHT_NOBITS;
    }
  }

  if (!s1->static_link)
  {
    if (file_type & TCC_OUTPUT_EXE)
    {
      /* allow override the dynamic loader */
      const char *elfint = getenv("LD_SO");
      if (elfint == NULL)
        elfint = DEFAULT_ELFINTERP(s1);
      /* add interpreter section only if executable.  YasOS's loader needs
       * none; a Linux executable names ld.so in PT_INTERP. */
#ifndef TCC_TARGET_X86_64
      (void)elfint;
#else
      {
        char *ptr;
        interp = new_section(s1, ".interp", SHT_PROGBITS, SHF_ALLOC);
        interp->sh_addralign = 1;
        ptr = section_ptr_add(interp, 1 + strlen(elfint));
        strcpy(ptr, elfint);
      }
#endif
      dyninf.interp = interp;
    }

    /* add dynamic symbol table */
    s1->dynsym = new_symtab(s1, ".dynsym", SHT_DYNSYM, SHF_ALLOC, ".dynstr", ".hash", SHF_ALLOC);
    /* Number of local symbols (readelf complains if not set) */
    s1->dynsym->sh_info = 1;
    dynstr = s1->dynsym->link;
    /* add dynamic section */
    dynamic = new_section(s1, ".dynamic", SHT_DYNAMIC, SHF_ALLOC | SHF_WRITE);
    dynamic->link = dynstr;
    dynamic->sh_entsize = sizeof(ElfW(Dyn));

    got_sym = build_got(s1);
    if (file_type & TCC_OUTPUT_EXE)
    {
      bind_exe_dynsyms(s1, file_type & TCC_OUTPUT_DYN);
      if (s1->nb_errors)
        goto the_end;
    }
    {
      unsigned t = s1->do_bench ? tcc_getclock_us() : 0;
      build_got_entries(s1, got_sym);
      if (s1->do_bench)
        s1->bench_output_got_us += tcc_getclock_us() - t;
    }
    if (file_type & TCC_OUTPUT_EXE)
    {
      bind_libs_dynsyms(s1);
    }
    else
    {
      /* shared library case: simply export all global symbols */
      export_global_syms(s1);
    }
#if TCC_EH_FRAME
    /* fill with initial data */
    tcc_eh_frame_hdr(s1, 0);
#endif
    dyninf.gnu_hash = create_gnu_hash(s1);
  }
  else
  {
    {
      unsigned t = s1->do_bench ? tcc_getclock_us() : 0;
      /* The veneers' two slots, even if nothing else asks for a GOT. */
      if (s1->hot_text_end && !s1->got)
        build_got(s1);
      build_got_entries(s1, 0);
      if (s1->do_bench)
        s1->bench_output_got_us += tcc_getclock_us() - t;
    }
  }
  version_add(s1);

  textrel = set_sec_sizes(s1);

  if (!s1->static_link)
  {
    /* add a list of needed dlls */
    for (i = 0; i < s1->nb_loaded_dlls; i++)
    {
      DLLReference *dllref = s1->loaded_dlls[i];
      if (dllref->level == 0)
        put_dt(dynamic, DT_NEEDED, put_elf_str(dynstr, dllref->name));
    }

    if (s1->rpath)
      put_dt(dynamic, s1->enable_new_dtags ? DT_RUNPATH : DT_RPATH, put_elf_str(dynstr, s1->rpath));

    dt_flags_1 = DF_1_NOW;
    if (file_type & TCC_OUTPUT_DYN)
    {
      if (s1->soname)
        put_dt(dynamic, DT_SONAME, put_elf_str(dynstr, s1->soname));
      /* XXX: currently, since we do not handle PIC code, we
         must relocate the readonly segments */
      if (textrel)
        put_dt(dynamic, DT_TEXTREL, 0);
      if (file_type & TCC_OUTPUT_EXE)
        dt_flags_1 = DF_1_NOW | DF_1_PIE;
    }
    put_dt(dynamic, DT_FLAGS, DF_BIND_NOW);
    put_dt(dynamic, DT_FLAGS_1, dt_flags_1);
    if (s1->symbolic)
      put_dt(dynamic, DT_SYMBOLIC, 0);

    dyninf.dynamic = dynamic;
    dyninf.dynstr = dynstr;
    /* remember offset and reserve space for 2nd call below */
    dyninf.data_offset = dynamic->data_offset;
    fill_dynamic(s1, &dyninf);
    dynamic->sh_size = dynamic->data_offset;
    dynstr->sh_size = dynstr->data_offset;
  }

  /* create and fill .shstrtab section */
  alloc_sec_names(s1, 0);
  /* this array is used to reorder sections in the output file */
  sec_order = tcc_malloc(sizeof(int) * 2 * s1->nb_sections);
  /* compute section to program header mapping */
  {
    unsigned t = s1->do_bench ? tcc_getclock_us() : 0;
    layout_sections(s1, sec_order, &dyninf);
    if (s1->do_bench)
      s1->bench_output_layout_us += tcc_getclock_us() - t;
  }

  /* Export standard linker symbols after layout (addresses now known) */
  /* Skip if linker script is loaded - it provides its own symbol definitions */
  if (!s1->ld_script)
  {
    ld_export_standard_symbols(s1);
  }

  /* Update and apply linker script symbols with final addresses */
  if (s1->ld_script)
  {
    ld_update_symbol_values(s1, s1->ld_script);
    ld_apply_symbols(s1, s1->ld_script);

    /* Fix p_paddr for LOAD segments of sections with AT > (LMA != VMA).
       The boot code copies .data from the LMA (Flash) to the VMA (RAM),
       so the ELF loader must place the content at the LMA, not the VMA. */
    if (s1->ld_script->has_loadaddrs)
    {
      LDScript *ld = s1->ld_script;
      int j, k;
      for (j = 0; j < ld->nb_output_sections; j++)
      {
        LDOutputSection *os = &ld->output_sections[j];
        if ((os->load_memory_region_idx >= 0 && os->memory_region_idx >= 0 &&
             os->load_memory_region_idx != os->memory_region_idx) ||
            os->has_load_address)
        {
          /* This output section has AT > (LMA in different region than VMA),
             or AT(lma) in its header.
             Its inputs may sit in several LOAD segments (code, read-only
             and data get their own); each keeps its offset from the
             section's start in the load image. */
          addr_t vma = ld->output_section_vmas[j], vma_end = ld->output_section_vma_ends[j];
          if (vma)
          {
            for (k = 0; k < dyninf.phnum; k++)
            {
              ElfW(Phdr) *ph = &dyninf.phdr[k];
              if (ph->p_type == PT_LOAD && ph->p_vaddr >= vma && ph->p_vaddr < vma_end)
                ph->p_paddr = ld->output_section_loadaddrs[j] + (ph->p_vaddr - vma);
            }
          }
        }
      }
    }
  }

  if (dynamic)
  {
    /* put in GOT the dynamic section address and relocate PLT */
    write32le(s1->got->data, dynamic->sh_addr);
    if (file_type == TCC_OUTPUT_EXE || (RELOCATE_DLLPLT && (file_type & TCC_OUTPUT_DYN)))
      relocate_plt(s1);
    /* relocate symbols in .dynsym now that final addresses are known */
    relocate_syms(s1, s1->dynsym, 2);
  }

  /* if building executable or DLL, then relocate each section
     except the GOT which is already relocated */
  {
    unsigned t = s1->do_bench ? tcc_getclock_us() : 0;
    relocate_syms(s1, s1->symtab, 0);
    if (s1->nb_errors != 0)
    {
      if (s1->do_bench)
        s1->bench_output_reloc_us += tcc_getclock_us() - t;
      goto the_end;
    }
#ifdef TCC_TARGET_ARM
    arm_hot_text_fill_got(s1);
#endif
    relocate_sections(s1);
    if (s1->do_bench)
      s1->bench_output_reloc_us += tcc_getclock_us() - t;
    if (s1->nb_errors != 0)
      goto the_end;
  }
  if (dynamic)
  {
    update_reloc_sections(s1, &dyninf);
    dynamic->data_offset = dyninf.data_offset;
    fill_dynamic(s1, &dyninf);
  }
  /* Perform relocation to GOT or PLT entries */
  if (file_type == TCC_OUTPUT_EXE && s1->static_link)
    fill_got(s1);
  else if (s1->got)
    fill_local_got_entries(s1);

  if (dyninf.gnu_hash)
    update_gnu_hash(s1, dyninf.gnu_hash);

  reorder_sections(s1, sec_order);
#if TCC_EH_FRAME
  /* fill with final data */
  tcc_eh_frame_hdr(s1, 1);
#endif
  /* Create the ELF file with name 'filename' */
  {
    unsigned t = s1->do_bench ? tcc_getclock_us() : 0;
    ret = tcc_write_elf_file(s1, filename, dyninf.phnum, dyninf.phdr);
    if (s1->do_bench)
      s1->bench_output_write_us += tcc_getclock_us() - t;
  }
the_end:
  section_spill_free(text_section);
  tcc_free(s1->spill_path);
  s1->spill_path = NULL;
  tcc_free(sec_order);
  tcc_free(dyninf.phdr);
  return ret;
}
#endif /* ndef ELF_OBJ_ONLY */

/* Allocate strings for section names */
static void alloc_sec_names(TCCState *s1, int is_obj)
{
  int i;
  Section *s, *strsec;

  strsec = new_section(s1, ".shstrtab", SHT_STRTAB, 0);
  put_elf_str(strsec, "");
  for (i = 1; i < s1->nb_sections; i++)
  {
    s = s1->sections[i];
    if (is_obj)
      s->sh_size = s->data_offset;
    if (s->sh_size || s == strsec || (s->sh_flags & SHF_ALLOC) || is_obj)
      s->sh_name = put_elf_str(strsec, s->name);
  }
  strsec->sh_size = strsec->data_offset;
}

/* Output an elf .o file */
/* ---- .text out of memory while it is generated ------------------------
 *
 * A function's compile reads none of the code before it: codegen appends at
 * the end, and only identical code folding compares a new body with an older
 * one.  So in an object split by function (split_text_by_function), what
 * earlier functions left in .text goes to the internal spill file whenever a
 * function starts with more than TEXT_WINDOW_MIN of it in memory, and .text
 * keeps a window from there on (Section.data_bias).  Once every function is
 * generated, text_window_unspill_all reads it all back for the passes that
 * reshape it and for the writer.  A Zig kernel compile's largest function ran
 * with 0.22 MB of earlier code in memory. */
typedef struct TextPiece
{
  unsigned long off, size;
  long file_off;
} TextPiece;

#ifndef TEXT_WINDOW_MIN
#define TEXT_WINDOW_MIN (16 * 1024)
#endif

ST_FUNC void text_window_spill(TCCState *s1)
{
  Section *t = text_section;
  if (!s1->text_split_pending || s1->text_window_done || !tcc_spill_active() || cur_text_section != t)
    return;
  const unsigned long from = t->data_bias, to = t->data_offset;
  if (to - from < TEXT_WINDOW_MIN)
    return;
  long fo = tcc_spill_append(t->data + from, to - from);
  if (fo < 0)
    return;
  if (s1->nb_text_pieces == s1->cap_text_pieces)
  {
    s1->cap_text_pieces = s1->cap_text_pieces ? s1->cap_text_pieces * 2 : 32;
    s1->text_pieces = tcc_realloc(s1->text_pieces, sizeof(TextPiece) * s1->cap_text_pieces);
  }
  s1->text_pieces[s1->nb_text_pieces++] = (TextPiece){from, to - from, fo};
  const unsigned long cap = 4096 - 16;
  unsigned char *w = tcc_mallocz(cap);
  tcc_free(t->data + from);
  t->data = w - to;
  t->data_bias = to;
  t->data_allocated = to + cap;
}

/* SIZE bytes of SEC at OFF, wherever they are: in memory, or read from the
 * spill file into *TMP (which the caller frees). */
ST_FUNC const unsigned char *text_window_bytes(TCCState *s1, Section *sec, unsigned long off, unsigned long size,
                                               unsigned char **tmp)
{
  *tmp = NULL;
  if (sec != text_section || off >= sec->data_bias)
    return sec->data + off;
  unsigned char *buf = *tmp = tcc_malloc(size ? size : 1);
  for (int i = 0; i < s1->nb_text_pieces && size; i++)
  {
    TextPiece *p = &s1->text_pieces[i];
    if (off + size <= p->off || off >= p->off + p->size)
      continue;
    unsigned long a = off > p->off ? off : p->off, e = off + size < p->off + p->size ? off + size : p->off + p->size;
    tcc_spill_read(p->file_off + (long)(a - p->off), buf + (a - off), e - a);
  }
  if (off + size > sec->data_bias)
    memcpy(buf + (sec->data_bias - off), sec->data + sec->data_bias, off + size - sec->data_bias);
  return buf;
}

ST_FUNC void text_window_unspill_all(TCCState *s1)
{
  Section *t = text_section;
  s1->text_window_done = 1;
  if (!t || !t->data_bias)
    return;
  const unsigned long b = t->data_bias;
  unsigned char *full = tcc_malloc(t->data_allocated);
  for (int i = 0; i < s1->nb_text_pieces; i++)
  {
    TextPiece *p = &s1->text_pieces[i];
    tcc_spill_read(p->file_off, full + p->off, p->size);
  }
  memcpy(full + b, t->data + b, t->data_allocated - b);
  tcc_free(t->data + b);
  t->data = full;
  t->data_bias = 0;
  tcc_free(s1->text_pieces);
  s1->text_pieces = NULL;
  s1->nb_text_pieces = s1->cap_text_pieces = 0;
}

/* A 2-byte pad at OFF in .text (see TCCState.split_pads).  Pads come in
 * address order but for an erase's filler, which is inserted where it goes. */
ST_FUNC void split_pad_note(TCCState *s1, unsigned off)
{
  if (s1->nb_split_pads == s1->cap_split_pads)
  {
    s1->cap_split_pads = s1->cap_split_pads ? s1->cap_split_pads * 2 : 64;
    s1->split_pads = tcc_realloc(s1->split_pads, sizeof(unsigned) * s1->cap_split_pads);
  }
  int i = s1->nb_split_pads++;
  while (i > 0 && s1->split_pads[i - 1] > off)
  {
    s1->split_pads[i] = s1->split_pads[i - 1];
    i--;
  }
  s1->split_pads[i] = off;
}

/* A function emitted into .text at START with alignment ALIGN (see
 * TCCState.split_align_starts).  A duplicate start keeps the larger
 * alignment: a re-emitted function is noted again at its new start. */
ST_FUNC void split_align_note(TCCState *s1, unsigned start, unsigned align)
{
  int i;
  if (s1->nb_split_aligns == s1->cap_split_aligns)
  {
    s1->cap_split_aligns = s1->cap_split_aligns ? s1->cap_split_aligns * 2 : 64;
    s1->split_align_starts = tcc_realloc(s1->split_align_starts, sizeof(unsigned) * s1->cap_split_aligns);
    s1->split_aligns = tcc_realloc(s1->split_aligns, sizeof(unsigned) * s1->cap_split_aligns);
  }
  i = s1->nb_split_aligns++;
  while (i > 0 && s1->split_align_starts[i - 1] > start)
  {
    s1->split_align_starts[i] = s1->split_align_starts[i - 1];
    s1->split_aligns[i] = s1->split_aligns[i - 1];
    i--;
  }
  if (i > 0 && s1->split_align_starts[i - 1] == start)
  {
    if (align > s1->split_aligns[i - 1])
      s1->split_aligns[i - 1] = align;
    s1->nb_split_aligns--;
  }
  else
  {
    s1->split_align_starts[i] = start;
    s1->split_aligns[i] = align;
  }
}

/* .text lost [START, START + SIZE), the tail moving down by SHIFT: the pads
 * follow, those inside go, and filler the erase leaves becomes one.  The
 * per-function alignments follow the same way; one inside the erased range
 * goes, and the function's re-emission notes it again. */
ST_FUNC void split_pads_erased(TCCState *s1, unsigned start, unsigned size, unsigned shift)
{
  int k = 0;
  for (int i = 0; i < s1->nb_split_pads; i++)
  {
    unsigned p = s1->split_pads[i];
    if (p >= start + size)
      s1->split_pads[k++] = p - shift;
    else if (p + 2 <= start)
      s1->split_pads[k++] = p;
  }
  s1->nb_split_pads = k;
  if (size - shift == 2)
    split_pad_note(s1, start);
  {
    int j = 0;
    for (int i = 0; i < s1->nb_split_aligns; i++)
    {
      unsigned st = s1->split_align_starts[i];
      if (st >= start + size)
      {
        s1->split_align_starts[j] = st - shift;
        s1->split_aligns[j] = s1->split_aligns[i];
        j++;
      }
      else if (st < start)
      {
        s1->split_align_starts[j] = st;
        s1->split_aligns[j] = s1->split_aligns[i];
        j++;
      }
    }
    s1->nb_split_aligns = j;
  }
}

static int split_is_pad(TCCState *s1, unsigned off)
{
  int lo = 0, hi = s1->nb_split_pads - 1;
  while (lo <= hi)
  {
    int mid = (lo + hi) >> 1;
    if (s1->split_pads[mid] == off)
      return 1;
    if (s1->split_pads[mid] < off)
      lo = mid + 1;
    else
      hi = mid - 1;
  }
  return 0;
}

/* -ffunction-sections into an object (function_text_section): the functions
 * were generated into .text; give each its own section now.  A function runs
 * from its symbol to the next function's -- its literal pool and padding go
 * with it -- and every symbol and relocation in that range moves with it,
 * relative to the new section.  Without debug info nothing refers to .text
 * itself (only DWARF uses section symbols), so that is all there is to move.
 * Anything before the first function stays in .text.  The functions start on
 * a word, as their literal pools assume; if one did not, the object keeps one
 * .text. */
static int split_cmp_addr(const void *a, const void *b)
{
  addr_t x = *(const addr_t *)a, y = *(const addr_t *)b;
  return (x > y) - (x < y);
}

static void split_pads_free(TCCState *s1)
{
  tcc_free(s1->split_pads);
  s1->split_pads = NULL;
  s1->nb_split_pads = s1->cap_split_pads = 0;
}

static void split_aligns_free(TCCState *s1)
{
  tcc_free(s1->split_align_starts);
  tcc_free(s1->split_aligns);
  s1->split_align_starts = s1->split_aligns = NULL;
  s1->nb_split_aligns = s1->cap_split_aligns = 0;
}

/* The alignment a function at START in .text asked for, or 4 (the word
 * literal pools assume) when none was noted. */
static unsigned split_align_for(TCCState *s1, addr_t start)
{
  int lo = 0, hi = s1->nb_split_aligns - 1;
  while (lo <= hi)
  {
    int mid = (lo + hi) >> 1;
    if (s1->split_align_starts[mid] == start)
      return s1->split_aligns[mid];
    if (s1->split_align_starts[mid] < start)
      lo = mid + 1;
    else
      hi = mid - 1;
  }
  return 4;
}

static void split_text_by_function(TCCState *s1)
{
  Section *text = text_section, *rel = text_section->reloc;
  ElfW(Sym) *syms = (ElfW(Sym) *)symtab_section->data;
  int nsyms = symtab_section->data_offset / sizeof(ElfW(Sym));
  addr_t end = text->data_offset;
  addr_t *starts = tcc_malloc(sizeof(addr_t) * (nsyms + 1));
  int *first = NULL, n = 0;

  for (int i = 1; i < nsyms; i++)
    if (syms[i].st_shndx == text->sh_num && ELFW(ST_TYPE)(syms[i].st_info) == STT_FUNC)
      starts[n++] = syms[i].st_value & TCC_CODE_ADDR_MASK;
  tcc_qsort(starts, n, sizeof(addr_t), split_cmp_addr);
  int k = 0;
  for (int i = 0; i < n; i++)
    if (starts[i] < end && (k == 0 || starts[i] != starts[k - 1]))
      starts[k++] = starts[i];
  n = k;
  for (int i = 0; i < n; i++)
    if (starts[i] & 3)
      n = 0; /* not word-aligned: keep one .text */
  if (n == 0)
  {
    tcc_free(starts);
    split_pads_free(s1);
    split_aligns_free(s1);
    return;
  }
  starts[n] = end;
  /* each range's name: the first function symbol found at its start */
  first = tcc_mallocz(sizeof(int) * n);
  for (int i = 1; i < nsyms; i++)
  {
    if (syms[i].st_shndx != text->sh_num || ELFW(ST_TYPE)(syms[i].st_info) != STT_FUNC)
      continue;
    addr_t a = syms[i].st_value & TCC_CODE_ADDR_MASK;
    int lo = 0, hi = n - 1;
    while (lo < hi)
    {
      int mid = (lo + hi + 1) >> 1;
      if (starts[mid] <= a)
        lo = mid;
      else
        hi = mid - 1;
    }
    if (starts[lo] == a && !first[lo])
      first[lo] = i;
  }
  Section **secs = tcc_malloc(sizeof(Section *) * n);
  const char *strtab = (const char *)symtab_section->link->data;
  for (int r = 0; r < n; r++)
  {
    char name[300];
    snprintf(name, sizeof name, ".text.%s", strtab + syms[first[r]].st_name);
    Section *sec = new_section(s1, name, SHT_PROGBITS, text->sh_flags);
    /* Only this function's own alignment: text->sh_addralign is the
     * largest of every function generated into .text, and giving it to
     * all of them made the link pad every function to it. */
    sec->sh_addralign = split_align_for(s1, starts[r]);
    unsigned long size = starts[r + 1] - starts[r];
    /* a pad before the next function (or at the end) is no part of this one */
    if (size >= 2 && split_is_pad(s1, starts[r + 1] - 2))
      size -= 2;
    if (size)
      memcpy(section_ptr_add(sec, size), text->data + starts[r], size);
    secs[r] = sec;
  }
  /* the range an address in .text falls in, or -1 before the first function */
  for (int i = 1; i < nsyms; i++)
  {
    ElfW(Sym) *e = &syms[i];
    if (e->st_shndx != text->sh_num)
      continue;
    addr_t a = ELFW(ST_TYPE)(e->st_info) == STT_FUNC ? e->st_value & TCC_CODE_ADDR_MASK : e->st_value;
    if (a < starts[0])
      continue;
    int lo = 0, hi = n - 1;
    while (lo < hi)
    {
      int mid = (lo + hi + 1) >> 1;
      if (starts[mid] <= a)
        lo = mid;
      else
        hi = mid - 1;
    }
    e->st_shndx = secs[lo]->sh_num;
    e->st_value -= starts[lo];
  }
  if (rel)
  {
    ElfW_Rel *r0 = (ElfW_Rel *)rel->data, *rend = (ElfW_Rel *)(rel->data + rel->data_offset), *keep = r0;
    int nrel = rend - r0;
    ElfW_Rel *copy = tcc_malloc(sizeof(ElfW_Rel) * (nrel ? nrel : 1));
    memcpy(copy, r0, sizeof(ElfW_Rel) * nrel);
    for (int j = 0; j < nrel; j++)
    {
      ElfW_Rel *x = &copy[j];
      addr_t a = x->r_offset;
      if (a < starts[0])
      {
        *keep++ = *x;
        continue;
      }
      int lo = 0, hi = n - 1;
      while (lo < hi)
      {
        int mid = (lo + hi + 1) >> 1;
        if (starts[mid] <= a)
          lo = mid;
        else
          hi = mid - 1;
      }
#if SHT_RELX == SHT_RELA
      addr_t addend = x->r_addend;
#else
      addr_t addend = 0;
#endif
      put_elf_reloca(symtab_section, secs[lo], a - starts[lo], ELFW(R_TYPE)(x->r_info), ELFW(R_SYM)(x->r_info), addend);
    }
    rel->data_offset = (unsigned char *)keep - rel->data;
    tcc_free(copy);
  }
  text->data_offset = starts[0];
  split_pads_free(s1);
  split_aligns_free(s1);
  tcc_free(secs);
  tcc_free(first);
  tcc_free(starts);
}

static int elf_output_obj(TCCState *s1, const char *filename)
{
  Section *s;
  int i, ret, file_offset;
  s1->nb_errors = 0;
#ifdef TCC_TARGET_ARM
  /* Objects carry the EABI attributes the linked image does: other linkers
   * read Tag_CPU_arch from every input, and lld took an untagged object for
   * ARMv4T and rejected the Thumb-2 branch relocations the assembler left. */
  if (!have_section(s1, ".ARM.attributes"))
    create_arm_attribute_section(s1);
#endif
  text_window_unspill_all(s1);
  if (s1->text_split_pending)
    split_text_by_function(s1);
  /* Allocate strings for section names */
  alloc_sec_names(s1, 1);
  file_offset = (sizeof(ElfW(Ehdr)) + 3) & -4;
  file_offset += s1->nb_sections * sizeof(ElfW(Shdr));
  for (i = 1; i < s1->nb_sections; i++)
  {
    s = s1->sections[i];
    file_offset = (file_offset + 15) & -16;
    s->sh_offset = file_offset;
    if (s->sh_type != SHT_NOBITS)
      file_offset += s->sh_size;
  }
  /* Create the ELF file with name 'filename' */
  {
    unsigned t = s1->do_bench ? tcc_getclock_us() : 0;
    ret = tcc_write_elf_file(s1, filename, 0, NULL);
    if (s1->do_bench)
      s1->bench_output_write_us += tcc_getclock_us() - t;
  }
  return ret;
}

LIBTCCAPI int tcc_output_file(TCCState *s, const char *filename)
{
  /* A link wants all the memory there is; it does not touch the IR. */
  if (s->output_type != TCC_OUTPUT_OBJ)
    tcc_hot_release();
  unsigned output_start = 0;
  int ret;

  if (s->do_bench)
    output_start = tcc_getclock_us();

  if (s->test_coverage)
    tcc_tcov_add_file(s, filename);
  /* -Wcross-tu: every unit is in: compare their globals' types */
  if (s->output_type != TCC_OUTPUT_OBJ && s->nb_typesigs)
  {
    int errors = s->nb_errors;
    tcc_typesig_check(s);
    if (s->nb_errors != errors)
      return -1;
  }
  /* -Wtainted-format: the flows from one unit into another */
  if (s->output_type != TCC_OUTPUT_OBJ && s->taint_link_size)
  {
    int errors = s->nb_errors;
    tcc_taint_link_check(s);
    if (s->nb_errors != errors)
      return -1;
  }
  if (s->output_type == TCC_OUTPUT_OBJ)
    ret = elf_output_obj(s, filename);
#ifdef TCC_TARGET_PE
  else
    ret = pe_output_file(s, filename);
#elif defined TCC_TARGET_MACHO
  else
    ret = macho_output_file(s, filename);
#else
  else
    ret = elf_output_file(s, filename);
#endif
  if (s->do_bench)
  {
    unsigned elapsed = tcc_getclock_us() - output_start;
    s->bench_output_time += elapsed;
    s->bench_output_count++;
    tcc_bench_log(s, "output", filename, elapsed);
  }
  return ret;
}
