/*
 *  TCC - Tiny C Compiler
 *
 *  Linker Script Support - Implementation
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

#include "tccld.h"
#include "tcc.h"
#include <ctype.h>
#include <string.h>

/* Token types for linker script lexer */
#define LDTOK_EOF (-1)
#define LDTOK_NAME 256
#define LDTOK_NUM 257
#define LDTOK_STRING 258
#define LDTOK_LE 259
#define LDTOK_GE 260
#define LDTOK_EQ 261
#define LDTOK_NE 262
#define LDTOK_LAND 263
#define LDTOK_LOR 264

/* Parser state */
typedef struct LDParser
{
  TCCState *s1;
  LDScript *ld;
  int fd;          /* file descriptor */
  const char *str; /* string input (if parsing from string) */
  int str_pos;     /* position in string */
  int cc;          /* pushed back character (top of the push-back stack) */
  int cc2;         /* second pushed back character, below cc */
  int rpos, rlen;  /* file input buffered: one read() per byte cost a
                      system call per character of the script */
  unsigned char rbuf[512];
  char tok_buf[1024];
  int tok;
  addr_t tok_num;
  int expr_has_loadaddr;
  int expr_loadaddr_section_idx;
  char expr_loadaddr_name[64];
  /* LOADADDR() is only known after layout, so an expression holding it is
     evaluated with LOADADDR = 0 -- its addend -- and the coefficient of
     LOADADDR in the value just parsed rides along: assigning the result
     needs coefficient 1 (`LOADADDR(.data) - 0x20000`), anything else
     (`0 - LOADADDR(.x)`, `LOADADDR(.x) & ~3`) cannot be resolved. */
  addr_t expr_coef;
  int expr_loadaddr_nonlinear;
  int expr_uses_dot; /* the expression read the location counter */
  int expr_reads_layout; /* ... or a script symbol whose value layout decides,
                            or one the script has not assigned yet */
  int expr_reads_self;   /* ... or the symbol being assigned (assign_idx) */
  int assign_idx;
  int final;       /* layout is done: symbols and LOADADDR() have their addresses */
  CString *rec;    /* collects the text of the tokens consumed, if set */
  int dot_section; /* between output sections: the one '.' follows, -1 once
                      '.' was set to an absolute address */
} LDParser;

/* ================= Lexer ================= */

static int ld_getc(LDParser *p)
{
  if (p->cc != -1)
  {
    int c = p->cc;
    p->cc = p->cc2;
    p->cc2 = -1;
    return c;
  }
  if (p->str)
  {
    if (p->str[p->str_pos] == '\0')
      return EOF;
    return p->str[p->str_pos++];
  }
  if (p->rpos >= p->rlen)
  {
    ssize_t n = read(p->fd, p->rbuf, sizeof p->rbuf);
    if (n <= 0)
      return EOF;
    p->rpos = 0;
    p->rlen = (int)n;
  }
  return p->rbuf[p->rpos++];
}

static void ld_ungetc(LDParser *p, int c)
{
  p->cc2 = p->cc;
  p->cc = c;
}

static void ld_skip_whitespace(LDParser *p)
{
  int c;
  for (;;)
  {
    c = ld_getc(p);
    if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v')
      continue;
    if (c == '/')
    {
      int c2 = ld_getc(p);
      if (c2 == '*')
      {
        /* block comment */
        int prev = 0;
        while ((c = ld_getc(p)) != EOF)
        {
          if (c == '/' && prev == '*')
            break;
          prev = c;
        }
        continue;
      }
      else if (c2 == '/')
      {
        /* line comment */
        while ((c = ld_getc(p)) != EOF && c != '\n')
          ;
        continue;
      }
      else
      {
        ld_ungetc(p, c2);
        ld_ungetc(p, c);
        return;
      }
    }
    ld_ungetc(p, c);
    return;
  }
}

static int ld_is_name_start(int c)
{
  return isalpha(c) || c == '_' || c == '$';
}

static int ld_is_name_char(int c)
{
  return isalnum(c) || c == '_' || c == '.' || c == '*' || c == '?' || c == '$' || c == '-';
}

static int ld_lex_token(LDParser *p)
{
  int c;
  char *q;

  ld_skip_whitespace(p);
  c = ld_getc(p);

  if (c == EOF)
  {
    p->tok = LDTOK_EOF;
    return LDTOK_EOF;
  }

  /* String literal */
  if (c == '"')
  {
    q = p->tok_buf;
    while ((c = ld_getc(p)) != EOF && c != '"')
    {
      if (q - p->tok_buf < (int)sizeof(p->tok_buf) - 1)
        *q++ = c;
    }
    *q = '\0';
    p->tok = LDTOK_STRING;
    return LDTOK_STRING;
  }

  /* Number (hex or decimal) */
  if (isdigit(c) || (c == '0'))
  {
    q = p->tok_buf;
    *q++ = c;
    if (c == '0')
    {
      c = ld_getc(p);
      if (c == 'x' || c == 'X')
      {
        *q++ = c;
        while ((c = ld_getc(p)) != EOF && isxdigit(c))
        {
          if (q - p->tok_buf < (int)sizeof(p->tok_buf) - 1)
            *q++ = c;
        }
        ld_ungetc(p, c);
        *q = '\0';
        p->tok_num = strtoull(p->tok_buf, NULL, 16);
        p->tok = LDTOK_NUM;
        return LDTOK_NUM;
      }
      ld_ungetc(p, c);
    }
    while ((c = ld_getc(p)) != EOF && isdigit(c))
    {
      if (q - p->tok_buf < (int)sizeof(p->tok_buf) - 1)
        *q++ = c;
    }
    /* Check for K, M, G suffixes */
    if (c == 'K' || c == 'k')
    {
      *q = '\0';
      p->tok_num = strtoull(p->tok_buf, NULL, 0) * 1024;
    }
    else if (c == 'M' || c == 'm')
    {
      *q = '\0';
      p->tok_num = strtoull(p->tok_buf, NULL, 0) * 1024 * 1024;
    }
    else if (c == 'G' || c == 'g')
    {
      *q = '\0';
      p->tok_num = strtoull(p->tok_buf, NULL, 0) * 1024 * 1024 * 1024;
    }
    else
    {
      ld_ungetc(p, c);
      *q = '\0';
      p->tok_num = strtoull(p->tok_buf, NULL, 0);
    }
    p->tok = LDTOK_NUM;
    return LDTOK_NUM;
  }

  if (c == '.' || c == '*')
  {
    int c2 = ld_getc(p);
    int starts_name;
    if (c == '.')
      starts_name = ld_is_name_char(c2);
    else
      starts_name = (c2 == '.' || c2 == '_' || c2 == '$' || c2 == '-' || c2 == '*' || c2 == '?' || isalpha(c2));

    if (!starts_name)
    {
      ld_ungetc(p, c2);
      p->tok = c;
      p->tok_buf[0] = c;
      p->tok_buf[1] = '\0';
      return c;
    }

    q = p->tok_buf;
    *q++ = c;
    if (c2 != EOF)
      *q++ = c2;
    while ((c = ld_getc(p)) != EOF)
    {
      if (ld_is_name_char(c))
      {
        if (q - p->tok_buf < (int)sizeof(p->tok_buf) - 1)
          *q++ = c;
      }
      else
      {
        break;
      }
    }
    ld_ungetc(p, c);
    *q = '\0';
    p->tok = LDTOK_NAME;
    return LDTOK_NAME;
  }

  /* Identifier or keyword */
  if (ld_is_name_start(c))
  {
    q = p->tok_buf;
    *q++ = c;
    while ((c = ld_getc(p)) != EOF)
    {
      if (ld_is_name_char(c))
      {
        if (q - p->tok_buf < (int)sizeof(p->tok_buf) - 1)
          *q++ = c;
      }
      else
      {
        break;
      }
    }
    ld_ungetc(p, c);
    *q = '\0';
    p->tok = LDTOK_NAME;
    return LDTOK_NAME;
  }

  /* Operators and punctuation */
  p->tok = c;
  p->tok_buf[0] = c;
  p->tok_buf[1] = '\0';

  /* Check for multi-character operators */
  {
    static const struct { char c1, c2; short tok; } pairs[] = {
        {'<', '=', LDTOK_LE}, {'>', '=', LDTOK_GE},   {'=', '=', LDTOK_EQ},
        {'!', '=', LDTOK_NE}, {'&', '&', LDTOK_LAND}, {'|', '|', LDTOK_LOR},
    };
    int c2 = ld_getc(p);
    int i;
    for (i = 0; i < (int)(sizeof pairs / sizeof pairs[0]); i++)
      if (c == pairs[i].c1 && c2 == pairs[i].c2)
      {
        p->tok_buf[1] = c2;
        p->tok_buf[2] = '\0';
        p->tok = pairs[i].tok;
        return p->tok;
      }
    ld_ungetc(p, c2);
  }
  if (c == '>')
  {
    int c2 = ld_getc(p);
    if (c2 == '>')
    {
      p->tok_buf[1] = '>';
      p->tok_buf[2] = '\0';
      return c; /* >> */
    }
    ld_ungetc(p, c2);
  }
  else if (c == '<')
  {
    int c2 = ld_getc(p);
    if (c2 == '<')
    {
      p->tok_buf[1] = '<';
      p->tok_buf[2] = '\0';
      return c; /* << */
    }
    ld_ungetc(p, c2);
  }

  return c;
}

static int ld_next_token(LDParser *p)
{
  if (p->rec)
  {
    char num[32];
    const char *text = p->tok_buf;
    if (p->tok == LDTOK_NUM)
    {
      snprintf(num, sizeof num, "0x%llx", (unsigned long long)p->tok_num);
      text = num;
    }
    cstr_cat(p->rec, text, -1);
    cstr_ccat(p->rec, ' ');
  }
  return ld_lex_token(p);
}

static int ld_expect(LDParser *p, int tok)
{
  TCCState *s1 = p->s1;
  if (p->tok != tok)
  {
    if (tok < 256)
    {
      int ret = tcc_error_noabort("linker script: expected '%c'", tok);
      ld_next_token(p);
      return ret;
    }
    else
    {
      int ret = tcc_error_noabort("linker script: unexpected token");
      ld_next_token(p);
      return ret;
    }
  }
  ld_next_token(p);
  return 0;
}

/* ================= Dynamic Pattern Management ================= */

/* Add a pattern to an output section with dynamic allocation.
 * Returns pointer to the new pattern or NULL on error. */
static LDSectionPattern *ld_add_pattern(LDOutputSection *os, int keep)
{
    if (os->nb_patterns >= os->patterns_capacity) {
        /* Grow the patterns array */
        int new_capacity = os->patterns_capacity == 0 ? 4 : os->patterns_capacity * 2;
        LDSectionPattern *new_patterns = tcc_realloc(os->patterns, 
                                                      new_capacity * sizeof(LDSectionPattern));
        if (!new_patterns)
            return NULL;
        os->patterns = new_patterns;
        os->patterns_capacity = new_capacity;
    }
    
    LDSectionPattern *pat = &os->patterns[os->nb_patterns++];
    memset(pat, 0, sizeof(*pat));
    pat->keep = keep;
    pat->type = LD_PAT_GLOB;
    return pat;
}

/* Free all dynamically allocated patterns in an output section */
static void ld_free_patterns(LDOutputSection *os)
{
    if (os->patterns) {
        tcc_free(os->patterns);
        os->patterns = NULL;
    }
    os->nb_patterns = 0;
    os->patterns_capacity = 0;
}

/* ================= Expression Parser ================= */

static addr_t ld_parse_expr(LDParser *p);

static addr_t ld_parse_cond(LDParser *p);

static int ld_parse_assert(LDParser *p, LDOutputSection *os, addr_t *val);

/* An ASSERT may also read a symbol an input object defines. */
static addr_t ld_final_symbol_value(LDParser *p, const LDSymbol *sym)
{
  TCCState *s1 = p->s1;
  int sym_idx;
  if (sym->defined)
    return sym->value;
  sym_idx = find_elf_sym(s1->symtab, sym->name);
  if (sym_idx)
  {
    const ElfW(Sym) *esym = &((ElfW(Sym) *)s1->symtab->data)[sym_idx];
    if (esym->st_shndx == SHN_ABS)
      return esym->st_value;
    if (esym->st_shndx != SHN_UNDEF && esym->st_shndx < SHN_LORESERVE)
      return s1->sections[esym->st_shndx]->sh_addr + esym->st_value;
  }
  tcc_error_noabort("linker script: undefined symbol '%s' in ASSERT", sym->name);
  return 0;
}

static addr_t ld_parse_primary(LDParser *p)
{
  addr_t val = 0;
  addr_t coef = 0;
  addr_t align;
  int idx;

  if (p->tok == LDTOK_NUM)
  {
    val = p->tok_num;
    ld_next_token(p);
  }
  else if (p->tok == '.')
  {
    /* Location counter */
    val = p->ld->location_counter;
    p->expr_uses_dot = 1;
    ld_next_token(p);
  }
  else if (p->tok == LDTOK_NAME)
  {
    /* Function call or symbol */
    if (!strcmp(p->tok_buf, "ALIGN"))
    {
      addr_t base = p->ld->location_counter;
      ld_next_token(p);
      ld_expect(p, '(');
      /* ld_parse_cond, not ld_parse_expr: a nested expression must not reset
         the enclosing expression's LOADADDR / '.' state. */
      align = ld_parse_cond(p);
      if (p->expr_coef)
        p->expr_loadaddr_nonlinear = 1;
      if (p->tok == ',')
      {
        base = align;
        ld_next_token(p);
        align = ld_parse_cond(p);
        if (p->expr_coef)
          p->expr_loadaddr_nonlinear = 1;
      }
      else
        p->expr_uses_dot = 1;
      ld_expect(p, ')');
      if (align == 0)
        align = 1;
      val = (base + align - 1) & ~(align - 1);
    }
    else if (!strcmp(p->tok_buf, "ORIGIN"))
    {
      ld_next_token(p);
      ld_expect(p, '(');
      if (p->tok == LDTOK_NAME)
      {
        idx = ld_script_find_memory_region(p->ld, p->tok_buf);
        if (idx >= 0)
          val = p->ld->memory_regions[idx].origin;
        ld_next_token(p);
      }
      ld_expect(p, ')');
    }
    else if (!strcmp(p->tok_buf, "LENGTH"))
    {
      ld_next_token(p);
      ld_expect(p, '(');
      if (p->tok == LDTOK_NAME)
      {
        idx = ld_script_find_memory_region(p->ld, p->tok_buf);
        if (idx >= 0)
          val = p->ld->memory_regions[idx].length;
        ld_next_token(p);
      }
      ld_expect(p, ')');
    }
    else if (!strcmp(p->tok_buf, "SIZEOF"))
    {
      TCCState *s1 = p->s1;
      ld_next_token(p);
      ld_expect(p, '(');
      tcc_error_noabort("linker script: SIZEOF() is not supported");
      while (p->tok != ')' && p->tok != LDTOK_EOF)
        ld_next_token(p);
      ld_expect(p, ')');
    }
    else if (!strcmp(p->tok_buf, "ADDR"))
    {
      TCCState *s1 = p->s1;
      ld_next_token(p);
      ld_expect(p, '(');
      tcc_error_noabort("linker script: ADDR() is not supported");
      while (p->tok != ')' && p->tok != LDTOK_EOF)
        ld_next_token(p);
      ld_expect(p, ')');
    }
    else if (!strcmp(p->tok_buf, "LOADADDR"))
    {
      ld_next_token(p);
      ld_expect(p, '(');
      if (p->tok == LDTOK_NAME)
      {
        /* The section may be defined further down the script
           (`__data_start_flash__ = LOADADDR(.data);` before `.data`):
           keep the name and resolve it once the script is parsed. */
        /* One section per expression: a second, different one has no
           single LMA to add an addend to. */
        if (p->expr_has_loadaddr && strcmp(p->expr_loadaddr_name, p->tok_buf))
          p->expr_loadaddr_nonlinear = 1;
        p->expr_has_loadaddr = 1;
        p->expr_loadaddr_section_idx = ld_script_find_output_section(p->ld, p->tok_buf);
        pstrcpy(p->expr_loadaddr_name, sizeof(p->expr_loadaddr_name), p->tok_buf);
        ld_next_token(p);
      }
      ld_expect(p, ')');
      /* LOADADDR is resolved after layout: 0 here, coefficient 1. */
      val = 0;
      coef = 1;
      if (p->final)
      {
        coef = 0;
        if (p->expr_loadaddr_section_idx >= 0)
          val = p->ld->output_section_loadaddrs[p->expr_loadaddr_section_idx];
      }
    }
    else if (!strcmp(p->tok_buf, "ASSERT"))
    {
      ld_parse_assert(p, NULL, &val);
      coef = p->expr_coef;
    }
    else if (!strcmp(p->tok_buf, "DEFINED"))
    {
      ld_next_token(p);
      ld_expect(p, '(');
      if (p->tok == LDTOK_NAME)
      {
        int idx = ld_script_find_or_create_symbol(p->ld, p->tok_buf);
        val = (idx >= 0 && p->ld->symbols[idx].defined) ? 1 : 0;
        ld_next_token(p);
      }
      ld_expect(p, ')');
    }
    else
    {
      /* Symbol reference */
      int idx = ld_script_find_or_create_symbol(p->ld, p->tok_buf);
      if (idx >= 0)
      {
        LDSymbol *ref = &p->ld->symbols[idx];
        if (idx == p->assign_idx)
          p->expr_reads_self = 1;
        if (!ref->defined || ref->section_idx >= 0 || ref->expr)
          p->expr_reads_layout = 1;
      }
      if (p->final && idx >= 0)
        val = ld_final_symbol_value(p, &p->ld->symbols[idx]);
      else if (idx >= 0 && p->ld->symbols[idx].defined)
      {
        LDSymbol *sym = &p->ld->symbols[idx];
        val = sym->value;
        if (sym->has_loadaddr)
        {
          /* A symbol that is itself LOADADDR(x) + addend: its value here
             is the addend, and it carries x along. */
          val = sym->loadaddr_addend;
          coef = 1;
          if (p->expr_has_loadaddr && strcmp(p->expr_loadaddr_name, sym->loadaddr_name))
            p->expr_loadaddr_nonlinear = 1;
          p->expr_has_loadaddr = 1;
          p->expr_loadaddr_section_idx = sym->loadaddr_section_idx;
          pstrcpy(p->expr_loadaddr_name, sizeof(p->expr_loadaddr_name), sym->loadaddr_name);
        }
      }
      ld_next_token(p);
    }
  }
  else if (p->tok == '(')
  {
    /* ld_parse_cond, not ld_parse_expr: a nested expression must not reset
       what the enclosing one has seen (`LOADADDR(.x) + (4)`). */
    ld_next_token(p);
    val = ld_parse_cond(p);
    coef = p->expr_coef;
    ld_expect(p, ')');
  }
  else if (p->tok == '~')
  {
    ld_next_token(p);
    val = ~ld_parse_primary(p);
    if (p->expr_coef)
      p->expr_loadaddr_nonlinear = 1;
  }
  else if (p->tok == '!')
  {
    ld_next_token(p);
    val = !ld_parse_primary(p);
    if (p->expr_coef)
      p->expr_loadaddr_nonlinear = 1;
  }
  else if (p->tok == '+')
  {
    ld_next_token(p);
    val = ld_parse_primary(p);
    coef = p->expr_coef;
  }
  else if (p->tok == '-')
  {
    ld_next_token(p);
    val = -ld_parse_primary(p);
    coef = -p->expr_coef;
  }

  p->expr_coef = coef;
  return val;
}

/* For an operator that cannot keep LOADADDR linear (/ % << >> & ^ |). */
static void ld_expr_nonlinear_if(LDParser *p, addr_t coef1, addr_t coef2)
{
  if (coef1 || coef2)
    p->expr_loadaddr_nonlinear = 1;
  p->expr_coef = 0;
}

static addr_t ld_parse_mul(LDParser *p)
{
  addr_t val = ld_parse_primary(p);
  addr_t coef = p->expr_coef;
  while (p->tok == '*' || p->tok == '/' || p->tok == '%')
  {
    int op = p->tok;
    addr_t val2, coef2;
    ld_next_token(p);
    val2 = ld_parse_primary(p);
    coef2 = p->expr_coef;
    if (op == '*')
    {
      /* (a + c1*L) * (b + c2*L) stays linear only when one side is constant */
      if (coef && coef2)
        p->expr_loadaddr_nonlinear = 1;
      coef = coef * val2 + coef2 * val;
      val *= val2;
    }
    else
    {
      ld_expr_nonlinear_if(p, coef, coef2);
      coef = 0;
      if (op == '/' && val2)
        val /= val2;
      else if (op == '%' && val2)
        val %= val2;
    }
  }
  p->expr_coef = coef;
  return val;
}

static addr_t ld_parse_add(LDParser *p)
{
  addr_t val = ld_parse_mul(p);
  addr_t coef = p->expr_coef;
  addr_t val2;
  while (p->tok == '+' || p->tok == '-')
  {
    int op = p->tok;
    ld_next_token(p);
    val2 = ld_parse_mul(p);
    if (op == '+')
    {
      val += val2;
      coef += p->expr_coef;
    }
    else
    {
      val -= val2;
      coef -= p->expr_coef;
    }
  }
  p->expr_coef = coef;
  return val;
}

static addr_t ld_parse_shift(LDParser *p)
{
  addr_t val = ld_parse_add(p);
  addr_t coef = p->expr_coef;
  addr_t val2;
  while ((p->tok == '<' && p->tok_buf[1] == '<') || (p->tok == '>' && p->tok_buf[1] == '>'))
  {
    int op = p->tok;
    ld_next_token(p);
    val2 = ld_parse_add(p);
    ld_expr_nonlinear_if(p, coef, p->expr_coef);
    coef = 0;
    if (op == '<')
      val <<= val2;
    else
      val >>= val2;
  }
  p->expr_coef = coef;
  return val;
}

static addr_t ld_parse_relational(LDParser *p)
{
  addr_t val = ld_parse_shift(p);
  addr_t coef = p->expr_coef;
  while (p->tok == LDTOK_LE || p->tok == LDTOK_GE || p->tok == '<' || p->tok == '>')
  {
    int op = p->tok;
    addr_t val2;
    ld_next_token(p);
    val2 = ld_parse_shift(p);
    val = op == LDTOK_LE ? val <= val2 : op == LDTOK_GE ? val >= val2 : op == '<' ? val < val2 : val > val2;
    ld_expr_nonlinear_if(p, coef, p->expr_coef);
    coef = 0;
  }
  p->expr_coef = coef;
  return val;
}

static addr_t ld_parse_equality(LDParser *p)
{
  addr_t val = ld_parse_relational(p);
  addr_t coef = p->expr_coef;
  while (p->tok == LDTOK_EQ || p->tok == LDTOK_NE)
  {
    int op = p->tok;
    addr_t val2;
    ld_next_token(p);
    val2 = ld_parse_relational(p);
    val = (val == val2) == (op == LDTOK_EQ);
    ld_expr_nonlinear_if(p, coef, p->expr_coef);
    coef = 0;
  }
  p->expr_coef = coef;
  return val;
}

static addr_t ld_parse_and(LDParser *p)
{
  addr_t val = ld_parse_equality(p);
  addr_t coef = p->expr_coef;
  while (p->tok == '&')
  {
    ld_next_token(p);
    val &= ld_parse_equality(p);
    ld_expr_nonlinear_if(p, coef, p->expr_coef);
    coef = 0;
  }
  p->expr_coef = coef;
  return val;
}

static addr_t ld_parse_xor(LDParser *p)
{
  addr_t val = ld_parse_and(p);
  addr_t coef = p->expr_coef;
  while (p->tok == '^')
  {
    ld_next_token(p);
    val ^= ld_parse_and(p);
    ld_expr_nonlinear_if(p, coef, p->expr_coef);
    coef = 0;
  }
  p->expr_coef = coef;
  return val;
}

static addr_t ld_parse_or(LDParser *p)
{
  addr_t val = ld_parse_xor(p);
  addr_t coef = p->expr_coef;
  while (p->tok == '|')
  {
    ld_next_token(p);
    val |= ld_parse_xor(p);
    ld_expr_nonlinear_if(p, coef, p->expr_coef);
    coef = 0;
  }
  p->expr_coef = coef;
  return val;
}

static addr_t ld_parse_land(LDParser *p)
{
  addr_t val = ld_parse_or(p);
  addr_t coef = p->expr_coef;
  while (p->tok == LDTOK_LAND)
  {
    addr_t val2;
    ld_next_token(p);
    val2 = ld_parse_or(p);
    val = val && val2;
    ld_expr_nonlinear_if(p, coef, p->expr_coef);
    coef = 0;
  }
  p->expr_coef = coef;
  return val;
}

static addr_t ld_parse_lor(LDParser *p)
{
  addr_t val = ld_parse_land(p);
  addr_t coef = p->expr_coef;
  while (p->tok == LDTOK_LOR)
  {
    addr_t val2;
    ld_next_token(p);
    val2 = ld_parse_land(p);
    val = val || val2;
    ld_expr_nonlinear_if(p, coef, p->expr_coef);
    coef = 0;
  }
  p->expr_coef = coef;
  return val;
}

static addr_t ld_parse_cond(LDParser *p)
{
  addr_t val = ld_parse_lor(p), yes, no;
  addr_t yes_coef;
  if (p->tok != '?')
    return val;
  if (p->expr_coef)
    p->expr_loadaddr_nonlinear = 1;
  ld_next_token(p);
  yes = ld_parse_cond(p);
  yes_coef = p->expr_coef;
  ld_expect(p, ':');
  no = ld_parse_cond(p);
  if (val)
    p->expr_coef = yes_coef;
  return val ? yes : no;
}

static addr_t ld_parse_expr(LDParser *p)
{
  p->expr_has_loadaddr = 0;
  p->expr_loadaddr_section_idx = -1;
  p->expr_loadaddr_name[0] = '\0';
  p->expr_uses_dot = 0;
  p->expr_reads_layout = 0;
  p->expr_reads_self = 0;
  p->expr_coef = 0;
  p->expr_loadaddr_nonlinear = 0;
  return ld_parse_cond(p);
}

/* `sym = <expr holding LOADADDR(x)>`: keep x and the expression's value
   with LOADADDR = 0 as the addend; layout adds x's LMA to it.  Only an
   expression of the form LOADADDR(x) + constant can be resolved that way;
   anything else is refused rather than given a wrong address. */
static int ld_symbol_set_loadaddr(LDParser *p, LDSymbol *sym, addr_t val)
{
  TCCState *s1 = p->s1;
  if (!p->expr_has_loadaddr)
    return 0;
  if (p->expr_loadaddr_nonlinear || (p->expr_coef != 0 && p->expr_coef != 1))
    return tcc_error_noabort("linker script: %s: LOADADDR() can only have a constant added to or "
                             "subtracted from it",
                             sym->name);
  if (p->expr_coef == 0)
    return 0; /* LOADADDR(x) - LOADADDR(x): it cancelled out, a plain constant */
  sym->has_loadaddr = 1;
  sym->loadaddr_section_idx = p->expr_loadaddr_section_idx;
  sym->loadaddr_addend = val;
  pstrcpy(sym->loadaddr_name, sizeof(sym->loadaddr_name), p->expr_loadaddr_name);
  sym->section_offset = val;
  return 0;
}

/* The right side of `sym = expr` / PROVIDE(sym = expr), the '=' consumed.
 * `os` is the output section '.' belongs to: the one being parsed, between
 * sections the one before, NULL when '.' is an absolute address. */
static int ld_parse_symbol_value(LDParser *p, int idx, LDOutputSection *os)
{
  LDSymbol *sym = &p->ld->symbols[idx];
  CString text;
  addr_t val;

  cstr_new(&text);
  p->rec = &text;
  p->assign_idx = idx;
  val = ld_parse_expr(p);
  p->assign_idx = -1;
  p->rec = NULL;

  tcc_free(sym->expr);
  sym->expr = NULL;
  sym->has_loadaddr = 0;
  sym->section_idx = -1;
  sym->value = val;
  /* An expression over symbols that layout places (`end = __end__`,
     `size = stop - start`, `size = . - start`) has no value yet: keep it for
     ld_script_eval_deferred.  One that reads the symbol's own previous value
     cannot be evaluated a second time. */
  if ((p->expr_reads_layout || (os && p->expr_uses_dot)) && !p->expr_reads_self)
  {
    cstr_ccat(&text, 0);
    sym->expr = tcc_strdup(text.data);
  }
  cstr_free(&text);
  if (ld_symbol_set_loadaddr(p, sym, val))
    return -1;
  /* `sym = ORIGIN(romfs)` inside a section reads no '.': an absolute value, as
     GNU ld and lld treat it, not an offset into the section */
  if (os && (p->expr_uses_dot || sym->has_loadaddr))
  {
    sym->section_idx = (int)(os - p->ld->output_sections);
    /* From the evaluated value, not the stale current_offset; an expression
       evaluated after layout wants the offset of '.' itself. */
    sym->section_offset = (sym->expr ? p->ld->location_counter : val) - os->start_lc;
    sym->patterns_before = os->nb_patterns;
    sym->dots_before = os->nb_dots;
  }
  sym->defined = 1;
  return 0;
}

/* `PROVIDE(sym = expr);` / PROVIDE_HIDDEN, the keyword being the current token. */
static int ld_parse_provide(LDParser *p, LDOutputSection *os)
{
  int hidden = !strcmp(p->tok_buf, "PROVIDE_HIDDEN");
  ld_next_token(p);
  ld_expect(p, '(');
  if (p->tok == LDTOK_NAME)
  {
    int idx = ld_script_find_or_create_symbol(p->ld, p->tok_buf);
    if (idx >= 0)
    {
      p->ld->symbols[idx].visibility = hidden ? LD_SYM_PROVIDE_HIDDEN : LD_SYM_PROVIDE;
      ld_next_token(p);
      if (p->tok == '=')
      {
        ld_next_token(p);
        if (ld_parse_symbol_value(p, idx, os))
          return -1;
      }
    }
  }
  ld_expect(p, ')');
  if (p->tok == ';')
    ld_next_token(p);
  return 0;
}

/* A parser over a kept expression, '.' being dot. */
static void ld_parser_on_text(LDParser *p, TCCState *s1, LDScript *ld, const char *text, addr_t dot)
{
  memset(p, 0, sizeof(*p));
  p->s1 = s1;
  p->ld = ld;
  p->fd = -1;
  p->str = text;
  p->cc = p->cc2 = -1;
  p->assign_idx = -1;
  ld->location_counter = dot;
  ld_next_token(p);
}

/* The right side of `. = expr`, the '=' consumed.  Returns its value while the script is parsed. */
static addr_t ld_parse_dot_value(LDParser *p, LDOutputSection *os, int outside)
{
  LDDotAssign *d;
  CString text;
  addr_t val;

  cstr_new(&text);
  p->rec = &text;
  val = ld_parse_expr(p);
  p->rec = NULL;
  if (os && (!outside || p->expr_uses_dot))
  {
    cstr_ccat(&text, 0);
    if (os->nb_dots == os->dots_capacity)
    {
      os->dots_capacity = os->dots_capacity ? os->dots_capacity * 2 : 4;
      os->dots = tcc_realloc(os->dots, os->dots_capacity * sizeof(*os->dots));
    }
    d = &os->dots[os->nb_dots++];
    memset(d, 0, sizeof(*d));
    d->expr = tcc_strdup(text.data);
    d->patterns_before = os->nb_patterns;
    d->outside = outside;
    d->reads_layout = p->expr_reads_layout;
    if (!outside)
      os->nb_dots_inside = os->nb_dots;
  }
  cstr_free(&text);
  return val;
}

/* `ASSERT(expr, "message")`, the keyword being the current token: keep it for ld_script_check_asserts. */
static int ld_parse_assert(LDParser *p, LDOutputSection *os, addr_t *val)
{
  TCCState *s1 = p->s1;
  LDScript *ld = p->ld;
  CString text, *outer = p->rec;
  LDAssert *a;

  p->rec = NULL;
  ld_next_token(p);
  ld_expect(p, '(');
  cstr_new(&text);
  p->rec = &text;
  *val = ld_parse_cond(p);
  p->rec = NULL;
  cstr_ccat(&text, 0);
  if (p->tok == ',')
    ld_next_token(p);
  if (p->tok != LDTOK_STRING)
  {
    cstr_free(&text);
    return tcc_error_noabort("linker script: expected a message string in ASSERT");
  }
  if (ld->nb_asserts == ld->asserts_capacity)
  {
    ld->asserts_capacity = ld->asserts_capacity ? ld->asserts_capacity * 2 : 4;
    ld->asserts = tcc_realloc(ld->asserts, ld->asserts_capacity * sizeof(*ld->asserts));
  }
  a = &ld->asserts[ld->nb_asserts++];
  memset(a, 0, sizeof(*a));
  a->expr = tcc_strdup(text.data);
  a->message = tcc_strdup(p->tok_buf);
  a->section_idx = os ? (int)(os - ld->output_sections) : -1;
  a->patterns_before = os ? os->nb_patterns : 0;
  a->dots_before = os ? os->nb_dots : 0;
  a->dot = ld->location_counter;
  ld_next_token(p);
  ld_expect(p, ')');
  /* the enclosing expression, evaluated again after layout, keeps only the value's text */
  if (outer)
  {
    cstr_cat(outer, "( ", 2);
    cstr_cat(outer, text.data, -1);
    cstr_cat(outer, ") ", 2);
  }
  p->rec = outer;
  cstr_free(&text);
  return 0;
}

static int ld_parse_assert_statement(LDParser *p, LDOutputSection *os)
{
  addr_t val;
  if (ld_parse_assert(p, os, &val))
    return -1;
  if (p->tok == ';')
    ld_next_token(p);
  return 0;
}

void ld_script_check_asserts(TCCState *s1, LDScript *ld)
{
  LDParser parser;
  int i;
  for (i = 0; i < ld->nb_asserts; i++)
  {
    LDAssert *a = &ld->asserts[i];
    addr_t dot = a->dot;
    if (a->section_idx >= 0)
      dot = ld_script_dot_at(s1, ld, a->section_idx, a->patterns_before, a->dots_before);
    ld_parser_on_text(&parser, s1, ld, a->expr, dot);
    parser.final = 1;
    if (!ld_parse_expr(&parser))
      tcc_error_noabort("linker script: %s", a->message);
  }
}

/* The end of what the first `patterns` input statements of os_idx placed, 0 if nothing.  data_offset, not
 * sh_size: layout pads sh_size to the alignment, and __init_array_end counted the pad as one more entry. */
static addr_t ld_inputs_end(TCCState *s1, int os_idx, int patterns)
{
  addr_t end = 0;
  int k;
  for (k = 1; patterns > 0 && k < s1->nb_sections; k++)
  {
    Section *in = s1->sections[k];
    int pat = -1;
    if (!in->sh_addr || !(in->sh_flags & SHF_ALLOC))
      continue;
    if (ld_find_output_section(s1->ld_script, in->name, &pat) == os_idx && pat >= 0 && pat < patterns &&
        in->sh_addr + in->data_offset > end)
      end = in->sh_addr + in->data_offset;
  }
  return end;
}

addr_t ld_script_dot_at(TCCState *s1, LDScript *ld, int os_idx, int patterns, int dots)
{
  LDOutputSection *os = &ld->output_sections[os_idx];
  LDParser parser;
  addr_t dot = os->start_vma, end;
  int i, j;

  for (i = 0; i < dots; i++)
  {
    LDDotAssign *d = &os->dots[i];
    if (!d->done)
    {
      addr_t val;
      end = ld_inputs_end(s1, os_idx, d->patterns_before);
      if (end > dot)
        dot = end;
      /* `. = start + 0x100`: the symbols set on the way here take their addresses first */
      for (j = 0; d->reads_layout && j < ld->nb_symbols; j++)
      {
        LDSymbol *sym = &ld->symbols[j];
        if (sym->section_idx == os_idx && sym->dots_before <= i && sym->patterns_before <= d->patterns_before)
          sym->value = ld_script_dot_at(s1, ld, os_idx, sym->patterns_before, sym->dots_before);
      }
      ld_parser_on_text(&parser, s1, ld, d->expr, dot);
      val = ld_parse_expr(&parser);
      /* inside a section a plain number counts from its start; '.' never moves backwards */
      if (!parser.expr_uses_dot && val < os->start_vma)
        val += os->start_vma;
      d->value = val > dot ? val : dot;
      d->done = 1;
    }
    dot = d->value;
  }
  end = ld_inputs_end(s1, os_idx, patterns);
  return end > dot ? end : dot;
}

/* Evaluate the assignments over symbols that layout placed, now that those
 * have their addresses.  One may name another assigned further down the
 * script, so repeat until nothing changes; a cycle ends with the bound. */
void ld_script_eval_deferred(TCCState *s1, LDScript *ld)
{
  LDParser parser;
  int i, round, changed = 1;

  for (i = 0; i < ld->nb_symbols; i++)
    ld->symbols[i].dot = ld->symbols[i].value;
  for (round = 0; changed && round < ld->nb_symbols; round++)
  {
    changed = 0;
    for (i = 0; i < ld->nb_symbols; i++)
    {
      LDSymbol *sym = &ld->symbols[i];
      addr_t val;
      if (!sym->expr)
        continue;
      ld_parser_on_text(&parser, s1, ld, sym->expr, sym->dot);
      val = ld_parse_expr(&parser);
      if (sym->has_loadaddr)
      {
        changed |= val != sym->loadaddr_addend;
        sym->loadaddr_addend = val;
      }
      else
      {
        changed |= val != sym->value;
        sym->value = val;
      }
    }
  }
}

/* ================= Command Parsers ================= */

static int ld_parse_memory_attributes(LDParser *p)
{
  int attrs = 0;
  int invert = 0;
  if (p->tok != '(')
    return 0;
  ld_next_token(p);
  while (p->tok != ')' && p->tok != LDTOK_EOF)
  {
    if (p->tok == '!')
    {
      invert = 1;
      ld_next_token(p);
      continue;
    }

    if (p->tok == LDTOK_NAME)
    {
      for (const char *s = p->tok_buf; *s; s++)
      {
        switch (*s)
        {
        case 'r':
        case 'R':
          attrs |= LD_MEM_READ;
          break;
        case 'w':
        case 'W':
          attrs |= LD_MEM_WRITE;
          break;
        case 'x':
        case 'X':
          attrs |= LD_MEM_EXEC;
          break;
        case 'a':
        case 'A':
          attrs |= LD_MEM_ALLOC;
          break;
        case '!':
          invert = 1;
          break;
        }
      }
    }
    ld_next_token(p);
  }
  ld_expect(p, ')');
  if (invert)
    attrs = (LD_MEM_READ | LD_MEM_WRITE | LD_MEM_EXEC | LD_MEM_ALLOC) & ~attrs;
  return attrs;
}

static int ld_parse_memory(LDParser *p)
{
  TCCState *s1 = p->s1;
  LDMemoryRegion *mr;
  ld_next_token(p); /* skip 'MEMORY' */
  if (ld_expect(p, '{'))
    return -1;

  while (p->tok != '}' && p->tok != LDTOK_EOF)
  {
    if (p->tok == LDTOK_NAME)
    {
      if (p->ld->nb_memory_regions >= LD_MAX_MEMORY_REGIONS)
      {
        return tcc_error_noabort("too many memory regions");
      }
      mr = &p->ld->memory_regions[p->ld->nb_memory_regions];
      pstrcpy(mr->name, sizeof(mr->name), p->tok_buf);
      ld_next_token(p);

      /* Parse attributes (rwx) */
      mr->attributes = ld_parse_memory_attributes(p);

      /* Expect ':' */
      ld_expect(p, ':');

      /* Parse ORIGIN */
      if (p->tok == LDTOK_NAME &&
          (!strcmp(p->tok_buf, "ORIGIN") || !strcmp(p->tok_buf, "org") || !strcmp(p->tok_buf, "o")))
      {
        ld_next_token(p);
        ld_expect(p, '=');
        mr->origin = ld_parse_expr(p);
      }

      /* Expect ',' */
      if (p->tok == ',')
        ld_next_token(p);

      /* Parse LENGTH */
      if (p->tok == LDTOK_NAME &&
          (!strcmp(p->tok_buf, "LENGTH") || !strcmp(p->tok_buf, "len") || !strcmp(p->tok_buf, "l")))
      {
        ld_next_token(p);
        ld_expect(p, '=');
        mr->length = ld_parse_expr(p);
      }

      mr->current = mr->origin;
      p->ld->nb_memory_regions++;
    }
    else
    {
      ld_next_token(p);
    }
  }

  return ld_expect(p, '}');
}

static int ld_parse_phdrs(LDParser *p)
{
  TCCState *s1 = p->s1;
  LDPhdr *ph;
  ld_next_token(p); /* skip 'PHDRS' */
  if (ld_expect(p, '{'))
    return -1;

  while (p->tok != '}' && p->tok != LDTOK_EOF)
  {
    if (p->tok == LDTOK_NAME)
    {
      if (p->ld->nb_phdrs >= LD_MAX_PHDRS)
      {
        return tcc_error_noabort("too many program headers");
      }
      ph = &p->ld->phdrs[p->ld->nb_phdrs];
      pstrcpy(ph->name, sizeof(ph->name), p->tok_buf);
      ld_next_token(p);

      /* Parse type (PT_LOAD, PT_NULL, etc) */
      if (p->tok == LDTOK_NAME)
      {
        if (!strcmp(p->tok_buf, "PT_LOAD"))
          ph->type = PT_LOAD;
        else if (!strcmp(p->tok_buf, "PT_NULL"))
          ph->type = PT_NULL;
        else if (!strcmp(p->tok_buf, "PT_DYNAMIC"))
          ph->type = PT_DYNAMIC;
        else if (!strcmp(p->tok_buf, "PT_INTERP"))
          ph->type = PT_INTERP;
        else if (!strcmp(p->tok_buf, "PT_NOTE"))
          ph->type = PT_NOTE;
        else if (!strcmp(p->tok_buf, "PT_PHDR"))
          ph->type = PT_PHDR;
        else if (!strcmp(p->tok_buf, "PT_TLS"))
          ph->type = PT_TLS;
        else if (!strcmp(p->tok_buf, "PT_GNU_EH_FRAME"))
          ph->type = PT_GNU_EH_FRAME;
        else if (!strcmp(p->tok_buf, "PT_GNU_STACK"))
          ph->type = PT_GNU_STACK;
        else if (!strcmp(p->tok_buf, "PT_GNU_RELRO"))
          ph->type = PT_GNU_RELRO;
        ld_next_token(p);
      }

      /* Skip FLAGS and other options */
      while (p->tok != ';' && p->tok != '}' && p->tok != LDTOK_EOF)
        ld_next_token(p);

      if (p->tok == ';')
        ld_next_token(p);

      p->ld->nb_phdrs++;
    }
    else
    {
      ld_next_token(p);
    }
  }

  return ld_expect(p, '}');
}

static int ld_parse_section_pattern(LDParser *p, LDOutputSection *os, int keep)
{
  LDSectionPattern *pat;

  /* Parse file pattern (e.g., * or *.o).  We intentionally do NOT allocate a
     pattern entry for it here: the file pattern is currently skipped, and
     pre-allocating left a permanent bogus entry (pattern=="") ahead of every
     real section glob, doubling nb_patterns. */
  if (p->tok == LDTOK_NAME || p->tok == '*')
  {
    /* Skip file pattern for now, just look for section pattern */
    ld_next_token(p);
  }

  /* Expect '(' for section pattern */
  if (p->tok == '(')
  {
    ld_next_token(p);
    /* Parse section patterns inside parentheses.  SORT*(...) wraps patterns
       whose matches are laid out by name (pico-sdk orders its init steps by
       .preinit_array.<priority>); EXCLUDE_FILE(files) names input files, not
       sections, and is skipped -- both used to become bogus patterns that
       also shifted the index of every pattern after them. */
    int sort_depth = 0;
    while ((p->tok != ')' || sort_depth > 0) && p->tok != LDTOK_EOF)
    {
      if (p->tok == LDTOK_NAME && !strncmp(p->tok_buf, "SORT", 4))
      {
        ld_next_token(p);
        if (p->tok == '(')
        {
          sort_depth++;
          ld_next_token(p);
        }
      }
      else if (p->tok == LDTOK_NAME && !strcmp(p->tok_buf, "EXCLUDE_FILE"))
      {
        ld_next_token(p);
        if (p->tok == '(')
        {
          while (p->tok != ')' && p->tok != LDTOK_EOF)
            ld_next_token(p);
          ld_next_token(p);
        }
      }
      else if (p->tok == ')')
      {
        sort_depth--;
        ld_next_token(p);
      }
      else if (p->tok == LDTOK_NAME || p->tok == '.' || p->tok == '*')
      {
        pat = ld_add_pattern(os, keep);
        if (pat) {
          pstrcpy(pat->pattern, sizeof(pat->pattern), p->tok_buf);
          pat->type = (strpbrk(pat->pattern, "*?") != NULL) ? LD_PAT_GLOB : LD_PAT_EXACT;
          pat->sort = sort_depth > 0;
          pat->prefix_len = (int)strcspn(pat->pattern, "*?");
        }
        ld_next_token(p);
      }
      else
      {
        ld_next_token(p);
      }
    }
    ld_expect(p, ')');
  }

  return 0;
}

/* `AT(lma)` between an output section header's ':' and its '{': the load
   address, given outright.  LOADADDR() has no value yet at this point. */
static int ld_parse_header_at(LDParser *p, LDOutputSection *os)
{
  TCCState *s1 = p->s1;
  if (p->tok != LDTOK_NAME || strcmp(p->tok_buf, "AT"))
    return 0;
  ld_next_token(p);
  if (p->tok != '(')
    return tcc_error_noabort("linker script: %s: expected '(' after AT", os->name);
  ld_next_token(p);
  os->load_address = ld_parse_expr(p);
  if (p->expr_has_loadaddr)
    return tcc_error_noabort("linker script: %s: LOADADDR() in AT() is not supported", os->name);
  os->has_load_address = 1;
  return ld_expect(p, ')');
}

static int ld_parse_output_section_contents(LDParser *p, LDOutputSection *os)
{
  /* Save the location counter at section entry to compute relative offsets */
  os->start_lc = p->ld->location_counter;

  while (p->tok != '}' && p->tok != LDTOK_EOF)
  {
    if (p->tok == '.')
    {
      /* Location counter assignment: . = expr */
      ld_next_token(p);
      if (p->tok == '=')
      {
        int is_leading = (os->current_offset == 0 && os->nb_patterns == 0);
        ld_next_token(p);
        if (is_leading && p->tok == LDTOK_NAME && !strcmp(p->tok_buf, "ALIGN"))
        {
          ld_next_token(p);
          if (p->tok == '(')
          {
            ld_next_token(p);
            addr_t al = ld_parse_expr(p);
            ld_expect(p, ')');
            if (al > os->align)
              os->align = al;
            p->ld->location_counter = (p->ld->location_counter + al - 1) & ~(al - 1);
            os->current_offset = p->ld->location_counter - os->start_lc;
            if (p->tok == ';')
              ld_next_token(p);
            continue;
          }
        }
        p->ld->location_counter = ld_parse_dot_value(p, os, 0);
        /* Track relative offset from section start */
        os->current_offset = p->ld->location_counter - os->start_lc;
        if (p->tok == ';')
          ld_next_token(p);
      }
    }
    else if (p->tok == LDTOK_NAME)
    {
      if (!strcmp(p->tok_buf, "KEEP"))
      {
        ld_next_token(p);
        ld_expect(p, '(');
        ld_parse_section_pattern(p, os, 1);
        ld_expect(p, ')');
      }
      else if (!strcmp(p->tok_buf, "PROVIDE") || !strcmp(p->tok_buf, "PROVIDE_HIDDEN"))
      {
        if (ld_parse_provide(p, os))
          return -1;
      }
      else if (!strcmp(p->tok_buf, "ASSERT"))
      {
        if (ld_parse_assert_statement(p, os))
          return -1;
      }
      else if (strchr(p->tok_buf, '*') || p->tok_buf[0] == '*')
      {
        /* Section pattern like *(.text*) */
        ld_parse_section_pattern(p, os, 0);
      }
      else
      {
        /* Could be symbol assignment: sym = expr */
        char name[128];
        pstrcpy(name, sizeof(name), p->tok_buf);
        ld_next_token(p);
        if (p->tok == '=')
        {
          int idx = ld_script_find_or_create_symbol(p->ld, name);
          if (idx >= 0)
          {
            ld_next_token(p);
            if (ld_parse_symbol_value(p, idx, os))
              return -1;
            if (p->tok == ';')
              ld_next_token(p);
          }
        }
        else
        {
          /* Regular section reference */
          /* Reparse as pattern */
        }
      }
    }
    else if (p->tok == '*')
    {
      ld_parse_section_pattern(p, os, 0);
    }
    else
    {
      ld_next_token(p);
    }
  }
  return 0;
}

static int ld_parse_output_section_def(LDParser *p, const char *name, int set_align_one)
{
  TCCState *s1 = p->s1;
  if (p->ld->nb_output_sections >= LD_MAX_OUTPUT_SECTIONS)
    return tcc_error_noabort("too many output sections");

  LDOutputSection *os = &p->ld->output_sections[p->ld->nb_output_sections];
  pstrcpy(os->name, sizeof(os->name), name);
  os->memory_region_idx = -1;
  os->load_memory_region_idx = -1;
  os->phdr_idx = -1;
  if (set_align_one)
    os->align = 1;
  os->current_offset = 0;
  p->ld->current_section_idx = p->ld->nb_output_sections;

  if (p->tok == LDTOK_NUM)
  {
    os->address = p->tok_num;
    os->has_address = 1;
    ld_next_token(p);
  }

  /* Section type flags: (NOLOAD) is kept -- its inputs get no file contents -- (COPY), (INFO), ... are skipped. */
  if (p->tok == '(')
  {
    ld_next_token(p);
    if (p->tok == LDTOK_NAME && !strcmp(p->tok_buf, "NOLOAD"))
      os->noload = 1;
    while (p->tok != ')' && p->tok != LDTOK_EOF)
      ld_next_token(p);
    if (p->tok == ')')
      ld_next_token(p);
  }

  if (p->tok == ':')
    ld_next_token(p);
  if (ld_parse_header_at(p, os))
    return -1;

  os->start_lc = p->ld->location_counter;

  if (p->tok == '{')
  {
    ld_next_token(p);
    ld_parse_output_section_contents(p, os);
    ld_expect(p, '}');
  }

  /* Suffix clauses (> region, AT > load region, :phdr) may appear in any order. */
  for (;;)
  {
    if (p->tok == '>')
    {
      ld_next_token(p);
      if (p->tok == LDTOK_NAME)
      {
        os->memory_region_idx = ld_script_find_memory_region(p->ld, p->tok_buf);
        ld_next_token(p);
      }
    }
    else if (p->tok == ':')
    {
      ld_next_token(p);
      if (p->tok == LDTOK_NAME)
      {
        for (int i = 0; i < p->ld->nb_phdrs; i++)
        {
          if (!strcmp(p->ld->phdrs[i].name, p->tok_buf))
          {
            os->phdr_idx = i;
            break;
          }
        }
        ld_next_token(p);
      }
    }
    else if (p->tok == LDTOK_NAME && !strcmp(p->tok_buf, "AT"))
    {
      ld_next_token(p);
      if (p->tok == '>')
      {
        ld_next_token(p);
        if (p->tok == LDTOK_NAME)
        {
          os->load_memory_region_idx = ld_script_find_memory_region(p->ld, p->tok_buf);
          ld_next_token(p);
        }
      }
    }
    else
    {
      break;
    }
  }

  p->dot_section = p->ld->nb_output_sections++;
  return 0;
}

/* The output section '.' counts from, between output sections. */
static LDOutputSection *ld_dot_section(LDParser *p)
{
  return p->dot_section >= 0 ? &p->ld->output_sections[p->dot_section] : NULL;
}

static int ld_parse_sections(LDParser *p)
{
  ld_next_token(p); /* skip 'SECTIONS' */
  if (ld_expect(p, '{'))
    return -1;

  while (p->tok != '}' && p->tok != LDTOK_EOF)
  {
    if (p->tok == '.')
    {
      /* Could be output section or location counter */
      ld_next_token(p);

      if (p->tok == '=')
      {
        /* Location counter assignment at top level */
        ld_next_token(p);
        p->ld->location_counter = ld_parse_dot_value(p, ld_dot_section(p), 1);
        if (!p->expr_uses_dot)
          p->dot_section = -1;
        if (p->tok == ';')
          ld_next_token(p);
        continue;
      }

      /* Output section definition starting with . */
      char sec_name[128];
      sec_name[0] = '.';
      pstrcpy(sec_name + 1, sizeof(sec_name) - 1, p->tok_buf);
      ld_next_token(p);
      if (ld_parse_output_section_def(p, sec_name, 1))
        return -1;
    }
    else if (p->tok == LDTOK_NAME && (!strcmp(p->tok_buf, "PROVIDE") || !strcmp(p->tok_buf, "PROVIDE_HIDDEN")))
    {
      if (ld_parse_provide(p, ld_dot_section(p)))
        return -1;
    }
    else if (p->tok == LDTOK_NAME && !strcmp(p->tok_buf, "ASSERT"))
    {
      if (ld_parse_assert_statement(p, ld_dot_section(p)))
        return -1;
    }
    else if (p->tok == LDTOK_NAME)
    {
      /* Could be symbol assignment or output section without leading dot */
      char name[128];
      pstrcpy(name, sizeof(name), p->tok_buf);
      ld_next_token(p);

      if (p->tok == '=')
      {
        /* Symbol assignment */
        int idx = ld_script_find_or_create_symbol(p->ld, name);
        if (idx >= 0)
        {
          ld_next_token(p);
          if (ld_parse_symbol_value(p, idx, ld_dot_section(p)))
            return -1;
          if (p->tok == ';')
            ld_next_token(p);
        }
      }
      else if (p->tok == ':' || p->tok == '{' || p->tok == LDTOK_NUM || p->tok == '(')
      {
        if (ld_parse_output_section_def(p, name, 0))
          return -1;
      }
    }
    else
    {
      ld_next_token(p);
    }
  }

  return ld_expect(p, '}');
}

static int ld_parse_entry(LDParser *p)
{
  TCCState *s1 = p->s1;
  ld_next_token(p); /* skip 'ENTRY' */
  if (ld_expect(p, '('))
    return -1;
  if (p->tok == LDTOK_NAME)
  {
    size_t len = strlen(p->tok_buf);
    if (len >= sizeof(p->ld->entry_point))
      return tcc_error_noabort("ENTRY name too long");
    memcpy(p->ld->entry_point, p->tok_buf, len + 1);
    p->ld->has_entry = 1;
    ld_next_token(p);
  }
  return ld_expect(p, ')');
}

/* ================= Public API ================= */

void ld_script_init(LDScript *ld)
{
  memset(ld, 0, sizeof(*ld));
  ld->current_section_idx = -1;
  ld->current_memory_region_idx = -1;
}

/* Free all dynamically allocated memory in the linker script */
void ld_script_cleanup(LDScript *ld)
{
  if (!ld)
    return;
  
  /* Free dynamically allocated patterns for each output section */
  for (int i = 0; i < ld->nb_output_sections; i++) {
    LDOutputSection *os = &ld->output_sections[i];
    ld_free_patterns(os);
    for (int d = 0; d < os->nb_dots; d++)
      tcc_free(os->dots[d].expr);
    tcc_free(os->dots);
    os->dots = NULL;
    os->nb_dots = os->dots_capacity = 0;
  }
  for (int i = 0; i < ld->nb_asserts; i++)
  {
    tcc_free(ld->asserts[i].expr);
    tcc_free(ld->asserts[i].message);
  }
  tcc_free(ld->asserts);
  ld->asserts = NULL;
  ld->nb_asserts = ld->asserts_capacity = 0;
  for (int i = 0; i < ld->nb_symbols; i++)
  {
    tcc_free(ld->symbols[i].expr);
    ld->symbols[i].expr = NULL;
  }
}

int ld_script_parse(TCCState *s1, LDScript *ld, int fd)
{
  LDParser parser;
  int ret = 0;

  memset(&parser, 0, sizeof(parser));
  parser.s1 = s1;
  parser.ld = ld;
  parser.fd = fd;
  parser.str = NULL;
  parser.cc = -1;
  parser.cc2 = -1;
  parser.assign_idx = -1;
  parser.dot_section = -1;

  ld_next_token(&parser);

  while (parser.tok != LDTOK_EOF && ret == 0)
  {
    if (parser.tok == LDTOK_NAME)
    {
      if (!strcmp(parser.tok_buf, "MEMORY"))
      {
        ret = ld_parse_memory(&parser);
      }
      else if (!strcmp(parser.tok_buf, "PHDRS"))
      {
        ret = ld_parse_phdrs(&parser);
      }
      else if (!strcmp(parser.tok_buf, "SECTIONS"))
      {
        ret = ld_parse_sections(&parser);
      }
      else if (!strcmp(parser.tok_buf, "ENTRY"))
      {
        ret = ld_parse_entry(&parser);
      }
      else if (!strcmp(parser.tok_buf, "OUTPUT_FORMAT") || !strcmp(parser.tok_buf, "OUTPUT_ARCH") ||
               !strcmp(parser.tok_buf, "TARGET") || !strcmp(parser.tok_buf, "SEARCH_DIR") ||
               !strcmp(parser.tok_buf, "INPUT") || !strcmp(parser.tok_buf, "GROUP") ||
               !strcmp(parser.tok_buf, "OUTPUT") || !strcmp(parser.tok_buf, "INCLUDE"))
      {
        /* Skip these commands for now */
        ld_next_token(&parser);
        if (parser.tok == '(')
        {
          int depth = 1;
          ld_next_token(&parser);
          while (depth > 0 && parser.tok != LDTOK_EOF)
          {
            if (parser.tok == '(')
              depth++;
            else if (parser.tok == ')')
              depth--;
            ld_next_token(&parser);
          }
        }
      }
      else if (!strcmp(parser.tok_buf, "PROVIDE") || !strcmp(parser.tok_buf, "PROVIDE_HIDDEN"))
      {
        ret = ld_parse_provide(&parser, NULL);
      }
      else if (!strcmp(parser.tok_buf, "ASSERT"))
      {
        ret = ld_parse_assert_statement(&parser, NULL);
      }
      else
      {
        /* Unknown command - might be top-level symbol assignment */
        char name[128];
        pstrcpy(name, sizeof(name), parser.tok_buf);
        ld_next_token(&parser);
        if (parser.tok == '=')
        {
          int idx = ld_script_find_or_create_symbol(ld, name);
          if (idx >= 0)
          {
            ld_next_token(&parser);
            if (ld_parse_symbol_value(&parser, idx, NULL))
            {
              ret = -1;
              break;
            }
            if (parser.tok == ';')
              ld_next_token(&parser);
          }
        }
      }
    }
    else
    {
      ld_next_token(&parser);
    }
  }

  return ret;
}

int ld_script_parse_string(TCCState *s1, LDScript *ld, const char *script)
{
  LDParser parser;
  int ret = 0;

  memset(&parser, 0, sizeof(parser));
  parser.s1 = s1;
  parser.ld = ld;
  parser.fd = -1;
  parser.str = script;
  parser.str_pos = 0;
  parser.cc = -1;
  parser.cc2 = -1;
  parser.assign_idx = -1;
  parser.dot_section = -1;

  ld_next_token(&parser);

  while (parser.tok != LDTOK_EOF && ret == 0)
  {
    if (parser.tok == LDTOK_NAME)
    {
      if (!strcmp(parser.tok_buf, "MEMORY"))
      {
        ret = ld_parse_memory(&parser);
      }
      else if (!strcmp(parser.tok_buf, "PHDRS"))
      {
        ret = ld_parse_phdrs(&parser);
      }
      else if (!strcmp(parser.tok_buf, "SECTIONS"))
      {
        ret = ld_parse_sections(&parser);
      }
      else if (!strcmp(parser.tok_buf, "ENTRY"))
      {
        ret = ld_parse_entry(&parser);
      }
      else
      {
        ld_next_token(&parser);
      }
    }
    else
    {
      ld_next_token(&parser);
    }
  }

  return ret;
}

int ld_script_find_memory_region(LDScript *ld, const char *name)
{
  for (int i = 0; i < ld->nb_memory_regions; i++)
  {
    if (!strcmp(ld->memory_regions[i].name, name))
      return i;
  }
  return -1;
}

int ld_script_find_output_section(LDScript *ld, const char *name)
{
  for (int i = 0; i < ld->nb_output_sections; i++)
  {
    if (!strcmp(ld->output_sections[i].name, name))
      return i;
  }
  return -1;
}

int ld_script_find_or_create_symbol(LDScript *ld, const char *name)
{
  int i, idx;
  /* First, try to find existing symbol */
  for (i = 0; i < ld->nb_symbols; i++)
  {
    if (!strcmp(ld->symbols[i].name, name))
      return i;
  }
  /* Create new symbol */
  if (ld->nb_symbols >= LD_MAX_SYMBOLS)
    return -1;
  idx = ld->nb_symbols++;
  pstrcpy(ld->symbols[idx].name, sizeof(ld->symbols[idx].name), name);
  ld->symbols[idx].value = 0;
  ld->symbols[idx].defined = 0;
  ld->symbols[idx].visibility = LD_SYM_GLOBAL;
  ld->symbols[idx].section_idx = -1;
  ld->symbols[idx].has_loadaddr = 0;
  ld->symbols[idx].loadaddr_section_idx = -1;
  ld->symbols[idx].loadaddr_addend = 0;
  return idx;
}

/* ld_section_matches_pattern for a parsed pattern: names not starting with
 * the pattern's literal head are rejected without the glob walk (the linker
 * asks for every input section against every pattern of the script). */
static int ld_pattern_matches(const char *name, const LDSectionPattern *pat)
{
  int k;
  for (k = 0; k < pat->prefix_len; k++)
    if (name[k] != pat->pattern[k])
      return 0;
  return ld_section_matches_pattern(name, pat->pattern);
}

int ld_find_output_section(LDScript *ld, const char *name, int *pat_idx)
{
  int i, j;
  if (pat_idx)
    *pat_idx = -1;
  if (!ld)
    return -1;
  for (i = 0; i < ld->nb_output_sections; i++)
  {
    LDOutputSection *os = &ld->output_sections[i];
    /* Patterns first - they define the ordering within the output section */
    for (j = 0; j < os->nb_patterns; j++)
    {
      if (ld_pattern_matches(name, &os->patterns[j]))
      {
        if (pat_idx)
          *pat_idx = j;
        return i;
      }
    }
    /* Exact name match - comes after all patterns */
    if (!strcmp(name, os->name))
    {
      if (pat_idx)
        *pat_idx = os->nb_patterns; /* after all patterns */
      return i;
    }
  }
  return -1;
}

/* Check if a section should be kept (not garbage collected) based on linker
 * script KEEP directives */
int ld_section_should_keep(LDScript *ld, const char *section_name)
{
  if (!ld)
    return 0;
  for (int i = 0; i < ld->nb_output_sections; i++)
  {
    LDOutputSection *os = &ld->output_sections[i];
    for (int j = 0; j < os->nb_patterns; j++)
    {
      LDSectionPattern *pat = &os->patterns[j];
      if (pat->keep && ld_pattern_matches(section_name, pat))
      {
        return 1;
      }
    }
  }
  return 0;
}

/* Simple glob matching */
int ld_section_matches_pattern(const char *section_name, const char *pattern)
{
  const char *s = section_name;
  const char *p = pattern;

  while (*p && *s)
  {
    if (*p == '*')
    {
      p++;
      if (*p == '\0')
        return 1; /* trailing * matches everything */
      /* Match as many characters as possible */
      while (*s)
      {
        if (ld_section_matches_pattern(s, p))
          return 1;
        s++;
      }
      return 0;
    }
    else if (*p == '?')
    {
      p++;
      s++;
    }
    else if (*p == *s)
    {
      p++;
      s++;
    }
    else
    {
      return 0;
    }
  }

  /* Skip trailing wildcards in pattern */
  while (*p == '*')
    p++;

  return (*p == '\0' && *s == '\0');
}

void ld_script_dump(LDScript *ld)
{
  printf("=== Linker Script Dump ===\n");

  if (ld->has_entry)
    printf("ENTRY(%s)\n", ld->entry_point);

  printf("\nMEMORY {\n");
  for (int i = 0; i < ld->nb_memory_regions; i++)
  {
    LDMemoryRegion *mr = &ld->memory_regions[i];
    printf("  %s (%c%c%c) : ORIGIN = 0x%lx, LENGTH = 0x%lx\n", mr->name, (mr->attributes & LD_MEM_READ) ? 'r' : '-',
           (mr->attributes & LD_MEM_WRITE) ? 'w' : '-', (mr->attributes & LD_MEM_EXEC) ? 'x' : '-',
           (unsigned long)mr->origin, (unsigned long)mr->length);
  }
  printf("}\n");

  printf("\nPHDRS {\n");
  for (int i = 0; i < ld->nb_phdrs; i++)
  {
    LDPhdr *ph = &ld->phdrs[i];
    printf("  %s PT_type=%d\n", ph->name, ph->type);
  }
  printf("}\n");

  printf("\nSECTIONS {\n");
  for (int i = 0; i < ld->nb_output_sections; i++)
  {
    LDOutputSection *os = &ld->output_sections[i];
    printf("  %s", os->name);
    if (os->has_address)
      printf(" 0x%lx", (unsigned long)os->address);
    printf(" : {\n");
    for (int j = 0; j < os->nb_patterns; j++)
    {
      printf("    %s%s%s\n", os->patterns[j].keep ? "KEEP(" : "", os->patterns[j].pattern,
             os->patterns[j].keep ? ")" : "");
    }
    printf("  }");
    if (os->memory_region_idx >= 0)
      printf(" > %s", ld->memory_regions[os->memory_region_idx].name);
    if (os->load_memory_region_idx >= 0)
      printf(" AT > %s", ld->memory_regions[os->load_memory_region_idx].name);
    if (os->phdr_idx >= 0)
      printf(" :%s", ld->phdrs[os->phdr_idx].name);
    printf("\n");
  }
  printf("}\n");

  printf("\nSymbols:\n");
  for (int i = 0; i < ld->nb_symbols; i++)
  {
    LDSymbol *sym = &ld->symbols[i];
    printf("  %s = 0x%lx (%s)\n", sym->name, (unsigned long)sym->value, sym->defined ? "defined" : "undefined");
  }

  printf("=== End Dump ===\n");
}

/* Add standard linker symbols */
int ld_script_add_standard_symbols(TCCState *s1, LDScript *ld)
{
  /* These symbols will be resolved during layout_sections */
  static const char *standard_syms[] = {"__bss_start__",
                                        "__bss_start",
                                        "__bss_end__",
                                        "_bss_end__",
                                        "__data_start__",
                                        "_edata",
                                        "__data_end__",
                                        "__end__",
                                        "_end",
                                        "end",
                                        "__text_start__",
                                        "_stext",
                                        "__text_end__",
                                        "_etext",
                                        "__heap_start__",
                                        "__heap_end__",
                                        "__stack_start__",
                                        "__stack_end__",
                                        "__rodata_start__",
                                        "__rodata_end__",
                                        NULL};

  for (int i = 0; standard_syms[i]; i++)
  {
    int idx = ld_script_find_or_create_symbol(ld, standard_syms[i]);
    if (idx >= 0 && !ld->symbols[idx].defined)
      ld->symbols[idx].visibility = LD_SYM_PROVIDE;
  }

  return 0;
}
