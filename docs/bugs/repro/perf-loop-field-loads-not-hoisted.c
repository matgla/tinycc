typedef struct { const char *line; int len; } C;
int f(const C *c, int i) { while (i < c->len && c->line[i] != ' ') i++; return i; }
static _Bool start(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_'; }
static _Bool digit(char c) { return c >= '0' && c <= '9'; }
static _Bool ident(char c) { return start(c) || digit(c); }
int word_end(const C *ctx, int i) { while (i < ctx->len && ident(ctx->line[i])) ++i; return i; }
