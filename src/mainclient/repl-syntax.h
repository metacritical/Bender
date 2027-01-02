/* Render just the visible slice. Tokenize from the start of the editable
 * line so scrolling into a string cannot turn its contents into code.
 * No escape bytes enter the source, cursor offsets or history.
 * AI-authored by OpenAI GPT-6.3 Astra. */
#include <string.h>

static BENDER_THREAD_LOCAL int syntax_enabled;

static int syntax_terminal(void) {
    const char *term = getenv("TERM");
    if (getenv("NO_COLOR") || !bender_truthy(bender_dyn("err-color"))) return 0;
    if (term && (!*term || !strcmp(term, "dumb") || !strcmp(term, "emacs") ||
                 !strcmp(term, "cons25"))) return 0;
#ifdef _WIN32
    DWORD mode;
    return GetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), &mode) &&
           (mode & ENABLE_VIRTUAL_TERMINAL_PROCESSING);
#else
    return term != NULL;
#endif
}

static const char *syntax_atom(const char *s, int n) {
    static const char *forms[] = {"def", "def-", "defn", "defn-", "defmacro", "fn",
        "var", "set", "do", "if", "cond", "case", "when", "unless", "let", "while",
        "for", "each", "loop", "try", "import", "match", "quote", "break", NULL};
    double number;
    if (*s == ':') return "\x1b[36m";
    if ((n == 3 && !memcmp(s, "nil", 3)) || (n == 4 && !memcmp(s, "true", 4)) ||
        (n == 5 && !memcmp(s, "false", 5))) return "\x1b[33m";
    if (strchr("0123456789+-.", *s) &&
            !bender_scan_number((const uint8_t *)s, n, &number)) return "\x1b[33m";
    for (int j = 0; forms[j]; j++)
        if ((int)strlen(forms[j]) == n && !memcmp(s, forms[j], n)) return "\x1b[35m";
    return NULL;
}

static void syntax_render(BenderBuffer *out, const char *s, int len, int from, int count) {
    const char *separators = " \t,()[]{}#;\"`'~|";
    const int end = from + count;
    for (int i = 0; i < end;) {
        int start = i;
        const char *style = NULL;
        char c = s[i++];
        if (c == '#' && i < len && strchr("@_?", s[i])) {
            /* Reader prefixes consume at most three bytes. The following
             * expression still needs its own syntax and clipping. */
            if (s[i++] == '?' && i < len && s[i] == '@') i++;
            style = "\x1b[34m";
        } else if (c == '#' || c == ';') {
            style = "\x1b[90m";
            i = len;
        } else if (c == '"') {
            style = "\x1b[32m";
            while (i < len) {
                char ch = s[i++];
                if (ch == '"') break;
                if (ch == '\\' && i < len) i++;
            }
        } else if (c == '`') {
            style = "\x1b[32m";
            while (i < len && s[i] == '`') i++;
            int width = i - start;
            while (i < len) {
                if (s[i++] != '`') continue;
                int run = i - 1;
                while (i < len && s[i] == '`') i++;
                if (i - run == width) break;
            }
        } else if (c == '@' || strchr("()[]{}'~,|", c)) {
            style = "\x1b[34m";
        } else if (!strchr(separators, c)) {
            while (i < len && !strchr(separators, s[i])) i++;
            style = syntax_atom(s + start, i - start);
        }
        if (i <= from) continue;
        if (start < from) start = from;
        if (style) bender_buffer_push_cstring(out, style);
        bender_buffer_push_bytes(out, (const uint8_t *)s + start, (i < end ? i : end) - start);
        if (style) bender_buffer_push_cstring(out, "\x1b[0m");
    }
}
