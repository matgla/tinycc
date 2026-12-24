/* docs/bugs: digraphs, lone CR, u/U/u8 literals, UCN identifiers, spaces in
   predefined macros, _Pragma in a replacement list and in a saved body. */
%:include <stdio.h>
typedef __CHAR16_TYPE__ char16_t; /* no <uchar.h>: newlib may be built without it */
typedef __CHAR32_TYPE__ char32_t;

#define STR(x) #x
#define XSTR(x) STR(x)

/* digraphs */
%:define DG_X 1
%:define DG_CAT(a, b) a %:%: b
%:define DG_STR(x) %:x
int dg_a<:2:> = <%5, 6%>;
int DG_CAT(dg_, xy) = 9;
static void digraphs(void) <%
  printf("%d %d %d [%s] [%s]\n", dg_a<:0:> + DG_X, dg_xy, (int)sizeof(dg_a), DG_STR(<: :> <% %> %: %:%:),
         STR(<: :> <% %> %: %:%:));
%>

/* a CR no LF follows ends the line (the next lines hold raw CRs) */
#define CR_A 1 // c#define CR_B 2static void lone_cr(void)
{
  int x = 1;
  const int at = __LINE__;
  // note  x = 5;
#if 0
  xy "ab"
#endif
  printf("%d %d\n", x + CR_A + CR_B, __LINE__ - at);
}

/* encoding prefixes */
#define u8 zz
static const char16_t s16[] = u"ab\u00e9\U0001F600" "cd";
static const char32_t s32[] = U"ab\U0001F600";
static const char32_t *p32 = U"xy";
static const char16_t *p16 = u"xy" u"z";
static void prefixes(void)
{
  char16_t l16[] = u"\u00e9\u20ac";
  char l8[] = u8"\u00e9";
  printf("%d %d %d %d %d\n", (int)sizeof(u"ab"), (int)sizeof(U"ab"), (int)sizeof(u8"ab"), (int)sizeof(s16),
         (int)sizeof(s32));
  printf("%x %x %x %x %x %x\n", s16[2], s16[3], s16[4], s16[5], (unsigned)s32[2], (unsigned)p32[1]);
  printf("%x %x %x %d %d %d\n", p16[2], l16[0], l16[1], (int)sizeof(l16), (int)sizeof(l8), (unsigned char)l8[1]);
  printf("%d %d %d %d %d\n", u'a', (int)U'a', u8'a', (int)sizeof(u'a'), U'\xffffffff' > 0);
  printf("%d %d\n", _Generic(u'a', unsigned short: 1, default: 0), _Generic(U'a', unsigned int: 1, default: 0));
  printf("%s %s %s\n", STR(u"q"), STR(U'z'), STR(u8"w"));
}
#undef u8

/* universal character names in identifiers */
#define M\u00e9(x) ((x) + 1)
static void ucn(void)
{
  int \u00e9 = 41;
  int a\u00E9b = 1, \U000003B1 = 2;
  printf("%d %d %d\n", é + aéb, Mé(α), \u00e9 + \
\u00e9);
}

/* predefined macro bodies keep their spaces */
#define __INT8_TYPE__ signed char
static void predefined(void)
{
  printf("[%s] [%s]\n", XSTR(__INT8_TYPE__), XSTR(__UINT8_TYPE__));
}

/* push_macro / pop_macro inside a replacement list act in order */
#define PM_X 1
#pragma push_macro("PM_X")
#undef PM_X
#define PM_X 2
#define PM_M _Pragma("pop_macro(\"PM_X\")") PM_X
#define PM_Y 3
#define PM_PUSH_Y _Pragma("push_macro(\"PM_Y\")")
#define PM_WRAP(a) a
static void pragma_operator(void)
{
  int m = PM_M;
  int a = PM_X;
  PM_PUSH_Y
#undef PM_Y
#define PM_Y 4
  int b = PM_Y;
  int c = PM_WRAP(_Pragma("pop_macro(\"PM_Y\")") PM_Y);
  printf("%d %d %d %d %d\n", m, a, b, c, PM_Y);
}

/* _Pragma pack in a saved body */
struct Pre { int a; signed char b; };
int bump(int x)
{
  _Pragma("pack(push, 1)")
  return x + 2;
}
#pragma pack(pop)
struct Post { int a; signed char b; };

int main(void)
{
  digraphs();
  lone_cr();
  prefixes();
  ucn();
  predefined();
  pragma_operator();
  printf("%d %d %d\n", (int)sizeof(struct Pre), (int)sizeof(struct Post), bump(3));
  return 0;
}
