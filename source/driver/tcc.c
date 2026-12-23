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
#include "tcctools.c"

#if defined(TCC_IS_NATIVE) && defined(TARGETOS_YasOS)
#include <sys/perf.h>
#endif

static const char help[] = "Tiny C Compiler " TCC_VERSION " - Copyright (C) 2001-2006 Fabrice Bellard\n"
                           "Usage: tcc [options...] [-o outfile] [-c] infile(s)...\n"
                           "       tcc [options...] -run infile (or --) [arguments...]\n"
                           "General options:\n"
                           "  -c           compile only - generate an object file\n"
                           "  -o outfile   set output filename\n"
                           "  -run         run compiled source\n"
                           "  -fflag       set or reset (with 'no-' prefix) 'flag' (see tcc -hh)\n"
                           "  -Wwarning    set or reset (with 'no-' prefix) 'warning' (see tcc -hh)\n"
                           "  -w           disable all warnings\n"
                           "  -v --version show version\n"
                           "  -vv          show search paths or loaded files\n"
                           "  -h -hh       show this, show more help\n"
                           "  -bench       show compilation statistics\n"
                           "  -            use stdin pipe as infile\n"
                           "  @listfile    read arguments from listfile\n"
                           "Preprocessor options:\n"
                           "  -Idir        add include path 'dir'\n"
                           "  -Dsym[=val]  define 'sym' with value 'val'\n"
                           "  -Usym        undefine 'sym'\n"
                           "  -E           preprocess only\n"
                           "Linker options:\n"
                           "  -Ldir        add library path 'dir'\n"
                           "  -llib        link with dynamic or static library 'lib'\n"
                           "  -r           generate (relocatable) object file\n"
                           "  -shared      generate a shared library/dll\n"
                           "  -rdynamic    export all global symbols to dynamic linker\n"
                           "  -soname      set name for shared library to be used at runtime\n"
                           "  -Wl,-opt[=val]  set linker option (see tcc -hh)\n"
                           "Debugger options:\n"
                           "  -g           generate stab runtime debug info\n"
                           "  -gdwarf[-x]  generate dwarf runtime debug info\n"
#ifdef TCC_TARGET_PE
                           "  -g.pdb       create .pdb debug database\n"
#endif
#ifdef CONFIG_TCC_BCHECK
                           "  -b           compile with built-in memory and bounds checker (implies "
                           "-g)\n"
#endif
#ifdef CONFIG_TCC_BACKTRACE
                           "  -bt[N]       link with backtrace (stack dump) support [show max N "
                           "callers]\n"
#endif
                           "Misc. options:\n"
                           "  -std=version define __STDC_VERSION__ according to version (c11/gnu11)\n"
                           "  -x[c|a|b|n]  specify type of the next infile (C,ASM,BIN,NONE)\n"
                           "  -nostdinc    do not use standard system include paths\n"
                           "  -nostdlib    do not link with standard crt and libraries\n"
                           "  -Bdir        set tcc's private include/library dir\n"
                           "  -M[M]D       generate make dependency file [ignore system files]\n"
                           "  -M[M]        as above but no other output\n"
                           "  -MF file     specify dependency file name\n"
#ifdef CONFIG_TCC_DEBUG
                           "  -dump-ir     dump IR (pre/post optimizations)\n"
#endif
#if defined(TCC_TARGET_I386) || defined(TCC_TARGET_X86_64)
                           "  -m32/64      defer to i386/x86_64 cross compiler\n"
#endif
#if defined(TCC_TARGET_ARM) || defined(TCC_TARGET_ARM_THUMB)
                           "ARM. options:\n"
                           "  -mfloat-abi                       specify ABI for floating point unit\n"
                           "  -mfpu=type                        specify FPU type for ARM hard float\n"
                           "  -mno-pic-data-is-text-relative    separate .text and .data with base "
                           "register addressing instead of PC-relative\n"
                           "  -fno-pic                          position-dependent code at a fixed address "
                           "(kernels): absolute data, no GOT, r9 allocatable\n"
#endif
                           "Tools:\n"
                           "  create library  : tcc -ar [crstvx] lib [files]\n"
                           "  C header of yasc: tcc -yasc-c-header yasc/x.h [-o x.h]\n"
                           "  lay out source  : tcc -format [-i] [-n] [files] (docs/tcc_format.md)\n"
#ifdef TCC_TARGET_PE
                           "  create def file : tcc -impdef lib.dll [-v] [-o lib.def]\n"
#endif
    ;

static const char help2[] = "Tiny C Compiler " TCC_VERSION " - More Options\n"
                            "Special options:\n"
                            "  -P -P1                        with -E: no/alternative #line output\n"
                            "  -dD -dM                       with -E: output #define directives\n"
                            "  -pthread                      same as -D_REENTRANT and -lpthread\n"
                            "  -On                           same as -D__OPTIMIZE__ for n > 0\n"
                            "  -Wp,-opt                      same as -opt\n"
                            "  -include file                 include 'file' above each input file\n"
                            "  -isystem dir                  add 'dir' to system include path\n"
                            "  -iyasc dir                    add 'dir' to include path, its headers are yasc\n"
                            "  -static                       link to static libraries (not "
                            "recommended)\n"
                            "  -dumpversion                  print version\n"
                            "  -print-search-dirs            print search paths\n"
                            "  -dt                           with -run/-E: auto-define 'test_...' "
                            "macros\n"
                            "yasc modules (docs/yasc/modules.md):\n"
                            "  -fmodule-dir=dir              write module interfaces (.ymi) to dir, "
                            "look for them there first\n"
                            "  -fmodule-deps                 print each file's 'module', 'import' and "
                            "'header-import' lines, compile nothing\n"
                            "  -fmodule-header=dir           also write a module's C header, dir/a/b.h "
                            "for module a.b\n"
                            "  -fmodule-header-private=dir   where a `module private NAME;` unit's C header "
                            "goes instead\n"
                            "Reading yasc in an editor (docs/yasc/editor.md):\n"
                            "  -fdump-decls                  print where each declared name is, as file:line:col:kind:name\n"
                            "Ignored options:\n"
                            "  -arch -C --param -pedantic -pipe -s -traditional\n"
                            "-W[no-]... warnings:\n"
                            "  all                           turn on some (*) warnings\n"
                            "  extra                         turn on more: fall-through, empty bodies,\n"
                            "                                sign-compare, type-limits, unused parameters\n"
                            "  error[=warning]               stop after warning (any or specified)\n"
                            "  write-strings                 strings are const\n"
                            "  unsupported                   warn about ignored options, pragmas, "
                            "etc.\n"
                            "  implicit-function-declaration warn for missing prototype (*)\n"
                            "  discarded-qualifiers          warn when const is dropped (*)\n"
                            "  nonnull                       warn on null for a nonnull parameter (*)\n"
                            "-f[no-]... flags:\n"
                            "  unsigned-char                 default char is unsigned\n"
                            "  signed-char                   default char is signed\n"
                            "  common                        use common section instead of bss\n"
                            "  leading-underscore            decorate extern symbols\n"
                            "  ms-extensions                 allow anonymous struct in struct\n"
                            "  dollars-in-identifiers        allow '$' in C symbols\n"
                            "  reverse-funcargs              evaluate function arguments right to "
                            "left\n"
                            "  gnu89-inline                  'extern inline' is like 'static inline'\n"
                            "  asynchronous-unwind-tables    create eh_frame section [on]\n"
                            "  test-coverage                 create code coverage code\n"
                            "  syntax-only                   parse and check, write nothing\n"
                            "  diagnostics-color[=always|never|auto]\n"
                            "                                colour errors and warnings [auto: on a terminal]\n"
                            "  diagnostics-show-caret        the source line under each diagnostic\n"
                            "  diagnostics-show-option       [-Wname] after each warning [both: on a\n"
                            "                                terminal or with -fdiagnostics-color]\n"
                            "  diagnostics-show-line-numbers the source line's number [on]\n"
                            "  diagnostics-plain-output      one plain line each: no colour, no source\n"
                            "  diagnostics-format=text|json|sarif\n"
                            "                                diagnostics as gcc's JSON or SARIF 2.1.0 on stderr\n"
                            "  diagnostics-parseable-fixits  print fix-its as 'fix-it:' lines\n"
                            "  visibility=default|hidden|internal|protected\n"
                            "                                visibility of definitions without one\n"
                            "-m... target specific options:\n"
                            "  ms-bitfields                  use MSVC bitfield layout\n"
#ifdef TCC_TARGET_ARM
                            "  float-abi                     hard/softfp on arm\n"
                            "  inline-atomics                read-modify-write atomics as LDREX/STREX loops\n"
#endif
#ifdef TCC_TARGET_X86_64
                            "  no-sse                        disable floats on x86_64\n"
#endif
                            "-Wl,... linker options:\n"
                            "  -nostdlib                     do not link with standard crt/libs\n"
                            "  -nodefaultlibs                do not link any default libs (incl. compiler-rt)\n"
                            "  -[no-]whole-archive           load lib(s) fully/only as needed\n"
                            "  -export-all-symbols           same as -rdynamic\n"
                            "  -export-dynamic               same as -rdynamic\n"
                            "  -image-base= -Ttext=          set base address of executable\n"
                            "  -section-alignment=           set section alignment in executable\n"
#ifdef TCC_TARGET_PE
                            "  -file-alignment=              set PE file alignment\n"
                            "  -stack=                       set PE stack reserve\n"
                            "  -large-address-aware          set related PE option\n"
                            "  -subsystem=[console/windows]  set PE subsystem\n"
                            "  -oformat=[pe-* binary]        set executable output format\n"
                            "Predefined macros:\n"
                            "  tcc -E -dM - < nul\n"
#else
                            "  -rpath=                       set dynamic library search path\n"
                            "  -enable-new-dtags             set DT_RUNPATH instead of DT_RPATH\n"
                            "  -soname=                      set DT_SONAME elf tag\n"
#if defined(TCC_TARGET_MACHO)
                            "  -install_name=                set DT_SONAME elf tag (soname macOS "
                            "alias)\n"
#endif
                            "  -Bsymbolic                    set DT_SYMBOLIC elf tag\n"
                            "  -oformat=[elf32/64-* binary]  set executable output format\n"
                            "  -init= -fini= -Map= -as-needed -O   (ignored)\n"
                            "Predefined macros:\n"
                            "  tcc -E -dM - < /dev/null\n"
#endif
                            "See also the manual for more details.\n";

static const char version[] = "tcc version " TCC_VERSION
#ifdef TCC_GITHASH
                              " " TCC_GITHASH
#endif
#ifdef CONFIG_TCC_O0_ONLY
                              " O0-only"
#endif
                              " ("
#ifdef TCC_TARGET_I386
                              "i386"
#elif defined TCC_TARGET_X86_64
                              "x86_64"
#elif defined TCC_TARGET_C67
                              "C67"
#elif defined TCC_TARGET_ARM
                              "ARM"
#elif defined TCC_TARGET_ARM_THUMB
                              "ARM Thumb"
#ifdef TCC_ARM_EABI
                              " eabi"
#ifdef TCC_ARM_HARDFLOAT
                              "hf"
#endif
#endif
#elif defined TCC_TARGET_ARM64
                              "AArch64"
#elif defined TCC_TARGET_RISCV64
                              "riscv64"
#endif
#ifdef TCC_TARGET_PE
                              " Windows"
#elif defined(TCC_TARGET_MACHO)
                              " Darwin"
#elif TARGETOS_FreeBSD || TARGETOS_FreeBSD_kernel
                              " FreeBSD"
#elif TARGETOS_OpenBSD
                              " OpenBSD"
#elif TARGETOS_NetBSD
                              " NetBSD"
#elif TARGETOS_YasOS
                              " YasOS"
#else
                              " Linux"
#endif
                              ")\n";

static void print_dirs(const char *msg, char **paths, int nb_paths)
{
  int i;
  printf("%s:\n%s", msg, nb_paths ? "" : "  -\n");
  for (i = 0; i < nb_paths; i++)
    printf("  %s\n", paths[i]);
}

static void print_search_dirs(TCCState *s)
{
  printf("install: %s\n", s->tcc_lib_path);
  /* print_dirs("programs", NULL, 0); */
  print_dirs("include", s->sysinclude_paths, s->nb_sysinclude_paths);
  print_dirs("libraries", s->library_paths, s->nb_library_paths);
  printf("libtcc1:\n  %s/%s\n", s->library_paths[0], CONFIG_TCC_CROSSPREFIX TCC_LIBTCC1);
#if !defined TCC_TARGET_PE && !defined TCC_TARGET_MACHO
  print_dirs("crt", s->crt_paths, s->nb_crt_paths);
  printf("elfinterp:\n  %s\n", DEFAULT_ELFINTERP(s));
#endif
}

static void set_environment(TCCState *s)
{
  char *path;

  path = getenv("C_INCLUDE_PATH");
  if (path != NULL)
  {
    tcc_add_sysinclude_path(s, path);
  }
  path = getenv("CPATH");
  if (path != NULL)
  {
    tcc_add_include_path(s, path);
  }
  /* as CPATH, for -iyasc */
  path = getenv("YASC_INCLUDE_PATH");
  if (path != NULL)
  {
    tcc_add_yasc_include_path(s, path);
  }
  path = getenv("LIBRARY_PATH");
  if (path != NULL)
  {
    tcc_add_library_path(s, path);
  }
}

/* noinline: inlined into main(), its 1 KiB buffer stays allocated for the whole
 * compile, under every parser/optimizer frame. */
__attribute__((noinline)) static char *default_outputfile(TCCState *s, const char *first_file)
{
  char buf[1024];
  char *ext;
  const char *name = "a";

  if (first_file && strcmp(first_file, "-"))
    name = tcc_basename(first_file);
  snprintf(buf, sizeof(buf), "%s", name);
  ext = tcc_fileextension(buf);
#ifdef TCC_TARGET_PE
  if (s->output_type == TCC_OUTPUT_DLL)
    strcpy(ext, ".dll");
  else if (s->output_type == TCC_OUTPUT_EXE)
    strcpy(ext, ".exe");
  else
#endif
  if ((s->just_deps || s->output_type == TCC_OUTPUT_OBJ) && !s->option_r && *ext)
    strcpy(ext, ".o");
  else
    strcpy(buf, "a.out");
  return tcc_strdup(buf);
}

/* TCC_PERF_TABLE=1 asks for the full syscall table instead of the compact one
 * (see the use site) — for reading one compile by hand. */
TCC_DBG_ENV_FLAG(perf_full_table, "TCC_PERF_TABLE")

/* yasc interfaces built on demand (decl/module.c yasc_need_build): a compile
   that imports a module whose interface is missing or older than its source
   stops; that interface is built (-fmodule-interface, a fresh state, the same
   options) and the compile runs again.  The top job is being built; an
   interface may need others first, so they stack, and a module already on the
   stack is a cycle between export sections. */
typedef struct
{
  char *module, *src, *by;
  int resume_n; /* the file the stopped compile was at */
} YascJob;
#define YASC_JOBS_MAX 64
static YascJob yasc_jobs[YASC_JOBS_MAX];
static int nb_yasc_jobs;
static char **yasc_built;
static int nb_yasc_built;

static void yasc_jobs_clear(void)
{
  while (nb_yasc_jobs)
  {
    YascJob *j = &yasc_jobs[--nb_yasc_jobs];
    tcc_free(j->module);
    tcc_free(j->src);
    tcc_free(j->by);
  }
}

/* After a compile: 1 when there is a job to run (or a stopped compile to run
   again) at file *N; *RET is the compile's result, set to 1 on a failure */
static int yasc_jobs_next(TCCState *s, int *ret, int *n, int n_start)
{
  TCCState *s1 = s; /* tcc_error_noabort's */
  int i;

  if (*ret && s->yasc_need_src)
  {
    for (i = 0; i < nb_yasc_jobs; i++)
      if (!strcmp(yasc_jobs[i].module, s->yasc_need_module))
        break;
    if (i < nb_yasc_jobs)
    {
      CString cs;
      int k;
      cstr_new(&cs);
      for (k = i; k < nb_yasc_jobs; k++)
        cstr_printf(&cs, "%s'%s' imports '%s' (%s)", k == i ? "" : ", ", yasc_jobs[k].module,
                    k + 1 < nb_yasc_jobs ? yasc_jobs[k + 1].module : s->yasc_need_module,
                    k + 1 < nb_yasc_jobs ? yasc_jobs[k + 1].by : s->yasc_need_by);
      cstr_ccat(&cs, 0);
      tcc_error_noabort("the export sections of these modules import each other: %s: no interface of this cycle can "
                        "be built first; an import that only function bodies need goes below its module's export "
                        "block",
                        (char *)cs.data);
      cstr_free(&cs);
      yasc_jobs_clear();
      *ret = 1;
      return 0;
    }
    for (i = 0; i < nb_yasc_built; i++)
      if (!strcmp(yasc_built[i], s->yasc_need_module))
        break;
    if (i < nb_yasc_built || nb_yasc_jobs == YASC_JOBS_MAX)
    {
      if (i < nb_yasc_built)
        tcc_error_noabort("the interface of module '%s' was built from '%s' and is still not found up to date: is an "
                          "older copy found first (-fmodule-dir=, -I)?%s",
                          s->yasc_need_module, s->yasc_need_src,
                          s->module_header_dir ? " (or its C header: is the -fmodule-header= directory on the "
                                                 "include path?)"
                                               : "");
      else
        tcc_error_noabort("module interfaces nested too deep building '%s'", s->yasc_need_module);
      yasc_jobs_clear();
      *ret = 1;
      return 0;
    }
    yasc_jobs[nb_yasc_jobs].module = tcc_strdup(s->yasc_need_module);
    yasc_jobs[nb_yasc_jobs].src = tcc_strdup(s->yasc_need_src);
    yasc_jobs[nb_yasc_jobs].by = tcc_strdup(s->yasc_need_by);
    yasc_jobs[nb_yasc_jobs].resume_n = nb_yasc_jobs ? 0 : n_start;
    nb_yasc_jobs++;
    *ret = 0;
    *n = 0;
    return 1;
  }
  if (nb_yasc_jobs)
  {
    YascJob *j = &yasc_jobs[nb_yasc_jobs - 1];
    if (*ret)
    {
      tcc_error_noabort("cannot build the interface of module '%s' from '%s' (imported at %s)", j->module, j->src,
                        j->by);
      yasc_jobs_clear();
      *ret = 1;
      return 0;
    }
    dynarray_add(&yasc_built, &nb_yasc_built, tcc_strdup(j->module));
    *n = j->resume_n;
    nb_yasc_jobs--;
    tcc_free(j->module);
    tcc_free(j->src);
    tcc_free(j->by);
    return 1;
  }
  return 0;
}

int main(int argc0, char **argv0)
{
  TCCState *s, *s1;
  int ret = 0, opt, n = 0, t = 0, done, bench, n_start;
  unsigned start_time = 0, end_time = 0;
  const char *first_file;
  int argc;
  char **argv;
  FILE *ppfp = stdout;

  tcc_init_stamp("main entry");
  tcc_memory_tiers_setup();
redo:
  argc = argc0, argv = argv0;
  tcc_set_realloc(NULL);
  s = s1 = tcc_new();
  tcc_init_stamp("state new");
#ifdef CONFIG_TCC_SWITCHES /* predefined options */
  tcc_set_options(s, CONFIG_TCC_SWITCHES);
#endif
#ifdef TCC_TARGET_YASOS
  s->output_format = TCC_OUTPUT_FORMAT_YAFF;
#endif
  opt = tcc_parse_args(s, &argc, &argv, 1);
  tcc_init_stamp("parse args");
  if (opt < 0)
  {
    ret = 1;
    goto cleanup_early;
  }
  n_start = n;
  if (nb_yasc_jobs)
  {
    tcc_yasc_interface_job(s, yasc_jobs[nb_yasc_jobs - 1].src);
    n = 0;
  }

  if (n == 0)
  {
    if (opt == OPT_HELP)
    {
      fputs(help, stdout);
      if (!s->verbose)
      {
        ret = 0;
        goto cleanup_early;
      }
      ++opt;
    }
    if (opt == OPT_HELP2)
    {
      fputs(help2, stdout);
      ret = 0;
      goto cleanup_early;
    }
    if (opt == OPT_M32 || opt == OPT_M64)
    {
      ret = tcc_tool_cross(s, argv, opt);
      goto cleanup_early;
    }
    if (s->verbose)
      printf("%s", version);
    if (opt == OPT_AR)
    {
      ret = tcc_tool_ar(s, argc, argv);
      goto cleanup_early;
    }
    if (opt == OPT_YASC_C_HEADER)
    {
      ret = tcc_tool_yasc_c_header(s, argc, argv);
      goto cleanup_early;
    }
    if (opt == OPT_FORMAT)
    {
      ret = tcc_tool_format(s, argc, argv);
      goto cleanup_early;
    }
#ifdef TCC_TARGET_PE
    if (opt == OPT_IMPDEF)
    {
      ret = tcc_tool_impdef(s, argc, argv);
      goto cleanup_early;
    }
#endif
    if (opt == OPT_V)
    {
      ret = 0;
      goto cleanup_early;
    }
    if (opt == OPT_PRINT_DIRS)
    {
      /* initialize search dirs */
      set_environment(s);
      tcc_set_output_type(s, TCC_OUTPUT_MEMORY);
      print_search_dirs(s);
      ret = 0;
      goto cleanup_early;
    }

    int real_files = 0;
    for (int i = 0; i < s->nb_files; ++i)
      if (!(s->files[i]->type & (AFF_GROUP_START | AFF_GROUP_END)))
        ++real_files;

    if (real_files == 0)
    {
      tcc_error_noabort("no input files");
    }
    else if (s->output_type == TCC_OUTPUT_PREPROCESS)
    {
      if (s->outfile && 0 != strcmp("-", s->outfile))
      {
        ppfp = fopen(s->outfile, "wb");
        if (!ppfp)
          tcc_error_noabort("could not write '%s'", s->outfile);
      }
    }
    else if (s->output_type == TCC_OUTPUT_OBJ && !s->option_r)
    {
      if (s->nb_libraries)
        tcc_error_noabort("cannot specify libraries with -c");
      else if (real_files > 1 && s->outfile)
        tcc_error_noabort("cannot specify output file with -c many files");
    }
    if (s->nb_errors)
    {
      ret = 1;
      goto cleanup_early;
    }
    if (s->do_bench)
      start_time = tcc_getclock_ms();
  }

  set_environment(s);
  /* -fsyntax-only: compile each file as for -c, and write nothing */
  if (s->output_type == 0 && s->syntax_only)
    s->output_type = TCC_OUTPUT_OBJ;
  if (s->output_type == 0)
    s->output_type = TCC_OUTPUT_EXE;
  tcc_set_output_type(s, s->output_type);
  tcc_init_stamp("output type");
  s->ppfp = ppfp;

  if ((s->output_type == TCC_OUTPUT_MEMORY || s->output_type == TCC_OUTPUT_PREPROCESS) && (s->dflag & 16))
  { /* -dt option */
    if (t)
      s->dflag |= 32;
    s->run_test = ++t;
    if (n)
      --n;
  }

  tcc_link_arena_prepare(s);

  /* compile or add each files or library */
  first_file = NULL;
  do
  {
    struct filespec *f = s->files[n];

    if (f->type & (AFF_GROUP_START | AFF_GROUP_END))
    {
      if (s->output_type == TCC_OUTPUT_OBJ && !s->option_r)
        continue;
    }

    if (f->type & AFF_GROUP_START)
    {
      int depth = 1;
      int group_start = n + 1;
      int group_end = group_start;

      for (; group_end < s->nb_files; ++group_end)
      {
        if (s->files[group_end]->type & AFF_GROUP_START)
          ++depth;
        else if (s->files[group_end]->type & AFF_GROUP_END)
        {
          if (--depth == 0)
            break;
        }
      }

      if (group_end >= s->nb_files)
      {
        ret = tcc_error_noabort("missing --end-group");
        break;
      }

      s->new_undef_sym = 0;
      for (int i = group_start; i < group_end && ret == 0; ++i)
      {
        struct filespec *g = s->files[i];
        s->filetype = g->type;
        if (g->type & AFF_TYPE_LIB)
        {
          ret = tcc_add_library(s, g->name);
        }
        else
        {
          if (1 == s->verbose)
            printf("-> %s\n", g->name);
          if (!first_file && g->name[0])
            first_file = g->name;
          ret = tcc_add_file(s, g->name);
        }
      }

      /* The new_undef_sym flag fires whenever a new SHN_UNDEF symbol is
         added, even if a later archive in the same pass resolved it or
         the remaining undefs can only be satisfied by earlier archives
         in the group.  Only skip the rescan when no currently unresolved
         symbol is satisfiable by any cached archive. */
      if (ret == 0 && s->new_undef_sym) {
        if (!tcc_group_has_satisfiable_undefs(s))
          s->new_undef_sym = 0;
      }

      while (ret == 0 && s->new_undef_sym)
      {
        s->new_undef_sym = 0;
        s->group_rescan_loaded = 0;
        for (int i = group_start; i < group_end && ret == 0; ++i)
        {
          struct filespec *g = s->files[i];
          const char *ext;
          if (g->type & AFF_TYPE_LIB)
          {
            ret = tcc_add_library(s, g->name);
          }
          else
          {
            ext = tcc_fileextension(g->name);
            if (ext[0] && !strcmp(ext + 1, "a"))
              ret = tcc_add_file(s, g->name);
          }
        }
        /* If no archive members were loaded in this rescan pass,
           further rescans are futile — remaining undefs are linker-
           script symbols or simply unresolvable by these archives. */
        if (s->group_rescan_loaded == 0)
          break;
      }

      /* the loop condition's ++n steps past the end marker */
      n = group_end;
      continue;
    }
    else if (f->type & AFF_GROUP_END)
    {
      ret = tcc_error_noabort("unmatched --end-group");
      break;
    }

    s->filetype = f->type;
    if (f->type & AFF_TYPE_LIB)
    {
      ret = tcc_add_library(s, f->name);
    }
    else
    {
      if (1 == s->verbose)
        printf("-> %s\n", f->name);
      if (!first_file)
        first_file = f->name;
      ret = tcc_add_file(s, f->name);
    }
  } while (++n < s->nb_files && 0 == ret && (s->output_type != TCC_OUTPUT_OBJ || s->option_r || !first_file));

  if (s->do_bench)
    end_time = tcc_getclock_ms();

  if (s->run_test)
  {
    t = 0;
  }
  else if (s->output_type == TCC_OUTPUT_PREPROCESS)
  {
    ;
  }
  else if (0 == ret)
  {
    if (s->output_type == TCC_OUTPUT_MEMORY)
    {
    }
    else
    {
      if (!s->outfile)
        s->outfile = default_outputfile(s, first_file);
      if (!s->just_deps && !s->syntax_only && !s->module_interface)
      {
        ret = tcc_output_file(s, s->outfile);
        tcc_init_stamp("write output");
        /* -fstack-usage / -fcallgraph-info: x.su / x.ci beside x.o */
        if (!ret && s->output_type == TCC_OUTPUT_OBJ && (s->stack_usage || s->callgraph_info))
          ret = tcc_stack_usage_write(s, s->outfile);
      }
      if (!ret && s->gen_deps)
        gen_makedeps(s, s->outfile, s->deps_outfile);
    }
  }

  if (yasc_jobs_next(s, &ret, &n, n_start))
  {
    tcc_delete(s);
    goto redo;
  }

  done = 1;
  if (t)
    done = 0; /* run more tests with -dt -run */
  else if (ret)
  {
    if (s->nb_errors)
      ret = 1;
    /* else keep the original exit code from tcc_run() */
  }
  else if (n < s->nb_files)
    done = 0; /* compile more files with -c */

#if defined(TCC_IS_NATIVE) && defined(TARGETOS_YasOS)
  /* Before tcc_print_stats, not after. The syscall counters are a running
     total for the process, so a dump taken after the bench tables have been
     printed counts the tables' own serial writes -- which at ~40 lines is
     larger than every real syscall of a small compile put together, and made
     `write` read as 61% of syscall time in the first profiling run.
     Compact form: TCC_PERF_TABLE=1 asks for the full table when reading one
     compile by hand. */
  if (s->do_bench) {
    if (perf_full_table())
      perf_dump_print(1);
    else
      perf_dump_print_compact(1);
  }
#endif

  if (done && !ret && s->do_bench)
    tcc_print_stats(s, end_time - start_time);

  {
    extern void tcc_pass_timing_dump(void);
    tcc_pass_timing_dump(); /* opt-in via TCC_PASS_TIMING env var; self-gates */
  }

  /* fences the -bench/PASS_TIME printing above out of the delete phase: UART
     writes are milliseconds here and would otherwise be billed to tcc_delete.
     A row's delta is the time since the previous stamp, so this row carries the
     printing cost itself. */
  tcc_init_stamp("bench prints");
  bench = s->do_bench;
  tcc_delete(s);
  tcc_init_stamp("state delete");

  if (!done)
    goto redo;
  if (bench)
    tcc_init_stamps_dump();
  if (ppfp && ppfp != stdout)
    fclose(ppfp);
  return ret;

cleanup_early:
  tcc_delete(s);
  if (ppfp && ppfp != stdout)
    fclose(ppfp);
  return ret;
}
