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

/* state.c -- Frontend global state definitions and the compile lifecycle
 * (tccgen_init / tccgen_compile / tccgen_finish).
 *
 * This is the only file in source/frontend/gen/ that *defines* the shared
 * frontend state; every other file reaches it through gen_priv.h.  Split out
 * of tccgen.c; see docs/plan_tccgen_split.md.
 */

#include "gen_priv.h"

/********************************************************/
/* global variables */

/* loc : local variable index
   ind : output code index
   rsym: return symbol
   anon_sym: anonymous symbol index
*/
ST_DATA int rsym, anon_sym, ind, loc;
ST_DATA int tcc_unit_seq;

ST_DATA Sym *global_stack;
ST_DATA Sym *local_stack;
ST_DATA Sym *define_stack;

ST_DATA Sym *global_label_stack;
ST_DATA Sym *local_label_stack;

Sym *sym_free_first;
void **sym_pools;
int nb_sym_pools;

Sym *all_cleanups, *pending_gotos;
int local_scope;
int func_param_decl_depth;
int yasc_alias_scope; /* decl() reads file-scope specifiers: `alias` is a word */
int floatn_retypedef; /* parse_btype() read glibc's `typedef double _Float64;`: decl() skips it */
int yasc_alias_params, yasc_alias_generic; /* an alias's parameters are read; one said `auto` */
ST_DATA char debug_modes;

FuncallScratch *funcall_scratch_stack;

static void funcall_scratch_free(FuncallScratch *fs)
{
  int i;

  if (!fs)
    return;
  tcc_free(fs->saved_args);
  for (i = 0; i < fs->saved_arg_count; i++)
    tcc_free(fs->saved_args_cid[i]);
  tcc_free(fs->saved_args_cid);
  tcc_free(fs->saved_args_cid_size);
  tcc_free(fs);
}

void funcall_scratch_pop_free(FuncallScratch *fs)
{
  FuncallScratch **p;

  for (p = &funcall_scratch_stack; *p; p = &(*p)->next)
  {
    if (*p == fs)
    {
      *p = fs->next;
      break;
    }
  }
  funcall_scratch_free(fs);
}

static void funcall_scratch_free_all(void)
{
  while (funcall_scratch_stack)
  {
    FuncallScratch *next = funcall_scratch_stack->next;
    funcall_scratch_free(funcall_scratch_stack);
    funcall_scratch_stack = next;
  }
}

PendingAliasDef *pending_aliases;
int nb_pending_aliases;

/* Label-difference symbols for &&lab1 - &&lab0 in static initializers.
   gen_opic folds the difference to `label_diff_marker + <addend diff>` (a
   VT_CONST|VT_SYM value, so every operator but +/- const refuses it) and
   parks the two labels here; init_putv consumes them when it stores a value
   whose sym is the marker. */
Sym label_diff_marker;
Sym *pending_label_diff_plus;
Sym *pending_label_diff_minus;

ST_DATA SValue *vtop;
ST_DATA SValue _vstack[1 + VSTACK_SIZE];

ST_DATA int nocode_wanted; /* no code generation wanted */
ST_DATA int yasc_decl_undefined; /* yasc: the local being declared said `= undefined` */
ST_DATA int unevaluated_operand; /* inside an expr_type operand */
ST_DATA SValue *discarded_call_vtop;

ST_DATA int global_expr; /* true if compound literals must be allocated globally
                            (used during initializers parsing */
ST_DATA CType func_vt;   /* current function return type (used by return instruction) */
ST_DATA int func_var;    /* true if current function is variadic (used by return
                            instruction) */
ST_DATA int func_vc;
ST_DATA int func_ind;
ST_DATA int func_align_pad;
ST_DATA int func_has_label_addr;
ST_DATA const char *funcname;
ST_DATA CType int_type, func_old_type, func_old_void_type, func_old_char_pointer_type, func_old_void_pointer_type,
    func_old_size_t_type, char_type, char_pointer_type, void_pointer_type;

CType libcall_protos[LC_COUNT];

static void init_libcall_protos(void)
{
  static const char sigs[LC_COUNT][5] = {"",    "sP",  "ppP", "cpP",  "ppPs", "cpPs", "iPP", "iPPs",
                                         "ppis", "vps", "pPis", "cPi", "cPP",  "sPP",  "sPs"};
  CType void_type = {VT_VOID}, size_t_type = {VT_SIZE_T};
  CType const_void_pointer = void_type;
  int i, k;
  const_void_pointer.t |= VT_CONSTANT;
  mk_pointer(&const_void_pointer);
  for (i = 1; i < LC_COUNT; i++)
  {
    Sym *ref = NULL, **plast = NULL;
    for (k = 0; sigs[i][k]; k++)
    {
      const char c = sigs[i][k];
      CType *t = c == 'p'   ? &void_pointer_type
                 : c == 'P' ? &const_void_pointer
                 : c == 'c' ? &char_pointer_type
                 : c == 's' ? &size_t_type
                 : c == 'v' ? &void_type
                            : &int_type;
      Sym *s = sym_push(SYM_FIELD, t, 0, 0);
      if (!ref)
      {
        ref = s;
        ref->f.func_call = FUNC_CDECL;
        ref->f.func_type = FUNC_NEW;
        plast = &ref->next;
      }
      else
      {
        *plast = s;
        plast = &s->next;
      }
    }
    *plast = NULL;
    libcall_protos[i].t = VT_FUNC;
    libcall_protos[i].ref = ref;
  }
}


CString initstr;

struct switch_t *cur_switch; /* current switch */

/* list of temporary local variables on the stack in current function. */
struct temp_local_variable arr_temp_local_vars[MAX_TEMP_LOCAL_VARIABLE_NUMBER];
int nb_temp_local_vars;


struct scope *cur_scope, *loop_scope, *root_scope;

/* ------------------------------------------------------------------------- */
/* initialize vstack and types.  This must be done also for tcc -E */
ST_FUNC void tccgen_init(TCCState *s1)
{
  CType size_t_type, void_type;

  vtop = vstack - 1;
  memset(vtop, 0, sizeof *vtop);
  tcc_ir_sym_canonicalizer = canonical_global_sym;

  str_lit_pool_reset();
  yasc_src_reset();
  yasc_default_reset();

  /* define some often used types */
  int_type.t = VT_INT;

  char_type.t = VT_BYTE;
  if (s1->char_is_unsigned)
    char_type.t |= VT_UNSIGNED;
  char_pointer_type = char_type;
  mk_pointer(&char_pointer_type);

  size_t_type.t = VT_SIZE_T;
  size_t_type.ref = NULL;

  void_type.t = VT_VOID;
  void_type.ref = NULL;

  void_pointer_type = void_type;
  mk_pointer(&void_pointer_type);

  func_old_type.t = VT_FUNC;
  func_old_type.ref = sym_push(SYM_FIELD, &int_type, 0, 0);
  func_old_type.ref->f.func_call = FUNC_CDECL;
  func_old_type.ref->f.func_type = FUNC_OLD;

  func_old_void_type.t = VT_FUNC;
  func_old_void_type.ref = sym_push(SYM_FIELD, &void_type, 0, 0);
  func_old_void_type.ref->f.func_call = FUNC_CDECL;
  func_old_void_type.ref->f.func_type = FUNC_OLD;

  func_old_char_pointer_type.t = VT_FUNC;
  func_old_char_pointer_type.ref = sym_push(SYM_FIELD, &char_pointer_type, 0, 0);
  func_old_char_pointer_type.ref->f.func_call = FUNC_CDECL;
  func_old_char_pointer_type.ref->f.func_type = FUNC_OLD;

  func_old_void_pointer_type.t = VT_FUNC;
  func_old_void_pointer_type.ref = sym_push(SYM_FIELD, &void_pointer_type, 0, 0);
  func_old_void_pointer_type.ref->f.func_call = FUNC_CDECL;
  func_old_void_pointer_type.ref->f.func_type = FUNC_OLD;

  func_old_size_t_type.t = VT_FUNC;
  func_old_size_t_type.ref = sym_push(SYM_FIELD, &size_t_type, 0, 0);
  func_old_size_t_type.ref->f.func_call = FUNC_CDECL;
  func_old_size_t_type.ref->f.func_type = FUNC_OLD;
  init_libcall_protos();
#ifdef precedence_parser
  init_prec();
#endif
  cstr_new(&initstr);
}

ST_FUNC int tccgen_compile(TCCState *s1)
{
  funcname = "";
  func_ind = -1;
  s1->split_func_start = -1;
  anon_sym = SYM_FIRST_ANOM;
  tcc_unit_seq++;
  pending_aliases = NULL;
  nb_pending_aliases = 0;
  gfunc_regpair_reset(s1);
  s1->tu_parsed = 0; /* a previous TU's */
  tcc_free(s1->yasc_module);
  s1->yasc_module = NULL;
  s1->yasc_main_decl_seen = 0;
  /* a module's C header is internal unless it says `module public NAME;`; a
     previous TU's word is not this one's */
  s1->yasc_module_private = 1;
  yasc_module_reset();
  yasc_methods_reset();
  s1->tu_first_sym = symtab_section ? symtab_section->data_offset / sizeof(ElfW(Sym)) : 1;
  nocode_wanted = DATA_ONLY_WANTED; /* no code outside of functions */
  discarded_call_vtop = NULL;
  attr_checks_reset(); /* -Wformat, -Wunused-result, -Wdeprecated-declarations */
  call_arg_checks_unwind(NULL);
  objsize_calls_unwind(NULL);
  fortify_calls_unwind(NULL);
  decl_list_unwind(NULL);
  /* an error may have left them set mid-'&' */
  unary_addr_operand = 0;
  indir_keep_lvalue = 0;
  debug_modes = (s1->do_debug ? 1 : 0) | s1->test_coverage << 1;
  /* Function sections made when the object is written (function_text_section) */
  s1->text_split_pending = s1->function_sections && s1->output_type == TCC_OUTPUT_OBJ && !s1->do_debug;

  tcc_debug_start(s1);
  tcc_tcov_start(s1);
#if defined(TCC_TARGET_ARM) || defined(TCC_TARGET_ARM_THUMB)
  arm_init(s1);
#elif defined TCC_TARGET_X86_64
  x86_64_init(s1);
#endif
  /* The `predef macros` stamp is taken when the <command line> buffer closes,
     which is well after this point -- so everything here used to be billed to
     it, and the label reads as if it were all macro parsing.  It is not: the
     58 builtin prototypes were built here (now only armed, each is built when
     its name is first interned -- see predef_protos.c), and a ladder of extra -D flags
     prices a warm macro definition at ~15 us, i.e. ~2.6 ms for the ~170
     predefines against a 17 ms window.  Split the window so the two are
     attributable separately. */
  tcc_init_stamp("gen prologue");
  if (s1->predef_protos_pending)
  {
    s1->predef_protos_pending = 0;
    tccgen_predef_protos_arm();
  }
  tcc_init_stamp("predef protos");
#ifdef INC_DEBUG
  printf("%s: **** new file\n", file->filename);
#endif
  unused_unit_begin(s1);
  s1->diag_anchor = s1->diag_decl_seq = 0;
  s1->diag_stop = 0;
  parse_flags = PARSE_FLAG_PREPROCESS | PARSE_FLAG_TOK_NUM | PARSE_FLAG_TOK_STR;
  next();
  s1->diag_in_parse = 1;
  tccgen_decls_recovering(s1); /* decl(VT_CONST), going on after errors */
  s1->diag_in_parse = 0;
  s1->diag_anchor = DIAG_ANCHOR_END; /* what follows speaks after every declaration */
  /* yasc modules: check the exports again and write the interface */
  yasc_implicit_import_warnings(s1);
  if (s1->yasc_module)
    yasc_module_finish(s1);
  else if (s1->yasc_c_header_text.size)
    tcc_warning("'#pragma yasc c_header' outside a module: no C header is written from this file");
  /* -fmodule-interface: the file had no function body after its exports */
  if (s1->module_interface)
  {
    if (!s1->yasc_module)
      tcc_error_noabort("-fmodule-interface: '%s' is not a module (no 'module NAME;')", file ? file->filename : "?");
    return 0;
  }
  /* Drop the statics nothing live refers to, and define the objects whose
   * initializers were saved (-fdrop-unused-statics). */
  prune_unused_statics(s1);
  /* Every definition has been seen: settle the tentative ones before any
   * deferred body addresses them. */
  finalize_tentative_definitions(s1);
  s1->tu_parsed = 1;
  /* The bodies replay token numbers: the names can go to the spill file. */
  tok_names_spill();
  /* Bodies saved for -finline-functions-called-once: generate them now that
   * every call site in the TU is known. */
  gen_deferred_function_bodies(s1);
  gen_owed_inline_functions(s1);
  /* .text back in memory for good: the passes below reshape it */
  text_window_unspill_all(s1);
  /* End-of-TU analysis: compute call-graph reachability and the set of
   * static globals with no reachable readers.  Must run before
   * gen_late_reopt_functions so newly-flagged writer functions get picked
   * up by the existing late_reopt loop. */
  /* After an error the unit is only checked (recover.c): what follows only
   * recompiles bodies to optimize them, which would check them twice. */
  const int recompile = !s1->recover_flipped;
  if (TCC_OPT(s1, opt_dead_store) && recompile)
    tcc_ir_tu_analyze_dead_statics();
  /* Propagate noreturn from callees to callers: for any function whose
   * tokens were preserved by the gen_function noreturn-trigger AND whose
   * call graph now includes a func_noreturn callee, set func_late_reopt
   * so gen_late_reopt_functions re-emits it with noreturn-call DCE.
   *
   * Static inline callees are emitted by gen_inline_functions(), after the
   * first end-of-TU propagation point.  Speculatively kept callers are
   * therefore cleaned up after a second propagation/reopt pass below. */
  if (TCC_OPT(s1, opt_dce) && TCC_OPT(s1, optimize) >= 2 && recompile)
    tcc_ir_tu_propagate_noreturn_to_callers();
  if (recompile)
    gen_late_reopt_functions(s1);
  /* tu_static_writer functions were kept in inline_fns (gen_function's auto-
   * inline path) so the end-of-TU dead-static analysis could re-compile them
   * via late_reopt to drop dead static stores.  Those whose static turned out
   * to be live were never flagged func_late_reopt, so they need no re-compile —
   * but they were already emitted standalone at definition time.  Free their
   * tokens and orphan the sym, otherwise gen_inline_functions re-emits the body
   * a second time (the symbol just bumps forward, orphaning the first copy and
   * doubling the function's .text footprint — e.g. a memset(static) inlined to a
   * direct store would emit twice).  Skip functions still flagged for re-emit,
   * kept for noreturn propagation (cleaned up below), or legitimately inlinable
   * (gen_inline_functions already skips those, and their tokens are needed for
   * call-site inlining). */
  for (int fi = 0; fi < s1->nb_inline_fns; fi++)
  {
    struct InlineFunc *ifn = s1->inline_fns[fi];
    if (!ifn || !ifn->sym || !ifn->sym->type.ref)
      continue;
    if (!ifn->sym->type.ref->f.tu_static_writer)
      continue;
    if (ifn->sym->type.ref->f.func_late_reopt || ifn->sym->type.ref->f.func_keep_tokens_for_noreturn ||
        ifn->sym->type.ref->f.func_auto_inline || ifn->sym->type.ref->f.func_eval_only_inline)
      continue;
    if (ifn->func_str)
    {
      tok_str_free(ifn->func_str);
      ifn->func_str = NULL;
    }
    ifn->sym = NULL;
  }
  gen_inline_functions(s1);
  if (TCC_OPT(s1, opt_dce) && TCC_OPT(s1, optimize) >= 2 && !s1->recover_flipped)
  {
    tcc_ir_tu_propagate_noreturn_to_callers();
    gen_late_reopt_functions(s1);
    for (int fi = 0; fi < s1->nb_inline_fns; fi++)
    {
      struct InlineFunc *ifn = s1->inline_fns[fi];
      if (!ifn || !ifn->sym || !ifn->sym->type.ref)
        continue;
      if (!ifn->sym->type.ref->f.func_keep_tokens_for_noreturn)
        continue;
      if (ifn->sym->type.ref->f.func_late_reopt)
        continue; /* re-emit pending — leave alone */
      /* Speculative token-keep is no longer needed.  Free tokens and
       * orphan sym so gen_inline_functions doesn't re-emit. */
      ifn->sym->type.ref->f.func_keep_tokens_for_noreturn = 0;
      if (ifn->func_str)
      {
        tok_str_free(ifn->func_str);
        ifn->func_str = NULL;
      }
      ifn->sym = NULL;
    }
  }
  /* The statics dropped as unused are still checked for errors. */
  check_dropped_statics(s1);
  /* and the inlined ones never generated on their own, by the flow checks */
  check_uncompiled_inline_functions(s1);
  /* an error in a saved body nothing parsed (tcc_error_stash) */
  tcc_error_stash_unraised(s1);
  /* -Wtainted-format: the summaries across the unit's functions, the reports */
  tcc_ir_taint_unit_end();
  /* a plain pointer parameter whose body was never parsed (decl/plain_param.c) */
  yasc_pp_finish();
  /* -Wunused-*: the file-scope statics nothing named */
  unused_unit_end(s1);
  /* The AAPCS entries of the r0/r1 functions whose address is taken. */
  regpair_adapt_pending_aliases();
  gfunc_regpair_emit_adapters(s1);
  /* What the optimizer left unreferenced goes too. */
  gc_unreferenced_statics(s1);
  resolve_pending_aliases();
  yasc_errors_emit(s1); /* the error names this file used */
  /* -Wcross-tu: the global symbols' types, for the link */
  if (s1->warn_cross_tu & WARN_ON)
    tcc_typesig_unit(s1, s1->current_filename ? s1->current_filename : file ? file->filename : "");
  check_vstack();
  /* end of translation unit info */
#if TCC_EH_FRAME
  tcc_eh_frame_end(s1);
#endif
  tcc_debug_end(s1);
  tcc_tcov_end(s1);
  return 0;
}

void tcc_bench_log_phase(TCCState *s1, const char *operation, const char *name, unsigned *total_time,
                                unsigned *count, unsigned elapsed)
{
  if (!s1 || !s1->do_bench)
    return;
  *total_time += elapsed;
  (*count)++;
  tcc_bench_log(s1, operation, name, elapsed);
}

ST_FUNC void tccgen_finish(TCCState *s1)
{
  tcc_recover_scopes_free();
  tcc_debug_end(s1); /* just in case of errors: free memory */

  /* An error raised while a call site was replaying an inline body longjmps
     past inline_restore_label_bindings(), stranding the token/label arrays it
     would have freed. */
  inline_release_hidden_label_bindings();
  free_deferred_functions(s1);
  yasc_tagged_free(); /* their tag Syms die with the unit */
  yasc_gborrows_free(); /* keyed by the unit's global Syms */
  yasc_tb_pending_free();
  /* a body save an error cut (decl.c save_body_cut): its entry and message;
     the tokens went with the macro stack */
  if (s1->save_body_deferred)
  {
    tcc_free(s1->save_body_deferred->pack);
    tcc_free(s1->save_body_deferred);
    s1->save_body_deferred = NULL;
  }
  if (s1->save_body_inline)
  {
    tcc_free(s1->save_body_inline->pack);
    inline_func_free_rare(s1->save_body_inline);
    tcc_free(s1->save_body_inline);
    s1->save_body_inline = NULL;
  }
  saved_blocks_drop();
  tcc_free(s1->save_body_msg);
  s1->save_body_msg = NULL;
  vla_param_exprs_free(s1); /* a declarator's, its function never parsed */
  unused_unit_free(s1);
  tcc_ir_taint_unit_free();
  free_dropped_statics(s1);
  gfunc_regpair_reset(s1);
  free_tentative_definitions(s1);
  tcc_icf_reset();
  tcc_gen_machine_outline_reset();

  str_lit_pool_free();
  yasc_src_reset();
  yasc_default_reset();
  attr_checks_reset();
  call_arg_checks_unwind(NULL); /* an error out of a call's arguments */
  objsize_calls_unwind(NULL);
  fortify_calls_unwind(NULL);
  decl_list_reset();             /* ... or out of a declaration list */
  gen_op_vector_reset(); /* frees the last function's vector recipes */

  /* Release per-TU function write summaries (Sym* keys are about to become
   * invalid as global_stack is popped). */
  tcc_ir_func_write_summary_clear_all();
  /* Same for the TU-wide read/call summary used by dead-static-store elim. */
  tcc_ir_tu_func_summary_clear_all();
  /* The purity, constant-result and switch-snapshot caches are keyed by
   * token number, and token numbers start over with the next file on the
   * command line: left alone, a call in a later file to a function that got
   * the same number found this file's function's facts (and was folded to
   * its return value). */
  tcc_ir_reset_func_purity_cache(s1);
  s1->func_const_result_cache_count = 0;
  tcc_ir_free_switch_func_cache(s1);
  funcall_scratch_free_all();

  tcc_free(pending_aliases);
  pending_aliases = NULL;
  nb_pending_aliases = 0;

  /* Reclaim inner VLA dimension token streams that were never materialized
     (abstract / function-pointer declarators, e.g. `typedef void(*)(int[][n()])`).
     Consumed ones were already freed and NULLed in func_vla_arg_code. */
  if (s1->vla_inner_exprs)
  {
    for (int i = 0; i < s1->nb_vla_inner_exprs; i++)
      tcc_free(s1->vla_inner_exprs[i]);
    tcc_free(s1->vla_inner_exprs);
    s1->vla_inner_exprs = NULL;
    s1->nb_vla_inner_exprs = 0;
  }

  /* Free any label-difference fixups left over from a symbol/label diff
     (e.g. `int z = &"s"[1] - &"s"[0];`) that appeared in a GLOBAL initializer
     with no enclosing function: gen_function's resolver only runs per function
     body, so a global-only translation unit would leak the fixup node.  We only
     RECLAIM them here, deliberately not re-applying the st_value-difference
     patch: the slot already holds the addend difference written by init_putv,
     and re-resolving at global scope changes that emitted value (the existing
     resolver is meant for in-function computed-goto label diffs).  Leaving the
     value untouched keeps codegen identical to before — this is purely a leak
     fix. */
  {
    LabelDiffFixup *f = s1->label_diff_fixups;
    while (f)
    {
      LabelDiffFixup *next = f->next;
      tcc_free(f);
      f = next;
    }
    s1->label_diff_fixups = NULL;
  }

  /* If compilation aborted while generating a function, the per-function IR
     block allocated in gen_function() may not have been released (because we
     unwind via longjmp). Free it here to avoid leaks on compile errors. */
  if (s1->ir)
  {
    tcc_ir_free(s1->ir);
    s1->ir = NULL;
  }

  free_inline_functions(s1);
  /* Before the pop: nothing may materialise a prototype onto a dying stack. */
  tccgen_predef_protos_disarm();
  nested_names_reset(); /* an error may leave a nested function's name bound */
  sym_params_spill_close(); /* the parameter lists still in memory, while their types live */
  funcname_copies_free(); /* an error out of a body skips its gen_function end */
  yasc_errors_reset();
  yasc_slices_reset();
  /* an error out of a scope leaves its defer bodies */
  for (Sym *cls = all_cleanups; cls; cls = cls->prev)
    if (cls->type.t && cls->defer_str)
      tok_str_free(cls->defer_str), cls->defer_str = NULL;
  sym_pop(&global_stack, NULL, 0);
  sym_pop(&local_stack, NULL, 0);
  sym_parked_free_all();
  /* free nested functions array */
  for (int i = 0; i < s1->nested_funcs_capacity; i++)
  {
    if (s1->nested_funcs[i])
      nested_func_release(s1->nested_funcs[i]);
    tcc_free(s1->nested_funcs[i]);
  }
  nested_names_free();
  tcc_free(s1->nested_funcs);
  s1->nested_funcs = NULL;
  s1->nb_nested_funcs = 0;
  s1->nested_funcs_capacity = 0;
  /* free preprocessor macros */
  free_defines(NULL);
  sym_pointer_nodes_free();
  sym_short_pools_free();
  /* the spill file of saved bodies */
  tok_str_spill_close();
  /* free sym_pools */
  dynarray_reset(&sym_pools, &nb_sym_pools);
  sym_heads_free();
  sym_facts_free_all();
  decl_place_free(); /* where names were last declared: the next unit numbers them again */
  shadow_free();
  /* by token number: the next unit numbers its tokens again */
  tcc_free(s1->sys_globals);
  s1->sys_globals = NULL;
  s1->sys_globals_size = 0;
  cstr_free(&initstr);
  dynarray_reset(&stk_data, &nb_stk_data);
  while (cur_switch)
    end_switch();
  local_scope = 0;
  loop_scope = NULL;
  all_cleanups = NULL;
  pending_gotos = NULL;
  nb_temp_local_vars = 0;
  global_label_stack = NULL;
  local_label_stack = NULL;
  cur_text_section = NULL;
  sym_free_first = NULL;
}
