/*
 *  TCC - Tiny C Compiler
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

#include "tcc.h"

#include <stdbool.h>
#ifndef _WIN32
#include <dirent.h>
#endif

#include "memory/unique_ptr.h"
#include "tccyaff.h"

static const char *yaff_lib_read_exports(int fd, const YaffHeader *header, YaffLib *lib);
static void yaff_lib_free(YaffLib *lib);

#define TCC_YAFF_MAX_SYMBOL_ENTRY_SIZE 255

#define SHF_DYNSYM 0x40000000

// This implementation is based on elf hashing function
uint32_t tcc_yaff_hash(const char *name)
{
  uint32_t h = 0, g;
  while (*name)
  {
    h = (h << 4) + *name++;
    if ((g = h & 0xf0000000))
    {
      h ^= g >> 24;
      h &= ~g;
    }
  }
  return h;
}

void tcc_allocate_hash_table(YaffHashTable *ht, uint32_t number_of_buckets, uint32_t count)
{
  ht->nbucket = number_of_buckets;
  ht->nchain = count;
  unique_ptr_reset(ht->bucket, tcc_mallocz(ht->nbucket * sizeof(uint32_t)));
  unique_ptr_reset(ht->chain, tcc_mallocz(ht->nchain * sizeof(uint32_t)));
}

void tcc_add_hash_entry(YaffHashTable *ht, const char *name, uint32_t i)
{
  uint32_t h = tcc_yaff_hash(name);
  uint32_t b = h % ht->nbucket;
  if (ht->bucket[b] == 0)
  {
    ht->bucket[b] = i;
  }
  else
  {
    uint32_t idx = ht->bucket[b];
    while (ht->chain[idx] != 0)
      idx = ht->chain[idx];
    ht->chain[idx] = i;
  }
}

void tcc_free_hash_table(YaffHashTable *ht)
{
  unique_ptr_reset(ht->bucket, NULL);
  unique_ptr_reset(ht->chain, NULL);
  ht->nbucket = 0;
  ht->nchain = 0;
}

void tcc_write_hash_table(YaffHashTable *ht, FILE *f)
{
  fwrite(&ht->nbucket, 1, sizeof(uint32_t), f);
  fwrite(&ht->nchain, 1, sizeof(uint32_t), f);
  fwrite(ht->bucket, sizeof(uint32_t), ht->nbucket, f);
  fwrite(ht->chain, sizeof(uint32_t), ht->nchain, f);
}

uint32_t tcc_yaff_align(YaffHeader *header, uint32_t size)
{
  return (size + header->alignment - 1) & ~(header->alignment - 1);
}

/* Predicate: is `sym` an exported (defined, externally-visible) symbol?
 *
 * Deliberately written as a sequence of early returns rather than one folded
 * boolean expression.  The inline `st_shndx==UNDEF || (bind!=...) || (vis!=...)`
 * form is miscompiled by the self-hosting armv8m cross: at -O1 it tail-merges
 * the short-circuit skip branches onto the final `vis != PROTECTED` compare's
 * conditional branch, so the UNDEF case reaches that branch with stale flags
 * (Z=1) and falls through to "keep" instead of skipping.  That kept imported
 * (UNDEF) symbols in tcc_yaff_write_exported_symbols_lookup, computing the
 * exported-symbol lookup offsets from the wrong (imported) name lengths and
 * corrupting symbol resolution at load time (see tests2/104_inline).  Each
 * `return 0` materializes the result and branches unconditionally, so even if
 * the cross merges them the shared block carries no flag dependency. */
static int tcc_yaff_sym_is_exported(ElfW(Sym) *sym)
{
  unsigned vis, bind;
  if (sym->st_shndx == SHN_UNDEF)
    return 0;
  bind = ELFW(ST_BIND)(sym->st_info);
  if (bind != STB_GLOBAL && bind != STB_WEAK)
    return 0;
  vis = ELFW(ST_VISIBILITY)(sym->st_other);
  if (vis != STV_DEFAULT && vis != STV_PROTECTED)
    return 0;
  return 1;
}

const char *tcc_parse_object_name(YaffHeader *header)
{
  return (const char *)(header) + sizeof(YaffHeader);
}

uint32_t tcc_get_offset_to_imported_libraries(YaffHeader *header)
{
  const uint32_t name_length = strlen(tcc_parse_object_name(header)) + 1;
  /* header, name (padded), architecture section (padded), then the table. */
  return sizeof(YaffHeader) + tcc_yaff_align(header, name_length) +
         tcc_yaff_align(header, (uint32_t)sizeof(YaffArchSection));
}

/* Describe the machine the emitted code needs, for the architecture section.
 *
 * The mapping is keyed on what -mfpu named rather than on which operations the
 * backend currently inlines: the module also carries the FP runtime it links
 * against (librp2350fp / libvfpv4sp), whose instructions are part of the
 * image's requirements, and "which ops are inline today" moves between
 * compiler versions while "this part has a DCP" does not.
 *
 * -mfloat-abi=soft emits no FP instructions whatever -mfpu says, and an
 * unresolved ARM_FPU_AUTO lands on the soft tables in the backend
 * (arm_determine_fpu_config); both mean "requires nothing". */
static void tcc_yaff_fill_arch_section(TCCState *s1, const YaffHeader *header, YaffArchSection *out)
{
  memset(out, 0, sizeof(*out));
  out->size = (uint16_t)(s1->hot_text_end ? sizeof(YaffHotTextArchSection) : sizeof(YaffArchSection));
  out->arch = (uint8_t)header->arch;
  out->flags = YAFF_ARCH_FLAG_EXACT_THUMB;

#if !defined(TCC_TARGET_ARM) && !defined(TCC_TARGET_ARM_THUMB)
  /* Only the ARM backends carry an FP configuration; elsewhere the section
   * still exists (so the layout is uniform) but requires nothing. */
  (void)s1;
  out->fpu = YAFF_FPU_NONE;
  out->float_abi = YAFF_FLOAT_ABI_SOFT;
  out->required_features = 0;
#else
  switch (s1->float_abi)
  {
  case ARM_HARD_FLOAT:
    out->float_abi = YAFF_FLOAT_ABI_HARD;
    break;
  case ARM_SOFT_FLOAT:
    out->float_abi = YAFF_FLOAT_ABI_SOFT;
    break;
  default:
    out->float_abi = YAFF_FLOAT_ABI_SOFTFP;
    break;
  }

  if (s1->float_abi == ARM_SOFT_FLOAT)
  {
    out->fpu = YAFF_FPU_NONE;
    out->required_features = 0;
    return;
  }

  switch (s1->fpu_type)
  {
  case ARM_FPU_FPV4_SP_D16:
    out->fpu = YAFF_FPU_FPV4_SP_D16;
    out->required_features = YAFF_ARCH_FEATURE_FPU_SP;
    break;
  case ARM_FPU_FPV5_SP_D16:
    out->fpu = YAFF_FPU_FPV5_SP_D16;
    out->required_features = YAFF_ARCH_FEATURE_FPU_SP;
    break;
  case ARM_FPU_FPV5_D16:
    out->fpu = YAFF_FPU_FPV5_D16;
    out->required_features = YAFF_ARCH_FEATURE_FPU_SP | YAFF_ARCH_FEATURE_FPU_DP;
    break;
  case ARM_FPU_RP2350:
    out->fpu = YAFF_FPU_RP2350;
    out->required_features = YAFF_ARCH_FEATURE_FPU_SP | YAFF_ARCH_FEATURE_DCP;
    break;
  case ARM_FPU_VFP:
    out->fpu = YAFF_FPU_VFP;
    out->required_features = YAFF_ARCH_FEATURE_FPU_SP | YAFF_ARCH_FEATURE_FPU_DP;
    break;
  case ARM_FPU_VFPV3:
    out->fpu = YAFF_FPU_VFPV3;
    out->required_features = YAFF_ARCH_FEATURE_FPU_SP | YAFF_ARCH_FEATURE_FPU_DP;
    break;
  case ARM_FPU_VFPV4:
    out->fpu = YAFF_FPU_VFPV4;
    out->required_features = YAFF_ARCH_FEATURE_FPU_SP | YAFF_ARCH_FEATURE_FPU_DP;
    break;
  case ARM_FPU_NEON:
    out->fpu = YAFF_FPU_NEON;
    out->required_features = YAFF_ARCH_FEATURE_FPU_SP | YAFF_ARCH_FEATURE_FPU_DP;
    break;
  case ARM_FPU_NEON_VFPV4:
    out->fpu = YAFF_FPU_NEON_VFPV4;
    out->required_features = YAFF_ARCH_FEATURE_FPU_SP | YAFF_ARCH_FEATURE_FPU_DP;
    break;
  case ARM_FPU_NEON_FP_ARMV8:
    out->fpu = YAFF_FPU_NEON_FP_ARMV8;
    out->required_features = YAFF_ARCH_FEATURE_FPU_SP | YAFF_ARCH_FEATURE_FPU_DP;
    break;
  case ARM_FPU_NONE:
  case ARM_FPU_AUTO:
  default:
    out->fpu = YAFF_FPU_NONE;
    out->required_features = 0;
    break;
  }
#endif
}

/* Load a YAFF shared library WITHOUT interning any of its exported symbols.
   Instead read the library's own on-disk exported-symbol tables — the name/
   value region, the index->offset lookup table, and the name hash — and keep
   them so tcc_yaff_resolve can look a symbol up by name on demand, interning
   only the handful the link actually references.  All reads are bounded by
   header offsets (no lseek(SEEK_END), which broke on-device). */
ST_FUNC int tcc_load_yaff(TCCState *s1, int fd, const char *filename, int level)
{
  const char *soname = tcc_basename(filename);
  YaffHeader header;
  full_read(fd, &header, sizeof(YaffHeader));
  if (memcmp(header.magic, "YAFF", 4) != 0)
    return tcc_error_noabort("not a valid YAFF file");
  /* The loader refuses it, so linking against it would only move the error. */
  if (header.yaff_version != YAFF_VERSION)
    return tcc_error_noabort("'%s': YAFF version %d, this toolchain writes %d; rebuild it", filename,
                             header.yaff_version, YAFF_VERSION);

  if (header.exported_symbols_amount > 0)
  {
    YaffLib lib;
    const char *err = yaff_lib_read_exports(fd, &header, &lib);
    if (err)
    {
      yaff_lib_free(&lib);
      return tcc_error_noabort("%s", err);
    }
    /* Registered only once fully read: a half-filled entry would be walked by
       tcc_yaff_resolve. */
    s1->yaff_libs = tcc_realloc(s1->yaff_libs, (s1->nb_yaff_libs + 1) * sizeof(YaffLib));
    s1->yaff_libs[s1->nb_yaff_libs++] = lib;
  }

  /* if the dll is already loaded, do not load it */
  tcc_add_dllref(s1, soname, level);

  return 0;
}

/* Read a library's exported-symbol tables into `lib` (zeroed here).  Returns
   NULL on success or a message naming the short read; the partial buffers are
   left for yaff_lib_free. */
static const char *yaff_lib_read_exports(int fd, const YaffHeader *header, YaffLib *lib)
{
  unsigned int region_size, hdr2[2], nbucket, nchain, lookup_size, chain_bytes, i;

  memset(lib, 0, sizeof(*lib));
  /* lookup entries are u16 offsets and the hash is walked by index: more
     symbols than that cannot be a library this toolchain wrote. */
  if (header->exported_symbols_amount > 0xFFFF)
    return "corrupt YAFF export count";
  lib->nsyms = header->exported_symbols_amount;

  /* name/value region: [exported_symbols_offset, imported_symbols_lookup_offset) */
  if (header->imported_symbols_lookup_offset < header->exported_symbols_offset)
    return "corrupt YAFF export region bounds";
  region_size = header->imported_symbols_lookup_offset - header->exported_symbols_offset;
  if (region_size > 0x100000)
    return "corrupt YAFF export region size";
  /* +1: a NUL after the region so strlen/strcmp on a name that lost its
     terminator stay inside the buffer. */
  lib->region = tcc_malloc(region_size + 1);
  lib->region[region_size] = 0;
  lseek(fd, header->exported_symbols_offset, SEEK_SET);
  if ((unsigned)full_read(fd, lib->region, region_size) != region_size)
    return "short read of YAFF export region";

  /* index -> region byte-offset lookup table (one u16 per exported symbol) */
  lookup_size = lib->nsyms * sizeof(unsigned short);
  lib->lookup = tcc_malloc(lookup_size);
  lseek(fd, header->exported_symbols_lookup_offset, SEEK_SET);
  if ((unsigned)full_read(fd, lib->lookup, lookup_size) != lookup_size)
    return "short read of YAFF export lookup";
  for (i = 0; i < lib->nsyms; i++)
    if ((unsigned)lib->lookup[i] + sizeof(YaffSymbolEntry) > region_size)
      return "corrupt YAFF export lookup entry";

  /* name hash: [nbucket, nchain, bucket[nbucket], chain[nchain]] (self-sized) */
  lseek(fd, header->exported_symbols_hash_table_offset, SEEK_SET);
  if ((unsigned)full_read(fd, hdr2, sizeof(hdr2)) != sizeof(hdr2))
    return "short read of YAFF hash header";
  nbucket = hdr2[0];
  nchain = hdr2[1];
  /* chain[] is indexed by symbol index; nbucket == 0 divides in the lookup. */
  if (nbucket == 0 || nbucket > 0x100000 || nchain < lib->nsyms || nchain > 0x100000)
    return "corrupt YAFF hash table header";
  chain_bytes = (nbucket + nchain) * sizeof(unsigned int);
  lib->hash = tcc_malloc((2 + nbucket + nchain) * sizeof(unsigned int));
  lib->hash[0] = nbucket;
  lib->hash[1] = nchain;
  if ((unsigned)full_read(fd, lib->hash + 2, chain_bytes) != chain_bytes)
    return "short read of YAFF hash table";
  return NULL;
}

static void yaff_lib_free(YaffLib *lib)
{
  tcc_free(lib->region);
  tcc_free(lib->lookup);
  tcc_free(lib->hash);
}

/* The export entry of `name` in `lib`, found through the on-disk name hash
   (`h` = tcc_yaff_hash(name)), or NULL. */
static YaffSymbolEntry *yaff_lib_find(const YaffLib *lib, unsigned int h, const char *name)
{
  unsigned int nbucket = lib->hash[0];
  unsigned int *bucket = lib->hash + 2;
  unsigned int *chain = lib->hash + 2 + nbucket;
  unsigned int i;
  for (i = bucket[h % nbucket]; i != 0; i = chain[i])
  {
    YaffSymbolEntry *e;
    if (i >= lib->nsyms)
      break; /* corrupt chain guard */
    e = (YaffSymbolEntry *)(lib->region + lib->lookup[i]);
    if (strcmp((const char *)e + sizeof(YaffSymbolEntry), name) == 0)
      return e;
  }
  return NULL;
}

/* Resolve `name` against the loaded YAFF libraries via their on-disk hash
   tables, interning a hit into dynsymtab_section.  Returns the dynsymtab index
   (>0) or 0 if no loaded library exports it. */
ST_FUNC int tcc_yaff_resolve(TCCState *s1, const char *name)
{
  unsigned int h;
  int li;
  if (!s1->nb_yaff_libs)
    return 0; /* nothing to hash the name for */
  h = tcc_yaff_hash(name);
  for (li = 0; li < s1->nb_yaff_libs; li++)
  {
    YaffSymbolEntry *e = yaff_lib_find(&s1->yaff_libs[li], h, name);
    if (e)
      return set_elf_sym(s1->dynsymtab_section, e->offset, 1,
                         ELFW(ST_INFO)(e->weak ? STB_WEAK : STB_GLOBAL,
                                       e->section == YAFF_SECTION_CODE ? STT_FUNC : STT_NOTYPE),
                         STV_DEFAULT, 1, (const char *)e + sizeof(YaffSymbolEntry));
  }
  return 0;
}

/* -fmodule-local-calls import set: which undefined functions will a link bind
   to a shared library?  The compiler needs to know while it still emits the
   call, so it reads the export tables of every lib*.so in the library paths
   (the sysroot's /usr/lib for the cross and the device's /usr/lib for the
   native tcc) the first time it asks.  A name a library exports is an import
   -- unless libtcc1.a (or a statically linked FP runtime) defines it too:
   tcc_add_runtime pulls that archive before the shared libraries resolve
   anything, so its member is what the call binds to (toybox's __tcc_memmove is in its own .text although libc.so
   exports the name).  Classifying an in-module function as an import only
   keeps a reload the call did not need; the other direction is what
   R_ARM_YASOS_LOCAL_CALL catches at link time. */
static unsigned int yaff_import_hash_at(const YaffImportLib *lib, unsigned int k)
{
  return lib->wide ? ((const unsigned int *)lib->hash)[k] : ((const unsigned short *)lib->hash)[k];
}

/* yaff_lib_find over the boiled-down tables: the same walk, the same guard. */
static int yaff_import_lib_has(const YaffImportLib *lib, unsigned int h, const char *name)
{
  unsigned int i;
  if (!lib->nbucket)
    return 0;
  for (i = yaff_import_hash_at(lib, h % lib->nbucket); i != 0; i = yaff_import_hash_at(lib, lib->nbucket + i))
  {
    if (i >= lib->nsyms)
      break; /* corrupt chain guard */
    if (strcmp(lib->names + lib->lookup[i] + lib->bias, name) == 0)
      return 1;
  }
  return 0;
}

static int yaff_import_lib_same(const YaffImportLib *a, const YaffImportLib *b)
{
  size_t hash_bytes = (size_t)(a->nbucket + a->nchain) * (a->wide ? 4 : 2);
  return a->nsyms == b->nsyms && a->nbucket == b->nbucket && a->nchain == b->nchain &&
         a->names_len == b->names_len && a->wide == b->wide && a->bias == b->bias &&
         memcmp(a->lookup, b->lookup, a->nsyms * sizeof(*a->lookup)) == 0 &&
         memcmp(a->hash, b->hash, hash_bytes) == 0 && memcmp(a->names, b->names, a->names_len) == 0;
}

/* Boil `lib`'s export tables down into `out`, taking over its buffers.  The
   import set used to keep the three tables of every lib*.so whole for the
   whole compile -- ~78 KB for the sysroot's, the largest allocation of a
   small -O2 compile.  When the entries lie in index order without
   overlapping (as tcc writes them), the names move down over the 4-byte
   entry headers and the alignment padding in place -- a name only ever moves
   down -- else the region stays as it is.  Lookups behave exactly as
   yaff_lib_find's on the original tables. */
static void yaff_import_lib_build(YaffLib *lib, YaffImportLib *out)
{
  const unsigned int hdr = sizeof(YaffSymbolEntry);
  unsigned int i, n = lib->nsyms, nh = lib->hash[0] + lib->hash[1], w = 0, ordered = 1, narrow = 1;
  for (i = 1; i < n && ordered; i++)
    if (lib->lookup[i] < lib->lookup[i - 1] + hdr + strlen(lib->region + lib->lookup[i - 1] + hdr) + 1)
      ordered = 0;
  if (ordered)
  {
    for (i = 0; i < n; i++)
    {
      const char *name = lib->region + lib->lookup[i] + hdr;
      size_t len = strlen(name) + 1;
      memmove(lib->region + w, name, len);
      lib->lookup[i] = (unsigned short)w;
      w += len;
    }
    lib->region = tcc_realloc(lib->region, w ? w : 1);
    out->bias = 0;
  }
  else
  {
    for (i = 0; i < n; i++)
    {
      unsigned int end = lib->lookup[i] + hdr + strlen(lib->region + lib->lookup[i] + hdr) + 1;
      if (end > w)
        w = end;
    }
    out->bias = hdr;
  }
  out->names = lib->region;
  out->names_len = w;
  out->lookup = lib->lookup;
  out->nsyms = n;
  out->nbucket = lib->hash[0];
  out->nchain = lib->hash[1];
  for (i = 0; i < nh; i++)
    if (lib->hash[2 + i] > 0xFFFF)
      narrow = 0;
  out->wide = !narrow;
  if (narrow)
  {
    unsigned short *h16 = tcc_malloc((nh ? nh : 1) * sizeof(*h16));
    for (i = 0; i < nh; i++)
      h16[i] = (unsigned short)lib->hash[2 + i];
    out->hash = h16;
    tcc_free(lib->hash);
  }
  else
  {
    memmove(lib->hash, lib->hash + 2, nh * sizeof(*lib->hash));
    out->hash = lib->hash;
  }
  lib->region = NULL;
  lib->lookup = NULL;
  lib->hash = NULL;
}

static void yaff_import_lib_free(YaffImportLib *lib)
{
  tcc_free(lib->names);
  tcc_free(lib->lookup);
  tcc_free(lib->hash);
}

static void yaff_import_set_add(TCCState *s1, const char *path)
{
  YaffHeader header;
  YaffLib lib;
  int fd = open(path, O_RDONLY | O_BINARY);
  if (fd < 0)
    return;
  if (full_read(fd, &header, sizeof(header)) == sizeof(header) && memcmp(header.magic, "YAFF", 4) == 0 &&
      header.yaff_version == YAFF_VERSION && header.exported_symbols_amount > 0)
  {
    if (yaff_lib_read_exports(fd, &header, &lib) == NULL)
    {
      YaffImportLib il;
      int li;
      yaff_import_lib_build(&lib, &il);
      /* A library already in the set under another path (the sysroot lists
         lib -> usr/lib twice) adds nothing to the union: keep one copy. */
      for (li = 0; li < s1->nb_import_libs; li++)
        if (yaff_import_lib_same(&s1->import_libs[li], &il))
          break;
      if (li < s1->nb_import_libs)
        yaff_import_lib_free(&il);
      else
      {
        s1->import_libs = tcc_realloc(s1->import_libs, (s1->nb_import_libs + 1) * sizeof(YaffImportLib));
        s1->import_libs[s1->nb_import_libs++] = il;
      }
      s1->nb_import_libs_read++;
    }
    yaff_lib_free(&lib);
  }
  close(fd);
}

static void yaff_import_set_build(TCCState *s1)
{
  s1->import_set_state = 2;
#ifndef _WIN32
  {
    char path[1024];
    int i;
#if defined TCC_TARGET_ARM
    const char *fp_name = tccelf_get_fp_lib_name(s1);
#endif
    for (i = 0; i < s1->nb_library_paths; i++)
    {
      const char *dir = s1->library_paths[i];
      struct dirent *e;
      DIR *d = opendir(dir);
      if (d)
      {
        while ((e = readdir(d)) != NULL)
        {
          size_t n = strlen(e->d_name);
          if (n < 7 || strncmp(e->d_name, "lib", 3) != 0 || strcmp(e->d_name + n - 3, ".so") != 0)
            continue;
          snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
          yaff_import_set_add(s1, path);
        }
        closedir(d);
      }
      if (!s1->import_libtcc1)
      {
        snprintf(path, sizeof(path), "%s/%slibtcc1.a", dir, CONFIG_TCC_CROSSPREFIX);
        if (tcc_archive_index_load(s1, path))
          s1->import_libtcc1 = tcc_strdup(path);
      }
#if defined TCC_TARGET_ARM
      /* A soft-float runtime copied in from fp/lib<runtime>.a (-mfp-lib=static,
         or the cross's default) is part of the module like libtcc1, so its
         __aeabi_ helpers keep R9 although lib<runtime>.so exports the same
         names. Found the way tccelf_add_arm_fp_lib's tcc_add_dll finds it. */
      if (!s1->import_fp_archive && fp_name && !tccelf_arm_fp_lib_is_shared(s1))
      {
        snprintf(path, sizeof(path), "%s/fp/lib%s.a", dir, fp_name);
        if (tcc_archive_index_load(s1, path))
          s1->import_fp_archive = tcc_strdup(path);
      }
#endif
    }
  }
#endif
  /* No shared library anywhere: nothing is known about imports, and callers
     fall back to reloading R9 after every call out of the translation unit. */
  if (s1->nb_import_libs_read > 0)
    s1->import_set_state = 1;
}

ST_FUNC int tcc_yaff_import_set_has(TCCState *s1, const char *name)
{
  unsigned int h;
  int li;
  if (s1->import_set_state == 0)
    yaff_import_set_build(s1);
  if (s1->import_set_state != 1)
    return -1;
  h = tcc_yaff_hash(name);
  for (li = 0; li < s1->nb_import_libs; li++)
    if (yaff_import_lib_has(&s1->import_libs[li], h, name))
      break;
  if (li == s1->nb_import_libs)
    return 0;
  /* libtcc1.a and the FP runtime are linked even under -nostdlib; only
     -nodefaultlibs leaves them out (tcc_add_runtime), and then the shared
     library's copy is what the call reaches. */
  if (!s1->nodefaultlibs)
  {
    if (s1->import_libtcc1 && tcc_archive_index_has(s1, s1->import_libtcc1, name))
      return 0;
    if (s1->import_fp_archive && tcc_archive_index_has(s1, s1->import_fp_archive, name))
      return 0;
  }
  return 1;
}

ST_FUNC int tcc_yaff_libtcc1_has(TCCState *s1, const char *name)
{
  if (s1->import_set_state == 0)
    yaff_import_set_build(s1);
  return !s1->nodefaultlibs && s1->import_libtcc1 && tcc_archive_index_has(s1, s1->import_libtcc1, name);
}

ST_FUNC void tcc_yaff_import_set_free(TCCState *s1)
{
  int li;
  for (li = 0; li < s1->nb_import_libs; li++)
    yaff_import_lib_free(&s1->import_libs[li]);
  tcc_free(s1->import_libs);
  s1->import_libs = NULL;
  s1->nb_import_libs = 0;
  s1->nb_import_libs_read = 0;
  tcc_free(s1->import_libtcc1);
  s1->import_libtcc1 = NULL;
  tcc_free(s1->import_fp_archive);
  s1->import_fp_archive = NULL;
  s1->import_set_state = 0;
}

ST_FUNC void tcc_yaff_libs_free(TCCState *s1)
{
  int i;
  for (i = 0; i < s1->nb_yaff_libs; i++)
  {
    tcc_free(s1->yaff_libs[i].region);
    tcc_free(s1->yaff_libs[i].lookup);
    tcc_free(s1->yaff_libs[i].hash);
  }
  tcc_free(s1->yaff_libs);
  s1->yaff_libs = NULL;
  s1->nb_yaff_libs = 0;
}

/* Offset of a linked address inside the module's data region.
 *
 * The loader lays that region out as [rodata][padding][data][padding][bss]
 * [padding][got] and reproduces the linker's own distances: header.data_length
 * is computed as rodata + rd_padding + data, and header.bss_length carries the
 * padding on either side of .bss (see tcc_output_yaff). So every address from
 * .rodata's base to the end of the GOT converts with a single subtraction.
 *
 * It has to be done this way rather than per section: rebasing as
 * `addr - data_section->sh_addr + rodata_section->sh_size` silently drops
 * whatever alignment padding the linker left between .rodata and .data. That
 * padding is usually zero, which is why it went unnoticed -- but an image with
 * a page-aligned object in .data gets a real gap (336 bytes on the Zig
 * compiler, whose .data is 4096-aligned), and then every relocation whose patch
 * site is in .data lands that many bytes short: it overwrites the first word of
 * a neighbouring object and leaves the pointer that actually needed relocating
 * holding its link-time value. The symptom is a function pointer in a vtable
 * reading back as a string address. */
static addr_t tcc_yaff_data_region_offset(TCCState *s1, addr_t address)
{
  return address - rodata_section->sh_addr;
}

/* RELRO: emit the reserved rodata anchor slot (GOT index 3) so the loader
 * fills it with the runtime base of .rodata. Code addresses shared .rodata
 * symbols as anchor + R_ARM_RODATA_OFF(sym). Phase 2a points the anchor at
 * the per-process rodata (offset 0 of the data segment, where .rodata still
 * lives) — behaviour-preserving while the new codegen path is validated;
 * Phase 2b retargets it to YAFF_SECTION_RODATA (the shared XIP segment).
 * A GOT with no relocations (a module that imports nothing) needs it too. */
static int tcc_yaff_write_rodata_anchor(TCCState *s1, FILE *f)
{
  uint32_t anchor_words[2];

  if (!s1->share_rodata || !s1->got)
    return 0;
  anchor_words[0] = ((uint32_t)YAFF_SECTION_DATA & 0x3u) | ((uint32_t)YAFF_RODATA_ANCHOR_GOT_INDEX << 2);
  anchor_words[1] = 0; /* .rodata is at offset 0 of the data segment */
  fwrite(anchor_words, 1, sizeof(anchor_words), f);
  LOG_YAFF("emitted rodata anchor local reloc: got index %d -> DATA off 0", YAFF_RODATA_ANCHOR_GOT_INDEX);
  return 1;
}

/* Write local relocations for GOT entries that reference local symbols.
 *
 * When a local (STB_LOCAL) symbol's address is taken, put_got_entry()
 * creates a GOT slot and an R_RELATIVE relocation in .rel.got.
 * fill_local_got_entries() resolves these by writing the symbol's final
 * address into the GOT slot (first 4 bytes) and zeroing the sym_index.
 *
 * The dynamic loader needs to know about these GOT entries so it can:
 *  - Relocate the address at load time (text/data can be loaded anywhere)
 *  - Wrap function pointers in thunks that set up R9 (GOT base) when the
 *    function is called back from another module
 *
 * We detect "code" vs "data" by checking whether the resolved address
 * falls within the text section.  Code-section local relocations trigger
 * thunk generation in the loader.
 */
static int tcc_yaff_write_local_relocations(TCCState *s1, FILE *f)
{
  ElfW_Rel *rel;
  int count = 0;

  if (!s1->got || !s1->got->reloc)
  {
    LOG_YAFF("no GOT or no GOT relocs (got=%p, reloc=%p)", s1->got, s1->got ? s1->got->reloc : NULL);
    return tcc_yaff_write_rodata_anchor(s1, f);
  }

  LOG_YAFF("scanning .rel.got: got->sh_addr=0x%x, text=0x%x..0x%x, rodata=0x%x..0x%x",
             (unsigned)s1->got->sh_addr, (unsigned)text_section->sh_addr,
             (unsigned)(text_section->sh_addr + text_section->sh_size), (unsigned)rodata_section->sh_addr,
             (unsigned)(rodata_section->sh_addr + rodata_section->sh_size));

  for_each_elem(s1->got->reloc, 0, rel, ElfW_Rel)
  {
    int rtype = ELFW(R_TYPE)(rel->r_info);
    LOG_YAFF("rel: r_offset=0x%x, type=%d, sym=%d", (unsigned)rel->r_offset, rtype,
               (int)ELFW(R_SYM)(rel->r_info));

    if (rtype != R_RELATIVE)
      continue;

    /* GOT entry offset within .got section */
    uint32_t got_offset = rel->r_offset - s1->got->sh_addr;
    /* Resolved address written by fill_local_got_entries() */
    uint32_t sym_value = read32le(s1->got->data + got_offset);
    /* Symbol type saved by fill_local_got_entries() in the second word */
    uint32_t sym_type = read32le(s1->got->data + got_offset + PTR_SIZE);

    LOG_YAFF("R_RELATIVE: got_offset=0x%x, sym_value=0x%x, sym_type=%u", got_offset, sym_value, sym_type);

    /* Determine which section this address belongs to */
    int section;
    uint32_t target_offset;
    if (sym_value >= text_section->sh_addr && sym_value < text_section->sh_addr + text_section->sh_size)
    {
      section = YAFF_SECTION_CODE;
      target_offset = sym_value - text_section->sh_addr;
    }
    else if (sym_value >= rodata_section->sh_addr && sym_value < rodata_section->sh_addr + rodata_section->sh_size)
    {
      section = YAFF_SECTION_DATA;
      target_offset = sym_value - rodata_section->sh_addr;
    }
    else if (sym_value >= data_section->sh_addr && sym_value < data_section->sh_addr + data_section->sh_size)
    {
      section = YAFF_SECTION_DATA;
      target_offset = tcc_yaff_data_region_offset(s1, sym_value);
    }
    else if (sym_value >= bss_section->sh_addr && sym_value < bss_section->sh_addr + bss_section->sh_size)
    {
      section = YAFF_SECTION_DATA;
      target_offset = tcc_yaff_data_region_offset(s1, sym_value);
    }
    else
    {
      LOG_YAFF("WARNING: sym_value 0x%x doesn't fall in any known section!", sym_value);
      section = YAFF_SECTION_DATA;
      target_offset = sym_value;
    }

    /* Code-section entries that are NOT function pointers (e.g. labels from
       goto *&&label) must not be wrapped in thunks by the dynamic loader.
       Skip emitting a local relocation for them — the loader's Phase A
       (GOT value resolution) will resolve the raw file offset stored in
       the GOT data and set the Thumb bit for code addresses. */
    if (section == YAFF_SECTION_CODE && sym_type != STT_FUNC)
    {
      LOG_YAFF("skipping non-function code address (sym_type=%u) for GOT[%u]", sym_type, got_offset / 8);
      continue;
    }

    LOG_YAFF("-> section=%s, index=%u, target_offset=0x%x", section == YAFF_SECTION_CODE ? "CODE" : "DATA",
               got_offset / 8, target_offset);

    /* Pack the (section:2, index:30) word manually rather than via a packed
       bitfield designated initializer.  The native (self-hosted) armv8m-tcc
       miscompiles the bitfield insert here: because `index` derives from a
       shift (`got_offset / 8`), the field's positional `<< 2` shift is dropped
       and the stored word becomes `(got_offset >> 3) | section` instead of
       `section | (index << 2)` — i.e. section reads back as garbage (3 =
       YAFF_SECTION_UNKNOWN) and the loader rejects the module with
       UnknownSection.  Manual packing into a plain uint32_t compiles
       correctly. */
    uint32_t reloc_index = got_offset / 8;
    uint32_t reloc_words[2];
    reloc_words[0] = ((uint32_t)section & 0x3u) | (reloc_index << 2);
    reloc_words[1] = target_offset;
    fwrite(reloc_words, 1, sizeof(reloc_words), f);
    ++count;
  }

  count += tcc_yaff_write_rodata_anchor(s1, f);
  LOG_YAFF("total local relocations: %d", count);
  return count;
}

static int tcc_yaff_write_data_relocations(TCCState *s1, FILE *f)
{
  int i;
  Section *s;
  int number_of_data_relocations = 0;
  for (i = 0; i < s1->nb_sections; ++i)
  {
    if (i)
    {
      s = s1->sections[i];
      if (s->sh_type == SHT_REL)
      {
        /* Skip .rel.got — its R_RELATIVE entries are already emitted as
           local relocations by tcc_yaff_write_local_relocations().
           Processing them here as well would produce duplicate data
           relocations that overwrite the thunk addresses the dynamic
           loader places into GOT slots for function-pointer callbacks. */
        if (s1->got && s == s1->got->reloc)
          continue;
        ElfW_Rel *rel;
        for_each_elem(s, 0, rel, ElfW_Rel)
        {
          int type = ELFW(R_TYPE)(rel->r_info);
          switch (type)
          {
          // same as R_ARM_GOT_BREL
          case R_ARM_ABS32:
          case R_ARM_RELATIVE:
          {
            // first data section is rodata
            uint32_t abs_from_address = rel->r_offset;
            uint32_t from_address;
            uint32_t original_offset = 0;
            bool towards_code = false;
            YaffDataRelocationEntry entry;

            /* Check for imported symbol (e.g. fprintfptr = &fprintf).
               For imported symbols, the inline .data value is 0 because
               relocate() skips patching for dynamic symbols.  Emit a
               GOT-indirect data relocation (section=UNKNOWN) so the
               loader can resolve through the GOT entry and create a
               thunk for cross-module function pointers. */
            {
              int sym_idx = ELFW(R_SYM)(rel->r_info);
              if (sym_idx != 0 && s->link)
              {
                ElfW(Sym) *rel_sym = &((ElfW(Sym) *)s->link->data)[sym_idx];
                if (rel_sym->st_shndx == SHN_UNDEF)
                {
                  uint32_t imp_to = rel->r_offset;
                  if (!(s->sh_flags & SHF_ALLOC))
                  {
                    Section *target_sec = s1->sections[s->sh_info];
                    imp_to += target_sec->sh_addr;
                  }
                  imp_to = tcc_yaff_data_region_offset(s1, imp_to);

                  struct sym_attr *attr = get_sym_attr(s1, sym_idx, 0);
                  uint32_t got_offset = 0;
                  if (attr->got_offset)
                  {
                    got_offset = attr->got_offset;
                  }
                  else if (attr->plt_offset)
                  {
                    got_offset = read32le(s1->plt->data + attr->plt_offset + 4);
                  }
                  uint32_t got_index = got_offset / (PTR_SIZE * 2);

                  entry = (YaffDataRelocationEntry){
                      .to = imp_to,
                      .section = YAFF_SECTION_UNKNOWN, /* GOT-indirect */
                      .from = got_index,
                  };
                  fwrite(&entry, 1, sizeof(entry), f);
                  ++number_of_data_relocations;
                  break;
                }
              }
            }

            /* If the relocation section does not have SHF_ALLOC,
               r_offset is section-relative. Convert to absolute
               virtual address by adding the target section base. */
            if (!(s->sh_flags & SHF_ALLOC))
            {
              Section *target_sec = s1->sections[s->sh_info];
              abs_from_address += target_sec->sh_addr;
            }
            if (abs_from_address < rodata_section->sh_addr)
            {
              tcc_error_noabort("R_ARM_ABS32 relocation outside of data sections");
              continue;
            }
            from_address = abs_from_address - rodata_section->sh_addr;
            if (abs_from_address < rodata_section->sh_addr + rodata_section->sh_size)
            {
              // relocation inside .rodata
              original_offset = *(uint32_t *)(rodata_section->data + from_address);
            }
            else if (abs_from_address >= data_section->sh_addr && abs_from_address < data_section->sh_addr + data_section->sh_size)
            {
              original_offset = *(uint32_t *)(data_section->data + (abs_from_address - data_section->sh_addr));
              from_address = tcc_yaff_data_region_offset(s1, abs_from_address);
            }
            else if (abs_from_address >= bss_section->sh_addr && abs_from_address < bss_section->sh_addr + bss_section->sh_size)
            {
              tcc_error_noabort("R_ARM_ABS32 relocation inside bss");
              continue;
            }
            else if (abs_from_address < s1->got->sh_addr + s1->got->sh_size)
            {
              uint32_t got_data_offset = abs_from_address - s1->got->sh_addr;
              if (got_data_offset + sizeof(uint32_t) > s1->got->data_offset)
              {
                tcc_error_noabort("R_ARM_ABS32 relocation outside allocated GOT data");
                continue;
              }
              original_offset = *(uint32_t *)(s1->got->data + got_data_offset);
            }
            else
            {
              tcc_error_noabort("R_ARM_ABS32 relocation outside of data "
                                "sections or GOT");
              continue;
            }

            towards_code = original_offset < rodata_section->sh_addr;
            if (!towards_code)
            {
              original_offset = tcc_yaff_data_region_offset(s1, original_offset);
            }
            else
            {
              /* YAFF_ARCH_FLAG_EXACT_THUMB: a pointer naming an STT_OBJECT
               * keeps the bit its value has (a `&&label`, typed STT_OBJECT,
               * is odd already; a data object in an executable section is
               * even); anything else into code -- a function, an untyped
               * symbol, a section-relative value -- is code, as the loader has
               * always assumed. */
              int ts = ELFW(R_SYM)(rel->r_info);
              ElfW(Sym) *tsym = ts && s->link ? &((ElfW(Sym) *)s->link->data)[ts] : NULL;
              if (!tsym || ELFW(ST_TYPE)(tsym->st_info) != STT_OBJECT)
                original_offset |= 1;
            }

            entry = (YaffDataRelocationEntry){
                .to = from_address,
                .section = towards_code ? YAFF_SECTION_CODE : YAFF_SECTION_DATA,
                .from = original_offset,
            };
            fwrite(&entry, 1, sizeof(entry), f);
            ++number_of_data_relocations;
          }
          break;
          case R_ARM_CALL:
          case R_ARM_JUMP24:
          case R_ARM_GOT32:
          case R_ARM_GLOB_DAT:
          case R_ARM_JUMP_SLOT:
          case R_ARM_REL32:
          case R_ARM_THM_JUMP24:
          case R_ARM_PREL31:
          case R_ARM_TARGET1:
          case R_ARM_NONE:
          case R_ARM_GOTOFF:
          case R_ARM_RODATA_OFF:
          case R_ARM_GOT_SBREL12:
          case R_ARM_YASOS_LOCAL_CALL:
          case R_ARM_YASOS_HOT_VENEER:
          case R_ARM_GOTPC:
          case R_ARM_GOT_PREL:
          case R_ARM_PC24:
          case R_ARM_PLT32:
          case R_ARM_THM_PC22:
          case R_ARM_THM_JUMP19:
          case R_ARM_V4BX:
          case R_ARM_THM_ALU_PREL_11_0:
          case R_ARM_THM_JUMP6:
          case R_ARM_THM_PC12:
          case R_ARM_THM_PC8:
          case R_ARM_COPY:
          case R_ARM_MOVT_ABS:
          case R_ARM_MOVW_ABS_NC:
          case R_ARM_THM_MOVT_ABS:
          case R_ARM_THM_MOVW_ABS_NC:
          case R_ARM_MOVT_PREL:
          case R_ARM_MOVW_PREL_NC:
          {
            // relocations resolved at link time - no runtime data relocation
            // needed (PC-relative, GOT-relative, or already patched inline)
            continue;
          }
          default:
          {
            tcc_warning("unknown relocation type %d", type);
            break;
          }
          }
        }
      }
    }
  }
  return number_of_data_relocations;
}

static int tcc_yaff_write_symbol_table_relocations(TCCState *s1, FILE *f)
{
  int i;
  Section *s;
  int number_of_symbol_table_relocations = 0;

  int dynsym_count = s1->dynsym->data_offset / sizeof(ElfW(Sym));

  /* Pre-build index maps: for each dynsym entry, compute its 1-based
   * index in the imported or exported symbols table.  This correctly
   * handles interleaved import/export ordering in dynsym, where the
   * old formula (symbol_index - 1 - number_of_imported) assumed all
   * imports precede all exports. */
  int *imported_idx = tcc_mallocz(dynsym_count * sizeof(int));
  int *exported_idx = tcc_mallocz(dynsym_count * sizeof(int));
  {
    int imp_count = 0, exp_count = 0;
    for (int idx = 1; idx < dynsym_count; idx++)
    {
      ElfW(Sym) *ds = &((ElfW(Sym) *)s1->dynsym->data)[idx];
      if (ds->st_shndx == SHN_UNDEF)
      {
        imported_idx[idx] = ++imp_count;
      }
      else if (tcc_yaff_sym_is_exported(ds))
      {
        exported_idx[idx] = ++exp_count;
      }
    }
  }

  /* Pre-scan: build a set of symbol indices that have JUMP_SLOT (PLT)
   * relocations. These are known function symbols. This is needed because
   * tccelf.c strips STT_FUNC to STT_NOTYPE for undefined symbols in
   * TCC_OUTPUT_OBJ mode, so the GLOB_DAT handler below can no longer
   * rely solely on st_info to detect function pointers.  Symbols that
   * appear in both JUMP_SLOT (direct call) and GLOB_DAT (address taken)
   * are functions whose GLOB_DAT entry needs a thunk.
   *
   * NOTE: This heuristic is only applied to imported (undefined) symbols.
   * Exported symbols retain their correct st_info type, so STT_FUNC alone
   * suffices.  Without this guard, linker boundary symbols (__start_xxx,
   * __stop_xxx) which are STT_NOTYPE but may share a dynsym index space
   * with JUMP_SLOT entries get incorrectly marked as function pointers. */
  unsigned char *has_jump_slot = tcc_mallocz(dynsym_count);
  for (int j = 0; j < s1->nb_sections; ++j)
  {
    Section *sec;
    if (!j)
      continue;
    sec = s1->sections[j];
    if (sec->sh_type != SHT_REL || sec->link != s1->dynsym)
      continue;
    ElfW_Rel *r;
    for_each_elem(sec, 0, r, ElfW_Rel)
    {
      if (ELFW(R_TYPE)(r->r_info) == R_ARM_JUMP_SLOT)
      {
        int idx = ELFW(R_SYM)(r->r_info);
        if (idx >= 0 && idx < dynsym_count)
          has_jump_slot[idx] = 1;
      }
    }
  }

  for (i = 0; i < s1->nb_sections; ++i)
  {
    if (i)
    {
      s = s1->sections[i];
      if (s->sh_type == SHT_REL)
      {
        /* Only process relocation sections linked to dynsym.
           Sections linked to symtab_section (e.g. .rel.data, .rel.rodata)
           contain static relocations with symbol indices into the static
           symbol table - those are handled by tcc_yaff_write_data_relocations
           instead. */
        if (s->link != s1->dynsym)
          continue;
        ElfW_Rel *rel;
        for_each_elem(s, 0, rel, ElfW_Rel)
        {
          int symbol_index = ELFW(R_SYM)(rel->r_info);
          int type = ELFW(R_TYPE)(rel->r_info);
          // index is not necessarily the same in the symtab and imported
          // symbols table
          ElfW(Sym) *sym = &((ElfW(Sym) *)s1->dynsym->data)[symbol_index];
          YaffSymbolTableRelocationEntry entry;
          switch (type)
          {
          // same as R_ARM_GOT_BREL
          case R_ARM_GLOB_DAT:
          case R_ARM_JUMP_SLOT:
          case R_ARM_GOT32:
          {
            // this is exported symbol
            int is_exported = (sym->st_shndx != SHN_UNDEF);
            int is_function_pointer = 0;
            if (type == R_ARM_GLOB_DAT &&
                (ELFW(ST_TYPE)(sym->st_info) == STT_FUNC ||
                 (!is_exported && has_jump_slot && symbol_index < dynsym_count && has_jump_slot[symbol_index])))
            {
              is_function_pointer = 1;
            }
            int is_plt_call = (type == R_ARM_JUMP_SLOT) ? 1 : 0;
            entry = (YaffSymbolTableRelocationEntry){
                .is_exported_symbol = is_exported,
                .index = (rel->r_offset - s1->got->sh_addr) / 8,
                .function_pointer = is_function_pointer,
                .plt_call = is_plt_call,
                .symbol_index = is_exported ? exported_idx[symbol_index] : imported_idx[symbol_index],
            };
            fwrite(&entry, 1, sizeof(entry), f);
            ++number_of_symbol_table_relocations;
          }
          break;
          case R_ARM_REL32:
          case R_ARM_RELATIVE:
          case R_ARM_CALL:
          case R_ARM_JUMP24:
          case R_ARM_THM_JUMP24:
          case R_ARM_ABS32:
          case R_ARM_COPY:
          case R_ARM_PREL31:
          case R_ARM_TARGET1:
          case R_ARM_NONE:
          case R_ARM_RODATA_OFF:
          case R_ARM_GOT_SBREL12:
          case R_ARM_YASOS_LOCAL_CALL:
          case R_ARM_YASOS_HOT_VENEER:
          {
            // relocations that are safe to ignore due to their PC relative
            // nature (R_ARM_RODATA_OFF is resolved at link time into the .text
            // literal, like R_ARM_GOTOFF — no runtime YAFF relocation needed;
            // R_ARM_GOT_SBREL12 likewise bakes the slot offset into the imm12,
            // and the slot itself is relocated via GLOB_DAT/JUMP_SLOT)
            continue;
          }
          default:
          {
            tcc_warning("unknown relocation type %d", type);
            break;
          }
          }
        }
      }
    }
  }
  tcc_free(has_jump_slot);
  tcc_free(imported_idx);
  tcc_free(exported_idx);
  return number_of_symbol_table_relocations;
}

static int tcc_yaff_write_imported_symbols(TCCState *s1, FILE *f, YaffHeader *h)
{
  ElfW(Sym) * sym;
  int number_of_imported_symbols = 1;
  /* Allocate common symbols in BSS.  */
  YaffSymbolEntry entry = {
      0,
      0,
  };
  fwrite(&entry, 1, sizeof(entry), f);
  for (int j = 0; j < 4; ++j)
  {
    fputc(0, f);
  }
  for_each_elem(s1->dynsym, 1, sym, ElfW(Sym))
  {
    YaffSymbolEntry entry = {};
    int name_len = 0, aligned_name_len = 0;
    char *name = NULL;
    if (sym->st_shndx != SHN_UNDEF)
    {
      continue;
    }
    entry = (YaffSymbolEntry){
        .section = 0,
        .weak = (ELFW(ST_BIND)(sym->st_info) == STB_WEAK) ? 1 : 0,
        .offset = sym->st_value,
    };

    number_of_imported_symbols++;
    fwrite(&entry, 1, sizeof(entry), f);
    name = (char *)s1->dynsym->link->data + sym->st_name;
    name_len = strlen(name) + 1;

    fwrite(name, 1, name_len, f);
    aligned_name_len = tcc_yaff_align(h, name_len);
    for (int j = 0; j < aligned_name_len - name_len; ++j)
    {
      fputc(0, f);
    }
  }
  return number_of_imported_symbols;
}

static int tcc_yaff_write_exported_symbols(TCCState *s1, FILE *f, YaffHeader *h)
{
  ElfW(Sym) * sym;
  int number_of_exported_symbols = 1;
  YaffSymbolEntry entry = {
      0,
      0,
  };
  fwrite(&entry, 1, sizeof(entry), f);
  for (int j = 0; j < 4; ++j)
  {
    fputc(0, f);
  }
  for_each_elem(s1->dynsym, 1, sym, ElfW(Sym))
  {
    int section_code = 0;
    YaffSymbolEntry entry = {};
    int name_len = 0, aligned_name_len = 0;
    char *name = NULL;
    uint32_t offset = 0;
    unsigned bind = ELFW(ST_BIND)(sym->st_info);
    if (!tcc_yaff_sym_is_exported(sym))
    {
      continue;
    }
    if (sym->st_shndx == text_section->sh_num)
    {
      section_code = YAFF_SECTION_CODE;
    }
    else if (sym->st_shndx == data_section->sh_num || sym->st_shndx == rodata_section->sh_num ||
             sym->st_shndx == bss_section->sh_num)
    {
      section_code = YAFF_SECTION_DATA;
    }
    else
    {
      section_code = YAFF_SECTION_CODE;
    }
    offset = sym->st_value;
    if (section_code == YAFF_SECTION_DATA)
    {
      offset = tcc_yaff_data_region_offset(s1, offset);
    }
    else
    {
      /* YAFF_ARCH_FLAG_EXACT_THUMB: a function (or an untyped asm symbol)
       * is branched to; an STT_OBJECT keeps the bit its value has -- tcc
       * types a `&&label` STT_OBJECT with the Thumb bit already set, while
       * a data object that lives in an executable section is even. */
      if (ELFW(ST_TYPE)(sym->st_info) != STT_OBJECT)
        offset |= 1;
    }
    entry = (YaffSymbolEntry){
        .section = section_code,
        .weak = (bind == STB_WEAK) ? 1 : 0,
        .offset = offset,
    };
    number_of_exported_symbols++;
    fwrite(&entry, 1, sizeof(entry), f);
    name = (char *)s1->dynsym->link->data + sym->st_name;
    name_len = strlen(name) + 1;
    fwrite(name, 1, name_len, f);
    aligned_name_len = tcc_yaff_align(h, name_len);
    for (int j = 0; j < aligned_name_len - name_len; ++j)
    {
      fputc(0, f);
    }
  }
  return number_of_exported_symbols;
}

static void tcc_yaff_write_imported_symbols_lookup(TCCState *s1, FILE *f, YaffHeader *h, YaffHashTable *hashtable)
{
  int i = 0;
  ElfW(Sym) * sym;
  int current_offset = 0;
  YaffLookupEntry entry = {
      .symbol_offset = current_offset,
  };

  tcc_add_hash_entry(hashtable, "", i++);
  fwrite(&entry, sizeof(entry), 1, f);
  current_offset += sizeof(uint32_t) + 4;
  /* Allocate common symbols in BSS.  */
  for_each_elem(s1->dynsym, 1, sym, ElfW(Sym))
  {
    int name_len = 0, aligned_name_len = 0;
    char *name = NULL;
    entry.symbol_offset = current_offset;
    if (sym->st_shndx != SHN_UNDEF)
    {
      continue;
    }
    /* The symbol table, hashtable and header.imported_symbols_amount were all
     * sized from tcc_yaff_write_imported_symbols' count.  This lookup pass
     * re-filters s1->dynsym independently; if the two passes ever disagree on
     * the matching-symbol count (they should be identical, but a self-host
     * codegen miscompile of one loop can make them differ), adding more than
     * `amount` entries overflows the nchain-sized chain[]/bucket[] arrays
     * (tcc_add_hash_entry writes chain[idx]=i for idx==amount), corrupting the
     * heap and faulting the chain walk.  Never reference a symbol the symbol
     * table doesn't contain. */
    if (i >= (int)h->imported_symbols_amount)
      break;
    name = (char *)s1->dynsym->link->data + sym->st_name;
    tcc_add_hash_entry(hashtable, name, i++);
    name_len = strlen(name) + 1;
    aligned_name_len = tcc_yaff_align(h, name_len);
    current_offset += sizeof(uint32_t) + aligned_name_len;
    /* YaffLookupEntry.symbol_offset is still 16 bits, so the symbol NAME table
     * is capped at 64 KiB even though the header offsets around it are not
     * (YAFF_VERSION 3). Say so rather than wrapping: a wrapped lookup entry
     * resolves imports to the wrong name, which is a far worse failure than a
     * refused link. */
    if (current_offset > 0xFFFF)
      tcc_error_noabort("imported symbol table exceeds 64 KiB, which "
                        "YaffLookupEntry cannot address");
    fwrite(&entry, sizeof(entry), 1, f);
  }
}

static void tcc_yaff_write_exported_symbols_lookup(TCCState *s1, FILE *f, YaffHeader *h, YaffHashTable *hashtable)
{
  int i = 0;
  ElfW(Sym) * sym;
  int current_offset = 0; // sizeof(uint32_t) + 4;
  YaffLookupEntry entry = {
      .symbol_offset = current_offset,
  };
  tcc_add_hash_entry(hashtable, "", i++);
  fwrite(&entry, sizeof(entry), 1, f);
  current_offset += sizeof(uint32_t) + 4;
  for_each_elem(s1->dynsym, 1, sym, ElfW(Sym))
  {
    int name_len = 0, aligned_name_len = 0;
    char *name = NULL;
    if (!tcc_yaff_sym_is_exported(sym))
    {
      continue;
    }

    entry.symbol_offset = current_offset;
    /* See tcc_yaff_write_imported_symbols_lookup: bound entries to the count the
     * sizing pass produced so the hashtable can never reference a symbol the
     * exported symbol table doesn't contain (prevents the chain[]/bucket[]
     * overflow + heap corruption when the two filter passes disagree). */
    if (i >= (int)h->exported_symbols_amount)
      break;
    name = (char *)s1->dynsym->link->data + sym->st_name;
    tcc_add_hash_entry(hashtable, name, i++);
    name_len = strlen(name) + 1;
    aligned_name_len = tcc_yaff_align(h, name_len);
    current_offset += sizeof(uint32_t) + aligned_name_len;
    /* See the imported lookup above: 16-bit entry, 64 KiB of names. */
    if (current_offset > 0xFFFF)
      tcc_error_noabort("exported symbol table exceeds 64 KiB, which "
                        "YaffLookupEntry cannot address");
    fwrite(&entry, sizeof(entry), 1, f);
  }
}

/* Merge .init_array and .fini_array sections into .data for YAFF output.
 *
 * After relocate_sections() has resolved all relocations, the .init_array
 * and .fini_array sections contain absolute ELF virtual addresses of
 * constructor/destructor functions.  We append this data to the .data
 * section so that:
 *  1. The existing YAFF data-relocation mechanism produces runtime fixups
 *     for each function pointer.
 *  2. Boundary symbols (__init_array_start/end, __fini_array_start/end)
 *     let the CRT iterate the arrays at startup/shutdown.
 */
/* Merge .init_array / .fini_array into .data BEFORE GOT building and
 * relocation so that:
 *   - relocations are applied naturally by relocate_sections()
 *   - YAFF data relocation entries are generated automatically
 *   - the __yaff_initfini symbol uses the R_RELATIVE (local) GOT path
 *
 * Layout appended to data_section:
 *   [uint32_t init_count][uint32_t fini_count][init func ptrs...][fini func ptrs...]
 *
 * A LOCAL symbol __yaff_initfini is defined pointing to this struct so that
 * crt1.c can find it via a GOT-indirect access through a local relocation. */
/* prioritized (.init_array.%05d) before plain, then by name */
static int yaff_array_before(Section *a, Section *b)
{
  int a_prio = strlen(a->name) > 11 && a->name[11] == '.';
  int b_prio = strlen(b->name) > 11 && b->name[11] == '.';
  if (a_prio != b_prio)
    return a_prio;
  if (a_prio && strcmp(a->name, b->name) != 0)
    return strcmp(a->name, b->name) < 0;
  return 0; /* keep input order */
}

ST_FUNC void tcc_yaff_prepare_init_fini(TCCState *s1)
{
  Section **ia_secs, **fa_secs;
  int ia_nb = 0, fa_nb = 0, i, a, b;
  uint32_t ia_count = 0, fa_count = 0;

  /* Collect every .init_array / .fini_array section (prioritized
     subsections included), in priority order. */
  ia_secs = tcc_malloc(sizeof(Section *) * (size_t)(s1->nb_sections > 0 ? s1->nb_sections : 1));
  fa_secs = tcc_malloc(sizeof(Section *) * (size_t)(s1->nb_sections > 0 ? s1->nb_sections : 1));
  for (i = 1; i < s1->nb_sections; ++i)
  {
    if (s1->sections[i]->sh_type == SHT_INIT_ARRAY)
      ia_secs[ia_nb++] = s1->sections[i];
    else if (s1->sections[i]->sh_type == SHT_FINI_ARRAY)
      fa_secs[fa_nb++] = s1->sections[i];
  }
  for (a = 1; a < ia_nb; a++)
    for (b = a; b > 0 && yaff_array_before(ia_secs[b], ia_secs[b - 1]); b--)
    {
      Section *tmp = ia_secs[b];
      ia_secs[b] = ia_secs[b - 1];
      ia_secs[b - 1] = tmp;
    }
  for (a = 1; a < fa_nb; a++)
    for (b = a; b > 0 && yaff_array_before(fa_secs[b], fa_secs[b - 1]); b--)
    {
      Section *tmp = fa_secs[b];
      fa_secs[b] = fa_secs[b - 1];
      fa_secs[b - 1] = tmp;
    }
  for (a = 0; a < ia_nb; a++)
    ia_count += ia_secs[a]->data_offset / PTR_SIZE;
  for (a = 0; a < fa_nb; a++)
    fa_count += fa_secs[a]->data_offset / PTR_SIZE;

  /* Record where the struct will land inside data_section */
  uint32_t struct_offset = data_section->data_offset;

  /* Write header: init_count, fini_count */
  {
    uint8_t *hdr = section_ptr_add(data_section, 2 * sizeof(uint32_t));
    write32le(hdr, ia_count);
    write32le(hdr + sizeof(uint32_t), fa_count);
  }

  /* Append .init_array function pointers, in priority order */
  for (a = 0; a < ia_nb; a++)
  {
    Section *sec = ia_secs[a];
    uint32_t off = data_section->data_offset;
    if (!sec->data_offset)
      continue;
    {
      uint8_t *dst = section_ptr_add(data_section, sec->data_offset);
      memcpy(dst, sec->data, sec->data_offset);
      if (sec->reloc)
      {
        ElfW_Rel *rel;
        for_each_elem(sec->reloc, 0, rel, ElfW_Rel)
        {
          put_elf_reloc(s1->symtab, data_section, off + rel->r_offset, ELFW(R_TYPE)(rel->r_info),
                        ELFW(R_SYM)(rel->r_info));
        }
      }
    }
  }

  /* Append .fini_array function pointers, in priority order */
  for (a = 0; a < fa_nb; a++)
  {
    Section *sec = fa_secs[a];
    uint32_t off = data_section->data_offset;
    if (!sec->data_offset)
      continue;
    {
      uint8_t *dst = section_ptr_add(data_section, sec->data_offset);
      memcpy(dst, sec->data, sec->data_offset);
      if (sec->reloc)
      {
        ElfW_Rel *rel;
        for_each_elem(sec->reloc, 0, rel, ElfW_Rel)
        {
          put_elf_reloc(s1->symtab, data_section, off + rel->r_offset, ELFW(R_TYPE)(rel->r_info),
                        ELFW(R_SYM)(rel->r_info));
        }
      }
    }
  }

  /* Define __yaff_initfini as a LOCAL symbol in symtab.
   * If crt1.o already declared it as extern (STB_GLOBAL, SHN_UNDEF),
   * convert it to LOCAL + defined so that build_got_entries() will
   * use the R_RELATIVE (local relocation) path for its GOT entry.
   *
   * We do a linear scan instead of find_elf_sym() because the hash
   * table only indexes non-LOCAL symbols and we need to catch every
   * entry (there may be more than one if multiple object files
   * reference the name). */
  {
    int nb_syms = s1->symtab->data_offset / sizeof(ElfW(Sym));
    int found = 0;
    for (i = 1; i < nb_syms; ++i)
    {
      ElfW(Sym) *sym = &((ElfW(Sym) *)s1->symtab->data)[i];
      const char *sname = (char *)s1->symtab->link->data + sym->st_name;
      if (!strcmp(sname, "__yaff_initfini"))
      {
        sym->st_info = ELFW(ST_INFO)(STB_LOCAL, STT_OBJECT);
        sym->st_value = struct_offset;
        sym->st_size = data_section->data_offset - struct_offset;
        sym->st_shndx = data_section->sh_num;
        found = 1;
      }
    }
    if (!found)
    {
      put_elf_sym(s1->symtab, struct_offset, data_section->data_offset - struct_offset,
                  ELFW(ST_INFO)(STB_LOCAL, STT_OBJECT), 0, data_section->sh_num, "__yaff_initfini");
    }
  }

  /* Suppress the original .init_array / .fini_array sections so they
   * don't get laid out or produce duplicate relocations.  Clear the
   * type so they're ignored by section iterators. */
  for (a = 0; a < ia_nb; a++)
  {
    ia_secs[a]->sh_type = SHT_NULL;
    ia_secs[a]->sh_flags = 0;
    if (ia_secs[a]->reloc)
    {
      ia_secs[a]->reloc->sh_type = SHT_NULL;
      ia_secs[a]->reloc->sh_flags = 0;
    }
  }
  for (a = 0; a < fa_nb; a++)
  {
    fa_secs[a]->sh_type = SHT_NULL;
    fa_secs[a]->sh_flags = 0;
    if (fa_secs[a]->reloc)
    {
      fa_secs[a]->reloc->sh_type = SHT_NULL;
      fa_secs[a]->reloc->sh_flags = 0;
    }
  }
  tcc_free(ia_secs);
  tcc_free(fa_secs);
}

/* Write a section's image: sh_size bytes, of which only the first data_offset
 * have anything behind them.
 *
 * Layout rounds sh_size up past the section's contents whenever the section
 * opens a new segment (layout_sections: `s->sh_size = (s->sh_size + align) &
 * ~align`), and for a non-ELF output that alignment is the segment alignment
 * -- the page size, unless -section-alignment says otherwise.  Everything in
 * the header and the relocation offsets is computed from sh_size, so the tail
 * does have to be in the file; but fwrite'ing sh_size bytes straight out of
 * `data` read past the buffer for it.  A small program linked without
 * -section-alignment has 256 bytes of .data padded to 4096, and ASan stopped
 * the link there.  The tail is padding, so it goes out as zeros. */
static void tcc_yaff_write_section_image(Section *s, FILE *f)
{
  addr_t have = s->data_offset < s->sh_size ? s->data_offset : s->sh_size;
  addr_t i;

  if (s->spill)
  {
    section_spill_write(s->s1, s, f, s->sh_size);
    return;
  }
  if (have)
    fwrite(s->data, 1, have, f);
  for (i = have; i < s->sh_size; ++i)
    fputc(0, f);
}

static void tcc_yaff_pad4(FILE *f)
{
  long at = ftell(f);
  while (at & 3)
  {
    fputc(0, f);
    ++at;
  }
}

/* A section whose contents the debug blob carries: the DWARF a -g compile
 * produced, never its relocations (already applied).  Its sh_size is 0 here --
 * layout zeroes every unallocated section of a non-ELF output -- so the size
 * is what it holds. */
static int tcc_yaff_is_debug_section(Section *s)
{
  return s && s->sh_type != SHT_RELX && !strncmp(s->name, ".debug_", 7) && s->data_offset;
}

/* The debug blob (YaffDebugHeader, see tccyaff.h) at the end of the file.
 * Returns its length; the caller has 4-aligned the file and records where. */
static uint32_t tcc_yaff_write_debug(TCCState *s1, FILE *f)
{
  Section *regions[6];
  Section *symtab = s1->symtab, *strtab = s1->symtab ? s1->symtab->link : NULL;
  int nb_regions = 0, i, count, at;
  uint32_t names_size, offset, start = (uint32_t)ftell(f);
  YaffDebugHeader dh = {};
  YaffDebugSection *table;
  int *index; /* ELF section number -> debug section number, 0 when absent */
  char *names;

  regions[nb_regions++] = text_section;
  if (s1->plt && s1->plt->sh_size)
    regions[nb_regions++] = s1->plt;
  regions[nb_regions++] = rodata_section;
  regions[nb_regions++] = data_section;
  regions[nb_regions++] = bss_section;
  regions[nb_regions++] = s1->got;

  /* Count the entries and their names: null, regions, DWARF, symtab+strtab. */
  count = 1 + nb_regions;
  names_size = 1;
  for (i = 0; i < nb_regions; i++)
    names_size += strlen(regions[i]->name) + 1;
  for (i = 1; i < s1->nb_sections; i++)
  {
    if (!tcc_yaff_is_debug_section(s1->sections[i]))
      continue;
    count++;
    names_size += strlen(s1->sections[i]->name) + 1;
  }
  if (symtab && strtab)
  {
    count += 2;
    names_size += sizeof(".symtab") + sizeof(".strtab");
  }

  table = tcc_mallocz(count * sizeof(YaffDebugSection));
  index = tcc_mallocz(s1->nb_sections * sizeof(int));
  names = tcc_mallocz(names_size);

  /* Lay the blob out: header, table, names, then the contents 4-aligned. */
  dh.sections_offset = sizeof(YaffDebugHeader);
  dh.names_offset = dh.sections_offset + count * sizeof(YaffDebugSection);
  dh.names_size = names_size;
  offset = (dh.names_offset + names_size + 3) & ~3u;

  at = 1;
  names_size = 1;
#define YAFF_DEBUG_ENTRY(sec, entry_type)                                       \
  do                                                                            \
  {                                                                             \
    YaffDebugSection *e = &table[at];                                           \
    size_t len = strlen((sec)->name) + 1;                                       \
    memcpy(names + names_size, (sec)->name, len);                               \
    e->name = names_size;                                                       \
    names_size += len;                                                          \
    e->type = (entry_type);                                                     \
    e->flags = (sec)->sh_flags;                                                 \
    e->address = (entry_type) == SHT_NOBITS ? (uint32_t)(sec)->sh_addr : 0;     \
    e->size = (uint32_t)(sec)->sh_size;                                         \
    e->alignment = (sec)->sh_addralign;                                         \
    e->entry_size = (sec)->sh_entsize;                                          \
    if ((entry_type) != SHT_NOBITS)                                             \
    {                                                                           \
      e->offset = offset;                                                       \
      offset = (offset + e->size + 3) & ~3u;                                    \
    }                                                                           \
    /* reorder_sections numbered what it kept; a dropped one is not mapped */  \
    if ((sec)->sh_num > 0 && (sec)->sh_num < s1->nb_sections &&                 \
        s1->sections[(sec)->sh_num] == (sec))                                   \
      index[(sec)->sh_num] = at;                                                \
    at++;                                                                       \
  } while (0)

  for (i = 0; i < nb_regions; i++)
    YAFF_DEBUG_ENTRY(regions[i], SHT_NOBITS);
  for (i = 1; i < s1->nb_sections; i++)
  {
    Section *s = s1->sections[i];
    if (!tcc_yaff_is_debug_section(s))
      continue;
    section_materialize(s1, s);
    s->sh_size = s->data_offset;
    YAFF_DEBUG_ENTRY(s, SHT_PROGBITS);
  }
  if (symtab && strtab)
  {
    int symtab_at = at;
    symtab->sh_size = symtab->data_offset;
    strtab->sh_size = strtab->data_offset;
    YAFF_DEBUG_ENTRY(symtab, SHT_SYMTAB);
    YAFF_DEBUG_ENTRY(strtab, SHT_STRTAB);
    table[symtab_at].link = symtab_at + 1;
    /* Written locals first (below), as ELF wants: info is the first global. */
    {
      ElfW(Sym) *sym;
      uint32_t locals = 0;
      for_each_elem(symtab, 0, sym, ElfW(Sym)) if (ELFW(ST_BIND)(sym->st_info) == STB_LOCAL) locals++;
      table[symtab_at].info = locals;
    }
    table[symtab_at].entry_size = sizeof(ElfW(Sym));
  }
#undef YAFF_DEBUG_ENTRY

  memcpy(dh.magic, YAFF_DEBUG_MAGIC, 4);
  dh.version = YAFF_DEBUG_VERSION;
  dh.section_count = count;
  dh.size = offset;
  dh.image_crc = 0; /* describes the file it is in; strip sets it */

  fwrite(&dh, 1, sizeof dh, f);
  fwrite(table, sizeof(YaffDebugSection), count, f);
  fwrite(names, 1, dh.names_size, f);
  tcc_yaff_pad4(f);
  for (i = 1; i < count; i++)
  {
    YaffDebugSection *e = &table[i];
    Section *s = NULL;
    int k;
    if (e->type == SHT_NOBITS)
      continue;
    for (k = 1; k < s1->nb_sections; k++)
      if (index[k] == i)
      {
        s = s1->sections[k];
        break;
      }
    if (e->type == SHT_SYMTAB)
    {
      /* st_shndx into the debug section table; a symbol of a section the blob
       * does not describe keeps its value as an absolute.  Locals first: the
       * YAFF link never sorted .symtab (its relocations index it), and nothing
       * in the blob refers to a symbol by index. */
      ElfW(Sym) *sym;
      int pass;
      for (pass = 0; pass < 2; pass++)
        for_each_elem(s, 0, sym, ElfW(Sym))
        {
          ElfW(Sym) copy = *sym;
          if ((ELFW(ST_BIND)(copy.st_info) == STB_LOCAL) != (pass == 0))
            continue;
          if (copy.st_shndx != SHN_UNDEF && copy.st_shndx < SHN_LORESERVE)
            copy.st_shndx = copy.st_shndx < s1->nb_sections && index[copy.st_shndx] ? index[copy.st_shndx] : SHN_ABS;
          fwrite(&copy, 1, sizeof copy, f);
        }
    }
    else
    {
      tcc_yaff_write_section_image(s, f);
    }
    tcc_yaff_pad4(f);
  }

  tcc_free(table);
  tcc_free(index);
  tcc_free(names);
  return (uint32_t)ftell(f) - start;
}

ST_FUNC int tcc_output_yaff(TCCState *s1, FILE *f, const char *filename)
{
  int i, file_type;
  YaffHeader header = {};
  char *name;
  uint32_t aligned_name_len = 0;
  uint32_t text_offset = 0, aligned_text_offset = 0;
  scoped_yaff_hash_table imported_symbols_hashtable = {0};
  scoped_yaff_hash_table exported_symbols_hashtable = {0};
  fflush(stdout);

  /* Materialize lazy sections before accessing their data pointers */
  section_materialize(s1, text_section);
  section_materialize(s1, rodata_section);
  section_materialize(s1, data_section);
  if (s1->got)
    section_materialize(s1, s1->got);
  if (s1->plt)
    section_materialize(s1, s1->plt);

  name = tcc_basename(filename);

  file_type = s1->output_type;

  memcpy(header.magic, YAFFMAG, sizeof(YAFFMAG) - 1);
  header.module_type = file_type == TCC_OUTPUT_DYN ? YAFF_MODULE_TYPE_SHARED_LIBRARY : YAFF_MODULE_TYPE_EXECUTABLE;
  if (s1->elf_entryname)
  {
    header.entry = get_sym_addr(s1, s1->elf_entryname, 1, 0);
  }
  else
  {
    header.entry = get_sym_addr(s1, "_start", !!(file_type & TCC_OUTPUT_EXE), 0);
  }
  if (header.entry == (addr_t)-1)
  {
    header.entry = 0;
  }
  if (s1->nb_errors)
  {
    return -1;
  }

  /* (ELF dynamic metadata -- .dynsym/.hash/.dynamic -- is rebuilt as YAFF tables.)
     Only five section images are written and the header is sized from them;
     any other allocated section that layout placed in between would be lost
     (initializers zeroed, later sections shifted off their link addresses). */
  for (i = 1; i < s1->nb_sections; i++)
  {
    Section *sec = s1->sections[i];
    if (!sec || !(sec->sh_flags & SHF_ALLOC) || !sec->sh_size ||
        (sec->sh_type != SHT_PROGBITS && sec->sh_type != SHT_INIT_ARRAY && sec->sh_type != SHT_FINI_ARRAY) ||
        sec == text_section || sec == rodata_section || sec == data_section || sec == s1->got ||
        sec == s1->plt)
      continue;
    tcc_error_noabort("YAFF output cannot represent allocated section '%s' (%u bytes); "
                      "put it in .text/.rodata/.data/.bss",
                      sec->name, (unsigned)sec->sh_size);
  }
  if (s1->nb_errors)
    return -1;

  header.yaff_version = YAFF_VERSION;
#if defined(TCC_TARGET_ARM_ARCHV8M)
  header.arch = YAFF_ARCH_ARMV8_M;
#elif defined(TCC_TARGET_ARM_ARCHV6M)
  header.arch = YAFF_ARCH_ARMV6_M;
#else
  header.arch = YAFF_ARCH_UNKNOWN;
#endif
  header.code_length = text_section->sh_size;
  header.init_length = 0;
  /* data_length must include any alignment padding between rodata and data
   * so that GOTOFF offsets remain consistent at runtime. */
  {
    addr_t rodata_end = rodata_section->sh_addr + rodata_section->sh_size;
    addr_t data_start = data_section->sh_addr;
    addr_t rd_padding = (data_start > rodata_end) ? (data_start - rodata_end) : 0;
    header.data_length = rodata_section->sh_size + rd_padding + data_section->sh_size;
    if (s1->share_rodata)
    {
      /* RELRO: the first rodata_size bytes of the data segment are pure-const
       * .rodata, shared XIP. The loader maps them once (borrowed) and only
       * allocates/copies the remaining data per process, resolving a DATA
       * target with offset < const_rodata_length to the shared rodata.
       *
       * SOUNDNESS GATE: this is only valid if .rodata is genuinely relocation
       * -free. The frontend split (-share-rodata) moves pointer-bearing const
       * *objects* to the writable data segment, but COMPILER-GENERATED const
       * with relocations (e.g. switch jump tables holding code addresses)
       * bypasses that and stays in .rodata. A relocation patch site lands in
       * the shared XIP rodata, which the loader cannot write -> fault. So only
       * share when .rodata carries no relocations (and rd_padding == 0, since
       * the data cascade assumes it). Modules that fail the gate keep rodata
       * per-process (const_rodata_length stays 0 -> legacy behaviour). */
      /* An R_ARM_RODATA_OFF there (a __rodata_relative pointer) was resolved
       * by the linker to an offset: nothing for the loader to patch. */
      int rodata_has_relocs = 0;
      if (rodata_section->reloc != NULL)
      {
        ElfW_Rel *rel;
        for_each_elem(rodata_section->reloc, 0, rel, ElfW_Rel)
        {
          if (ELFW(R_TYPE)(rel->r_info) != R_ARM_RODATA_OFF)
            rodata_has_relocs++;
        }
      }
      if (rd_padding != 0 || rodata_has_relocs)
      {
        LOG_YAFF("share-rodata: NOT sharing (.rodata has %u reloc bytes, rd_padding=%u)",
                 rodata_section->reloc ? (unsigned)rodata_section->reloc->data_offset : 0u,
                 (unsigned)rd_padding);
      }
      else
      {
        header.const_rodata_length = (uint32_t)rodata_section->sh_size;
      }
    }
  }
  /* bss_length must include any alignment padding between data and bss,
   * AND between bss and GOT, so that the loader reproduces the exact
   * same distance between rodata and GOT that the linker used for
   * R_ARM_GOTOFF relocations. */
  {
    addr_t data_end = data_section->sh_addr + data_section->sh_size;
    addr_t bss_start = bss_section->sh_addr;
    addr_t bss_end = bss_section->sh_addr + bss_section->sh_size;
    addr_t got_start = s1->got->sh_addr;
    addr_t pad_before_bss = (bss_start > data_end) ? (bss_start - data_end) : 0;
    addr_t pad_after_bss = (got_start > bss_end) ? (got_start - bss_end) : 0;
    header.bss_length = pad_before_bss + bss_section->sh_size + pad_after_bss;
  }

  header.external_libraries_amount = 0;
  header.alignment = 4;
  header.version_major = 0;
  header.version_minor = 0;
  header.external_libraries_amount = s1->nb_loaded_dlls;
  if (s1->text_and_data_separation)
  {
    header.text_and_data_separation = 1;
  }
  else
  {
    header.text_and_data_separation = 0;
  }
  /* Per-image stack/heap hints (bytes). 0xFFFFFFFF = "use the OS default"
   * (kernel-driven stack size; heap free to grow in the shared paged pool).
   * A concrete value lets the kernel bound the process to a fixed footprint
   * (the basis for MPU-guarded, profile-limited processes). The internal
   * TCCState fields default to 0 (option not given) which we map to the
   * default sentinel here. */
  header.stack_size = s1->yaff_stack_size ? s1->yaff_stack_size : 0xFFFFFFFFu;
  header.heap_size = s1->yaff_heap_size ? s1->yaff_heap_size : 0xFFFFFFFFu;
  header.memory_flags = s1->yaff_slow_memory ? YAFF_MEMORY_SLOW : 0;
  /* header.const_rodata_length was set in the data_length block above
   * (rodata_size when -share-rodata, else 0). */
  if (!s1->share_rodata)
    header.const_rodata_length = 0;
  /* The per-process region is the linked range from .rodata's base plus the
   * shared prefix to the end of the GOT, mapped with one subtraction
   * (tcc_yaff_data_region_offset).  Its alignment is the largest any section
   * in it asked for, and the loader has to start it at the same phase. */
  {
    addr_t region_start = rodata_section->sh_addr + header.const_rodata_length;
    addr_t region_end = s1->got->sh_addr + s1->got->sh_size;
    addr_t align = 1;
    for (i = 1; i < s1->nb_sections; i++)
    {
      Section *s = s1->sections[i];
      if (!(s->sh_flags & SHF_ALLOC) || (s->sh_flags & SHF_EXECINSTR) || !s->sh_size)
        continue;
      if (s->sh_addr < region_start || s->sh_addr >= region_end)
        continue;
      if ((addr_t)s->sh_addralign > align)
        align = s->sh_addralign;
    }
    header.data_alignment = (uint32_t)align;
    header.data_alignment_offset = (uint32_t)(region_start & (align - 1));
  }

  fwrite(&header, 1, sizeof(YaffHeader), f);
  aligned_name_len = strlen(name) + 1;
  aligned_name_len = tcc_yaff_align(&header, aligned_name_len);
  fwrite(name, 1, strlen(name) + 1, f);
  for (i = 0; i < aligned_name_len - strlen(name) - 1; ++i)
  {
    fputc(0, f);
  }

  /* Architecture section: what the loader has to be able to provide before it
   * may run this code. Kept ahead of everything else it would have to parse so
   * an image for another part is rejected before any of it is trusted. */
  header.arch_section_offset = ftell(f);
  {
    YaffHotTextArchSection hot_arch;
    YaffArchSection arch_section;
    uint32_t aligned_arch_len;
    tcc_yaff_fill_arch_section(s1, &header, &arch_section);
    aligned_arch_len = tcc_yaff_align(&header, arch_section.size);
    hot_arch.arch = arch_section;
    hot_arch.hot_text_offset = s1->hot_text_start;
    hot_arch.hot_text_length = s1->hot_text_end - s1->hot_text_start;
    fwrite(&hot_arch, 1, arch_section.size, f);
    for (i = 0; i < (int)(aligned_arch_len - arch_section.size); ++i)
    {
      fputc(0, f);
    }
  }

  header.imported_libraries_offset = ftell(f);
  for (i = 0; i < s1->nb_loaded_dlls; ++i)
  {
    DLLReference *dll = s1->loaded_dlls[i];
    aligned_name_len = strlen(dll->name) + 1;
    aligned_name_len = tcc_yaff_align(&header, aligned_name_len);
    fwrite(dll->name, 1, strlen(dll->name) + 1, f);
    for (int j = 0; j < aligned_name_len - strlen(dll->name) - 1; ++j)
    {
      fputc(0, f);
    }
  }

  // tcc_elf_sort_syms(s1, s1->symtab);
  header.relocations_offset = ftell(f);
  header.symbol_table_relocations_amount = tcc_yaff_write_symbol_table_relocations(s1, f);
  header.local_relocations_amount = tcc_yaff_write_local_relocations(s1, f);
  header.data_relocations_amount = tcc_yaff_write_data_relocations(s1, f);
  header.copy_relocations_amount = 0;

  header.imported_symbols_offset = ftell(f);
  header.imported_symbols_amount = tcc_yaff_write_imported_symbols(s1, f, &header);
  header.exported_symbols_offset = ftell(f);
  header.exported_symbols_amount = tcc_yaff_write_exported_symbols(s1, f, &header);
  header.imported_symbols_lookup_offset = ftell(f);

  tcc_allocate_hash_table(&imported_symbols_hashtable, header.imported_symbols_amount + 1,
                          header.imported_symbols_amount);
  tcc_yaff_write_imported_symbols_lookup(s1, f, &header, &imported_symbols_hashtable);
  header.exported_symbols_lookup_offset = ftell(f);

  tcc_allocate_hash_table(&exported_symbols_hashtable, header.exported_symbols_amount + 1,
                          header.exported_symbols_amount);
  tcc_yaff_write_exported_symbols_lookup(s1, f, &header, &exported_symbols_hashtable);

  header.imported_symbols_hash_table_offset = ftell(f);
  if (header.imported_symbols_hash_table_offset % header.alignment != 0)
  {
    for (i = 0; i < header.alignment - (header.imported_symbols_hash_table_offset % header.alignment); ++i)
    {
      fputc(0, f);
    }
    header.imported_symbols_hash_table_offset = ftell(f); // align after padding
  }
  tcc_write_hash_table(&imported_symbols_hashtable, f);
  header.exported_symbols_hash_table_offset = ftell(f);
  if (header.exported_symbols_hash_table_offset % header.alignment != 0)
  {
    for (i = 0; i < header.alignment - (header.exported_symbols_hash_table_offset % header.alignment); ++i)
    {
      fputc(0, f);
    }
    header.exported_symbols_hash_table_offset = ftell(f); // align after padding
  }

  tcc_write_hash_table(&exported_symbols_hashtable, f);

  header.got_length = s1->got->sh_size;
  text_offset = ftell(f);
  aligned_text_offset = (text_offset + 15) & ~15;
  for (i = 0; i < aligned_text_offset - text_offset; ++i)
  {
    fputc(0, f);
  }
  header.text_offset = aligned_text_offset;

  tcc_yaff_write_section_image(text_section, f);
  if (s1->plt)
  {
    tcc_yaff_write_section_image(s1->plt, f);
    header.plt_length = s1->plt->sh_size;
  }

  tcc_yaff_write_section_image(rodata_section, f);
  /* Write alignment padding between rodata and data (if any) */
  {
    addr_t rodata_end = rodata_section->sh_addr + rodata_section->sh_size;
    addr_t data_start = data_section->sh_addr;
    if (data_start > rodata_end) {
      unsigned pad = (unsigned)(data_start - rodata_end);
      for (i = 0; i < pad; ++i)
        fputc(0, f);
    }
  }
  tcc_yaff_write_section_image(data_section, f);
  /* No file padding between data and GOT — the bss region (including
   * any alignment padding before it) is zero-initialized by the loader.
   * bss_length already accounts for the alignment gap. */
  tcc_yaff_write_section_image(s1->got, f);
  /* -g: the debug data, after everything the loader reads. */
  if (s1->do_debug)
  {
    tcc_yaff_pad4(f);
    header.debug_offset = ftell(f);
    header.debug_length = tcc_yaff_write_debug(s1, f);
  }
  fseek(f, 0, SEEK_SET);
  fwrite(&header, 1, sizeof(YaffHeader), f);
  fflush(f);

  /* The diagnostics above are tcc_error_noabort: the image is written anyway,
     so report the failure here or the link exits 0 with a corrupt module. */
  return s1->nb_errors ? -1 : 0;
}
