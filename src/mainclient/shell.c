/*
* Copyright (c) 2026 Calvin Rose
*
* Permission is hereby granted, free of charge, to any person obtaining a copy
* of this software and associated documentation files (the "Software"), to
* deal in the Software without restriction, including without limitation the
* rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
* sell copies of the Software, and to permit persons to whom the Software is
* furnished to do so, subject to the following conditions:
*
* The above copyright notice and this permission notice shall be included in
* all copies or substantial portions of the Software.
*
* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
* IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
* FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
* AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
* LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
* FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
* IN THE SOFTWARE.
*/

#if !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200112L
#endif
#if defined(__APPLE__) && !defined(_DARWIN_C_SOURCE)
#define _DARWIN_C_SOURCE
#endif

#include <bender.h>
#include <bender-auto-jit.h>
#include <errno.h>
#include <assert.h>

#ifdef _WIN32
#include <windows.h>
#include <shlwapi.h>
#ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
#endif
#ifndef ENABLE_VIRTUAL_TERMINAL_INPUT
#define ENABLE_VIRTUAL_TERMINAL_INPUT 0x0200
#endif
#endif

void bender_line_init();
void bender_line_deinit();

void bender_line_get(const char *p, BenderBuffer *buffer);
Bender bender_line_getter(int32_t argc, Bender *argv);

static BENDER_THREAD_LOCAL int gbl_cancel_current_repl_form = 0;

/*
 * Line Editing
 */

static BENDER_THREAD_LOCAL BenderTable *gbl_complete_env;

/* Common */
Bender bender_line_getter(int32_t argc, Bender *argv) {
    bender_arity(argc, 0, 3);
    const char *str = (argc >= 1) ? (const char *) bender_getstring(argv, 0) : "";
    BenderBuffer *buf = (argc >= 2) ? bender_getbuffer(argv, 1) : bender_buffer(10);
    gbl_complete_env = (argc >= 3) ? bender_gettable(argv, 2) : NULL;
    bender_line_get(str, buf);
    gbl_complete_env = NULL;

    Bender result;
    if (gbl_cancel_current_repl_form) {
        gbl_cancel_current_repl_form = 0;

        /* Signal that the user bailed out of the current form */
        result = bender_ckeywordv("cancel");
    } else {
        result = bender_wrap_buffer(buf);
    }
    return result;
}

static void simpleline(BenderBuffer *buffer) {
    FILE *in = bender_dynfile("in", stdin);
    buffer->count = 0;
    int c;
    for (;;) {
        c = fgetc(in);
#ifndef BENDER_PLAN9
        if (c < 0 && !feof(in) && errno == EINTR) {
            continue;
        }
#endif
        if (feof(in) || c < 0) {
            break;
        }
        bender_buffer_push_u8(buffer, (uint8_t) c);
        if (c == '\n') break;
    }
}

/* State */

#ifndef BENDER_SIMPLE_GETLINE
/* static state */
#define BENDER_LINE_MAX 1024
#define BENDER_MATCH_MAX 256
#define BENDER_HISTORY_MAX 100
static BENDER_THREAD_LOCAL int gbl_israwmode = 0;
static BENDER_THREAD_LOCAL const char *gbl_prompt = "> ";
static BENDER_THREAD_LOCAL int gbl_plen = 2;
static BENDER_THREAD_LOCAL char gbl_buf[BENDER_LINE_MAX];
static BENDER_THREAD_LOCAL int gbl_len = 0;
static BENDER_THREAD_LOCAL int gbl_pos = 0;
static BENDER_THREAD_LOCAL int gbl_cols = 80;
static BENDER_THREAD_LOCAL char *gbl_history[BENDER_HISTORY_MAX];
static BENDER_THREAD_LOCAL int gbl_history_count = 0;
static BENDER_THREAD_LOCAL int gbl_historyi = 0;
static BENDER_THREAD_LOCAL BenderByteView gbl_matches[BENDER_MATCH_MAX];
static BENDER_THREAD_LOCAL int gbl_match_count = 0;
static BENDER_THREAD_LOCAL int gbl_lines_below = 0;
static BENDER_THREAD_LOCAL int gbl_history_loaded = 0;
static BENDER_THREAD_LOCAL char *gbl_history_file = NULL;
#endif

/* Fallback */
#if defined(BENDER_SIMPLE_GETLINE)

void bender_line_init() {
    ;
}

void bender_line_deinit() {
    ;
}

void bender_line_get(const char *p, BenderBuffer *buffer) {
    FILE *out = bender_dynfile("err", stderr);
    fputs(p, out);
    fflush(out);
    simpleline(buffer);
}

/* Rich implementation */
#else

/* Windows */
#ifdef _WIN32

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <io.h>

static void setup_console_output(void) {
    /* Enable color console on windows 10 console and utf8 output and other processing */
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD dwMode = 0;
    GetConsoleMode(hOut, &dwMode);
    dwMode |= ENABLE_VIRTUAL_TERMINAL_PROCESSING;
    dwMode |= ENABLE_PROCESSED_OUTPUT;
    SetConsoleMode(hOut, dwMode);
    if (IsValidCodePage(65001)) {
        SetConsoleOutputCP(65001);
    }
}

/* Ansi terminal raw mode */
static int rawmode(void) {
    if (gbl_israwmode) return 0;
    HANDLE hOut = GetStdHandle(STD_INPUT_HANDLE);
    DWORD dwMode = 0;
    GetConsoleMode(hOut, &dwMode);
    dwMode &= ~ENABLE_LINE_INPUT;
    dwMode &= ~ENABLE_INSERT_MODE;
    dwMode &= ~ENABLE_ECHO_INPUT;
    dwMode |= ENABLE_VIRTUAL_TERMINAL_INPUT;
    dwMode &= ~ENABLE_PROCESSED_INPUT;
    if (!SetConsoleMode(hOut, dwMode)) return 1;
    gbl_israwmode = 1;
    return 0;
}

/* Disable raw mode */
static void norawmode(void) {
    if (!gbl_israwmode) return;
    HANDLE hOut = GetStdHandle(STD_INPUT_HANDLE);
    DWORD dwMode = 0;
    GetConsoleMode(hOut, &dwMode);
    dwMode |= ENABLE_LINE_INPUT;
    dwMode |= ENABLE_INSERT_MODE;
    dwMode |= ENABLE_ECHO_INPUT;
    dwMode &= ~ENABLE_VIRTUAL_TERMINAL_INPUT;
    dwMode |= ENABLE_PROCESSED_INPUT;
    SetConsoleMode(hOut, dwMode);
    gbl_israwmode = 0;
}

static long write_console(const char *bytes, size_t n) {
    DWORD nwritten = 0;
    BOOL result = WriteConsole(GetStdHandle(STD_OUTPUT_HANDLE), bytes, (DWORD) n, &nwritten, NULL);
    if (!result) return -1; /* error */
    return (long)nwritten;
}

static long read_console(char *into, size_t n) {
    DWORD numread;
    BOOL result = ReadConsole(GetStdHandle(STD_INPUT_HANDLE), into, (DWORD) n, &numread, NULL);
    if (!result) return -1; /* error */
    return (long)numread;
}

static int check_simpleline(BenderBuffer *buffer) {
    if (!_isatty(_fileno(stdin)) || !_isatty(_fileno(stdout)) || !_isatty(_fileno(stderr)) || rawmode()) {
        simpleline(buffer);
        return 1;
    }
    return 0;
}

/* Posix */
#else

/*
https://github.com/antirez/linenoise/blob/master/linenoise.c
*/

#include <termios.h>
#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <string.h>
#include <signal.h>

static BENDER_THREAD_LOCAL struct termios gbl_termios_start;

/* Unsupported terminal list from linenoise */
static const char *badterms[] = {
    "cons25",
    "dumb",
    "emacs",
    NULL
};

/* Ansi terminal raw mode */
static int rawmode(void) {
    struct termios t;
    if (!isatty(STDIN_FILENO)) goto fatal;
    if (tcgetattr(STDIN_FILENO, &gbl_termios_start) == -1) goto fatal;
    t = gbl_termios_start;
    t.c_iflag &= ~(BRKINT | ICRNL | INPCK | ISTRIP | IXON);
    t.c_cflag |= (CS8);
    t.c_lflag &= ~(ECHO | ICANON | IEXTEN | ISIG);
    t.c_cc[VMIN] = 1;
    t.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSADRAIN, &t) < 0) goto fatal;
    gbl_israwmode = 1;
    return 0;
fatal:
    errno = ENOTTY;
    return -1;
}

/* Disable raw mode */
static void norawmode(void) {
    if (gbl_israwmode && tcsetattr(STDIN_FILENO, TCSADRAIN, &gbl_termios_start) != -1)
        gbl_israwmode = 0;
}

static int checktermsupport() {
    const char *t = getenv("TERM");
    int i;
    if (!t) return 1;
    for (i = 0; badterms[i]; i++)
        if (!strcmp(t, badterms[i])) return 0;
    return 1;
}

static long write_console(char *bytes, size_t n) {
    return write(STDOUT_FILENO, bytes, n);
}

static long read_console(char *into, size_t n) {
    return read(STDIN_FILENO, into, n);
}

static int check_simpleline(BenderBuffer *buffer) {
    if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO) || !isatty(STDERR_FILENO) || !checktermsupport()) {
        simpleline(buffer);
        return 1;
    }
    if (rawmode()) {
        simpleline(buffer);
        return 1;
    }
    return 0;
}

#endif

static char *sdup(const char *s) {
    size_t len = strlen(s) + 1;
    char *mem = bender_malloc(len);
    if (!mem) {
        return NULL;
    }
    return memcpy(mem, s, len);
}

#ifndef _WIN32
static int curpos(void) {
    char buf[32];
    int cols, rows;
    unsigned int i = 0;
#ifndef BENDER_PLAN9
    if (write_console("\x1b[6n", 4) != 4) return -1;
#endif
    while (i < sizeof(buf) - 1) {
        if (read_console(buf + i, 1) != 1) break;
        if (buf[i] == 'R') break;
        i++;
    }
    buf[i] = '\0';
    if (buf[0] != 27 || buf[1] != '[') return -1;
    if (sscanf(buf + 2, "%d;%d", &rows, &cols) != 2) return -1;
    return cols;
}
#endif

static int getcols(void) {
#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO csbi;
    GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &csbi);
    return (int)(csbi.srWindow.Right - csbi.srWindow.Left + 1);
#else
    struct winsize ws;
    if (ioctl(1, TIOCGWINSZ, &ws) == -1 || ws.ws_col == 0) {
        int start, cols;
        start = curpos();
        if (start == -1) goto failed;
        if (write_console("\x1b[999C", 6) != 6) goto failed;
        cols = curpos();
        if (cols == -1) goto failed;
        if (cols > start) {
            char seq[32];
            snprintf(seq, 32, "\x1b[%dD", cols - start);
            if (write_console(seq, strlen(seq)) == -1) {
                exit(1);
            }
        }
        return cols;
    } else {
        return ws.ws_col;
    }
failed:
    return 80;
#endif
}

static void clear(void) {
    if (write_console("\x1b[H\x1b[2J", 7) <= 0) {
        exit(1);
    }
}

static int getplen(void) {
    int _plen = gbl_plen;
    /* Ensure at least 16 characters of data entry; */
    while (_plen && (_plen + 16 > gbl_cols)) {
        _plen--;
    }
    return _plen;
}

#include "repl-syntax.h"
static void refresh(void) {
    char seq[64];
    BenderBuffer b;

    /* If prompt is too long, truncate */
    int _plen = getplen();

    /* Keep cursor position on screen */
    char *_buf = gbl_buf;
    int _len = gbl_len;
    int _pos = gbl_pos;

    while ((_plen + _pos) >= gbl_cols) {
        _buf++;
        _len--;
        _pos--;
    }

    while ((_plen + _len) > gbl_cols) {
        _len--;
    }


    bender_buffer_init(&b, 0);
    /* Cursor to left edge, gbl_prompt and buffer */
    bender_buffer_push_u8(&b, '\r');
    bender_buffer_push_bytes(&b, (const uint8_t *) gbl_prompt, _plen);
    if (_len > 0) {
        if (syntax_enabled) syntax_render(&b, gbl_buf, gbl_len, (int)(_buf - gbl_buf), _len);
        else bender_buffer_push_bytes(&b, (uint8_t *) _buf, _len);
    }
    /* Erase to right */
    bender_buffer_push_cstring(&b, "\x1b[0K\r");
    /* Move cursor to original position. */
    if (_pos + _plen) {
        snprintf(seq, 64, "\x1b[%dC", (int)(_pos + _plen));
        bender_buffer_push_cstring(&b, seq);
    }
    if (write_console((char *) b.data, b.count) == -1) {
        exit(1);
    }
    bender_buffer_deinit(&b);
}

static void clearlines(void) {
    for (int i = 0; i < gbl_lines_below; i++) {
        fprintf(stderr, "\x1b[1B\x1b[999D\x1b[K");
    }
    if (gbl_lines_below) {
        fprintf(stderr, "\x1b[%dA\x1b[999D", gbl_lines_below);
        fflush(stderr);
        gbl_lines_below = 0;
    }
}

static int insert(char c, int draw) {
    if (gbl_len < BENDER_LINE_MAX - 1) {
        if (gbl_len == gbl_pos) {
            gbl_buf[gbl_pos++] = c;
            gbl_buf[++gbl_len] = '\0';
            if (draw) {
                int _plen = getplen();
                if (!syntax_enabled && _plen + gbl_len < gbl_cols) {
                    /* Avoid a full update of the line in the
                     * trivial case. */
                    if (write_console(&c, 1) == -1) return -1;
                } else {
                    refresh();
                }
            }
        } else {
            memmove(gbl_buf + gbl_pos + 1, gbl_buf + gbl_pos, gbl_len - gbl_pos);
            gbl_buf[gbl_pos++] = c;
            gbl_buf[++gbl_len] = '\0';
            if (draw) refresh();
        }
    }
    return 0;
}

static void calc_history_file(void) {
    char *hist = getenv("BENDER_HISTFILE");
    if (hist != NULL) {
        gbl_history_file = sdup(hist);
    } else {
        gbl_history_file = NULL;
    }
}

static void loadhistory(void) {
    if (gbl_history_loaded) return;
    calc_history_file();
    gbl_history_loaded = 1;
    if (NULL == gbl_history_file) return;
    FILE *history_file = fopen(gbl_history_file, "rb");
    if (NULL == history_file) return;
    BenderParser p;
    bender_parser_init(&p);
    int c = 0;
    while ((c = fgetc(history_file))) {
        if (c == EOF) {
            bender_parser_eof(&p);
        } else {
            bender_parser_consume(&p, c);
        }

        while (bender_parser_has_more(&p) && gbl_history_count < BENDER_HISTORY_MAX) {
            if (bender_parser_status(&p) == BENDER_PARSE_ERROR) {
                bender_eprintf("bad history file: %s\n", bender_parser_error(&p));
                goto parsing_done;
            }
            Bender x = bender_parser_produce(&p);
            const char *cstr = (const char *) bender_to_string(x);
            if (cstr[0]) { /* Drop empty strings */
                gbl_history[gbl_history_count++] = sdup(cstr);
            }
        }

        if (c == EOF) break;
    }
parsing_done:
    bender_parser_deinit(&p);
    gbl_historyi = 0;
    fclose(history_file);
}

static void savehistory(void) {
    if (gbl_history_count < 1 || (gbl_history_file == NULL)) return;
    FILE *history_file = fopen(gbl_history_file, "wb");
    for (int i = 0; i < gbl_history_count; i++) {
        if (gbl_history[i][0]) { /* Drop empty strings */
            bender_dynprintf(NULL, history_file, "%j\n", bender_cstringv(gbl_history[i]));
        }
    }
    fclose(history_file);
}

static void historymove(int delta) {
    if (gbl_history_count > 1) {
        bender_free(gbl_history[gbl_historyi]);
        gbl_history[gbl_historyi] = sdup(gbl_buf);

        gbl_historyi += delta;
        if (gbl_historyi < 0) {
            gbl_historyi = 0;
        } else if (gbl_historyi >= gbl_history_count) {
            gbl_historyi = gbl_history_count - 1;
        }
        gbl_len = (int) strlen(gbl_history[gbl_historyi]);
        /* If history element is longer the BENDER_LINE_MAX - 1, truncate */
        if (gbl_len > BENDER_LINE_MAX - 1) {
            gbl_len = BENDER_LINE_MAX - 1;
        }
        gbl_pos = gbl_len;
        strncpy(gbl_buf, gbl_history[gbl_historyi], BENDER_LINE_MAX - 1);
        gbl_buf[gbl_len] = '\0';

        refresh();
    }
}

static void addhistory(void) {
    int i, len;
    char *newline = sdup(gbl_buf);
    if (!newline) return;
    len = gbl_history_count;
    if (len < BENDER_HISTORY_MAX) {
        gbl_history[gbl_history_count++] = newline;
        len++;
    } else {
        bender_free(gbl_history[BENDER_HISTORY_MAX - 1]);
    }
    for (i = len - 1; i > 0; i--) {
        gbl_history[i] = gbl_history[i - 1];
    }
    gbl_history[0] = newline;
}

static void replacehistory(void) {
    /* History count is always > 0 here */
    if (gbl_len == 0 || (gbl_history_count > 1 && !strcmp(gbl_buf, gbl_history[1]))) {
        /* Delete history */
        bender_free(gbl_history[0]);
        for (int i = 1; i < gbl_history_count; i++) {
            gbl_history[i - 1] = gbl_history[i];
        }
        gbl_history_count--;
    } else {
        char *newline = sdup(gbl_buf);
        if (!newline) return;
        bender_free(gbl_history[0]);
        gbl_history[0] = newline;
    }
}

static void kleft(void) {
    if (gbl_pos > 0) {
        gbl_pos--;
        refresh();
    }
}

static void kleftw(void) {
    while (gbl_pos > 0 && isspace(gbl_buf[gbl_pos - 1])) {
        gbl_pos--;
    }
    while (gbl_pos > 0 && !isspace(gbl_buf[gbl_pos - 1])) {
        gbl_pos--;
    }
    refresh();
}

static void kright(void) {
    if (gbl_pos != gbl_len) {
        gbl_pos++;
        refresh();
    }
}

static void krightw(void) {
    while (gbl_pos != gbl_len && isspace(gbl_buf[gbl_pos])) {
        gbl_pos++;
    }
    while (gbl_pos != gbl_len && !isspace(gbl_buf[gbl_pos])) {
        gbl_pos++;
    }
    refresh();
}

static void kbackspace(int draw) {
    if (gbl_pos > 0) {
        memmove(gbl_buf + gbl_pos - 1, gbl_buf + gbl_pos, gbl_len - gbl_pos);
        gbl_pos--;
        gbl_buf[--gbl_len] = '\0';
        if (draw) refresh();
    }
}

static void kdelete(int draw) {
    if (gbl_pos != gbl_len) {
        memmove(gbl_buf + gbl_pos, gbl_buf + gbl_pos + 1, gbl_len - gbl_pos);
        gbl_buf[--gbl_len] = '\0';
        if (draw) refresh();
    }
}

static void kbackspacew(void) {
    while (gbl_pos && isspace(gbl_buf[gbl_pos - 1])) {
        kbackspace(0);
    }
    while (gbl_pos && !isspace(gbl_buf[gbl_pos - 1])) {
        kbackspace(0);
    }
    refresh();
}

static void kdeletew(void) {
    while (gbl_pos < gbl_len && isspace(gbl_buf[gbl_pos])) {
        kdelete(0);
    }
    while (gbl_pos < gbl_len && !isspace(gbl_buf[gbl_pos])) {
        kdelete(0);
    }
    refresh();
}

/* See tools/symchargen.c */
static int is_symbol_char_gen(uint8_t c) {
    if (c & 0x80) return 1;
    if (c >= 'a' && c <= 'z') return 1;
    if (c >= 'A' && c <= 'Z') return 1;
    if (c >= '0' && c <= '9') return 1;
    return (c == '!' ||
            c == '$' ||
            c == '%' ||
            c == '&' ||
            c == '*' ||
            c == '+' ||
            c == '-' ||
            c == '.' ||
            c == '/' ||
            c == ':' ||
            c == '<' ||
            c == '?' ||
            c == '=' ||
            c == '>' ||
            c == '@' ||
            c == '^' ||
            c == '_');
}

static BenderByteView get_symprefix(void) {
    /* Calculate current partial symbol. Maybe we could actually hook up the Bender
     * parser here...*/
    int i;
    BenderByteView ret;
    ret.len = 0;
    for (i = gbl_pos - 1; i >= 0; i--) {
        uint8_t c = (uint8_t) gbl_buf[i];
        if (!is_symbol_char_gen(c)) break;
        ret.len++;
    }
    /* Will be const for duration of match checking */
    ret.bytes = (const uint8_t *)(gbl_buf + i + 1);
    return ret;
}

static int compare_bytes(BenderByteView a, BenderByteView b) {
    int32_t minlen = a.len < b.len ? a.len : b.len;
    int result = strncmp((const char *) a.bytes, (const char *) b.bytes, minlen);
    if (result) return result;
    return a.len < b.len ? -1 : a.len > b.len ? 1 : 0;
}

static void check_match(BenderByteView src, const uint8_t *testsym, int32_t testlen) {
    BenderByteView test;
    test.bytes = testsym;
    test.len = testlen;
    if (src.len > test.len || strncmp((const char *) src.bytes, (const char *) test.bytes, src.len)) return;
    BenderByteView mm = test;
    for (int i = 0; i < gbl_match_count; i++) {
        if (compare_bytes(mm, gbl_matches[i]) < 0) {
            BenderByteView temp = mm;
            mm = gbl_matches[i];
            gbl_matches[i] = temp;
        }
    }
    if (gbl_match_count == BENDER_MATCH_MAX) return;
    gbl_matches[gbl_match_count++] = mm;
}

static void check_cmatch(BenderByteView src, const char *cstr) {
    check_match(src, (const uint8_t *) cstr, (int32_t) strlen(cstr));
}

static BenderByteView longest_common_prefix(void) {
    BenderByteView bv;
    if (gbl_match_count == 0) {
        bv.len = 0;
        bv.bytes = NULL;
    } else {
        bv = gbl_matches[0];
        for (int i = 0; i < gbl_match_count; i++) {
            BenderByteView other = gbl_matches[i];
            int32_t minlen = other.len < bv.len ? other.len : bv.len;
            for (bv.len = 0; bv.len < minlen; bv.len++) {
                if (bv.bytes[bv.len] != other.bytes[bv.len]) {
                    break;
                }
            }
        }
    }
    return bv;
}

static void check_specials(BenderByteView src) {
    check_cmatch(src, "break");
    check_cmatch(src, "def");
    check_cmatch(src, "do");
    check_cmatch(src, "fn");
    check_cmatch(src, "if");
    check_cmatch(src, "quasiquote");
    check_cmatch(src, "quote");
    check_cmatch(src, "set");
    check_cmatch(src, "splice");
    check_cmatch(src, "unquote");
    check_cmatch(src, "var");
    check_cmatch(src, "while");
    check_cmatch(src, "upscope");
}

static void resolve_format(BenderTable *entry) {
    int is_macro = bender_truthy(bender_table_get(entry, bender_ckeywordv("macro")));
    Bender refv = bender_table_get(entry, bender_ckeywordv("ref"));
    int is_ref = bender_checktype(refv, BENDER_ARRAY);
    Bender value = bender_wrap_nil();
    if (is_ref) {
        BenderArray *a = bender_unwrap_array(refv);
        if (a->count) value = a->data[0];
    } else {
        value = bender_table_get(entry, bender_ckeywordv("value"));
    }
    if (is_macro) {
        fprintf(stderr, "    macro\n");
        gbl_lines_below++;
    } else if (is_ref) {
        bender_eprintf("    var (%t)\n", value);
        gbl_lines_below++;
    } else {
        bender_eprintf("    %t\n", value);
        gbl_lines_below++;
    }
    Bender sm = bender_table_get(entry, bender_ckeywordv("source-map"));
    Bender path = bender_get(sm, bender_wrap_integer(0));
    Bender line = bender_get(sm, bender_wrap_integer(1));
    Bender col = bender_get(sm, bender_wrap_integer(2));
    if (bender_checktype(path, BENDER_STRING) && bender_truthy(line) && bender_truthy(col)) {
        bender_eprintf("    %S on line %v, column %v\n", bender_unwrap_string(path), line, col);
        gbl_lines_below++;
    }
}

static void doc_format(BenderString doc, int32_t width) {
    int32_t maxcol = width - 8;
    uint8_t wordbuf[256] = {0};
    int32_t wordp = 0;
    int32_t current = 0;
    if (maxcol > 200) maxcol = 200;
    fprintf(stderr, "    ");
    for (int32_t i = 0; i < bender_string_length(doc); i++) {
        uint8_t b = doc[i];
        switch (b) {
            default: {
                if (maxcol <= current + wordp + 1) {
                    if (!current) {
                        fwrite(wordbuf, wordp, 1, stderr);
                        wordp = 0;
                    }
                    fprintf(stderr, "\n    ");
                    gbl_lines_below++;
                    current = 0;
                }
                wordbuf[wordp++] = b;
                break;
            }
            case '\t': {
                if (maxcol <= current + wordp + 2) {
                    if (!current) {
                        fwrite(wordbuf, wordp, 1, stderr);
                        wordp = 0;
                    }
                    fprintf(stderr, "\n    ");
                    gbl_lines_below++;
                    current = 0;
                }
                wordbuf[wordp++] = ' ';
                wordbuf[wordp++] = ' ';
                break;
            }
            case '\n':
            case ' ': {
                if (wordp) {
                    int32_t oldcur = current;
                    int spacer = maxcol > current + wordp + 1;
                    if (spacer) current++;
                    else current = 0;
                    current += wordp;
                    if (oldcur) fprintf(stderr, spacer ? " " : "\n    ");
                    if (oldcur && !spacer) gbl_lines_below++;
                    fwrite(wordbuf, wordp, 1, stderr);
                    wordp = 0;
                }
                if (b == '\n') {
                    fprintf(stderr, "\n    ");
                    gbl_lines_below++;
                    current = 0;
                }
            }
        }
    }
    if (wordp) {
        int32_t oldcur = current;
        int spacer = maxcol > current + wordp + 1;
        if (spacer) current++;
        else current = 0;
        current += wordp + 1;
        if (oldcur) fprintf(stderr, spacer ? " " : "\n    ");
        if (oldcur && !spacer) gbl_lines_below++;
        fwrite(wordbuf, wordp, 1, stderr);
        wordp = 0;
    }
}

static void find_matches(BenderByteView prefix) {
    BenderTable *env = gbl_complete_env;
    gbl_match_count = 0;
    while (NULL != env) {
        BenderKV *kvend = env->data + env->capacity;
        for (BenderKV *kv = env->data; kv < kvend; kv++) {
            if (!bender_checktype(kv->key, BENDER_SYMBOL)) continue;
            const uint8_t *sym = bender_unwrap_symbol(kv->key);
            check_match(prefix, sym, bender_string_length(sym));
        }
        env = env->proto;
    }
}

static void kshowdoc(void) {
    if (!gbl_complete_env) return;
    while (is_symbol_char_gen(gbl_buf[gbl_pos])) gbl_pos++;
    BenderByteView prefix = get_symprefix();
    Bender symbol = bender_symbolv(prefix.bytes, prefix.len);
    Bender entry = bender_table_get(gbl_complete_env, symbol);
    if (!bender_checktype(entry, BENDER_TABLE)) return;
    Bender doc = bender_table_get(bender_unwrap_table(entry), bender_ckeywordv("doc"));
    if (!bender_checktype(doc, BENDER_STRING)) return;
    BenderString docs = bender_unwrap_string(doc);
    int num_cols = getcols();
    clearlines();
    fprintf(stderr, "\n\n\n");
    gbl_lines_below += 3;
    resolve_format(bender_unwrap_table(entry));
    fprintf(stderr, "\n");
    gbl_lines_below += 1;
    doc_format(docs, num_cols);
    fprintf(stderr, "\n\n");
    gbl_lines_below += 2;
    /* Go up to original line (zsh-like autocompletion) */
    fprintf(stderr, "\x1B[%dA", gbl_lines_below);
    fflush(stderr);
}

static void kshowcomp(void) {
    BenderTable *env = gbl_complete_env;
    if (env == NULL) {
        insert(' ', 0);
        insert(' ', 0);
        return;
    }

    /* Advance while on symbol char */
    while (is_symbol_char_gen(gbl_buf[gbl_pos]))
        gbl_pos++;

    BenderByteView prefix = get_symprefix();
    if (prefix.len == 0) return;

    find_matches(prefix);

    check_specials(prefix);

    BenderByteView lcp = longest_common_prefix();
    for (int i = prefix.len; i < lcp.len; i++) {
        insert(lcp.bytes[i], 0);
    }

    if (!gbl_lines_below && prefix.len != lcp.len) return;

    int32_t maxlen = 0;
    for (int i = 0; i < gbl_match_count; i++)
        if (gbl_matches[i].len > maxlen)
            maxlen = gbl_matches[i].len;

    int num_cols = getcols();
    clearlines();
    if (gbl_match_count >= 2) {

        /* Second pass, print */
        int col_width = maxlen + 4;
        int cols = num_cols / col_width;
        if (cols == 0) cols = 1;
        int current_col = 0;
        for (int i = 0; i < gbl_match_count; i++) {
            if (current_col == 0) {
                putc('\n', stderr);
                gbl_lines_below++;
            }
            BenderByteView s = gbl_matches[i];
            fprintf(stderr, "%s", (const char *) s.bytes);
            for (int j = s.len; j < col_width; j++) {
                putc(' ', stderr);
            }
            current_col = (current_col + 1) % cols;
        }

        /* Go up to original line (zsh-like autocompletion) */
        fprintf(stderr, "\x1B[%dA", gbl_lines_below);

        fflush(stderr);
    }
}

static int line() {
    gbl_cols = getcols();
    gbl_plen = 0;
    gbl_len = 0;
    gbl_pos = 0;
    while (gbl_prompt[gbl_plen]) gbl_plen++;
    int _plen = getplen();
    gbl_buf[0] = '\0';

    addhistory();

    if (write_console((char *) gbl_prompt, _plen) == -1) return -1;
    for (;;) {
        char c;
        char seq[5];

        int rc;
        do {
            rc = read_console(&c, 1);
        } while (rc < 0 && errno == EINTR);
        if (rc <= 0) return -1;

        switch (c) {
            default:
                if ((unsigned char) c < 0x20) break;
                if (insert(c, 1)) return -1;
                break;
            case 1:     /* ctrl-a */
                gbl_pos = 0;
                refresh();
                break;
            case 2:     /* ctrl-b */
                kleft();
                break;
            case 3:     /* ctrl-c */
                clearlines();
                norawmode();
                savehistory();
#ifdef _WIN32
                ExitProcess(1);
#else
                kill(getpid(), SIGINT);
#endif
            /* fallthrough */
            case 17:    /* ctrl-q */
                gbl_cancel_current_repl_form = 1;
                clearlines();
                return -1;
            case 4:     /* ctrl-d, eof */
                if (gbl_len == 0) {   /* quit on empty line */
                    clearlines();
                    return -1;
                }
                kdelete(1);
                break;
            case 5:     /* ctrl-e */
                gbl_pos = gbl_len;
                refresh();
                break;
            case 6:     /* ctrl-f */
                kright();
                break;
            case 7: /* ctrl-g */
                kshowdoc();
                refresh();
                break;
            case 127:   /* backspace */
            case 8:     /* ctrl-h */
                kbackspace(1);
                break;
            case 9:     /* tab */
                kshowcomp();
                refresh();
                break;
            case 11: /* ctrl-k */
                gbl_buf[gbl_pos] = '\0';
                gbl_len = gbl_pos;
                refresh();
                break;
            case 12:    /* ctrl-l */
                clear();
                refresh();
                break;
            case 13:    /* enter */
                clearlines();
                return 0;
            case 14: /* ctrl-n */
                historymove(-1);
                break;
            case 16: /* ctrl-p */
                historymove(1);
                break;
            case 21: { /* ctrl-u */
                memmove(gbl_buf, gbl_buf + gbl_pos, gbl_len - gbl_pos);
                gbl_len -= gbl_pos;
                gbl_buf[gbl_len] = '\0';
                gbl_pos = 0;
                refresh();
                break;
            }
            case 23: /* ctrl-w */
                kbackspacew();
                break;
#ifndef _WIN32
            case 26: /* ctrl-z */
                clearlines();
                norawmode();
                kill(getpid(), SIGSTOP);
                rawmode();
                refresh();
                break;
#endif
            case 27:    /* escape sequence */
                /* Read the next two bytes representing the escape sequence.
                 * Use two calls to handle slow terminals returning the two
                 * chars at different times. */
                if (read_console(seq, 1) == -1) break;
                /* Esc[ = Control Sequence Introducer (CSI) */
                if (seq[0] == '[') {
                    if (read_console(seq + 1, 1) == -1) break;
                    if (seq[1] >= '0' && seq[1] <= '9') {
                        /* Extended escape, read additional byte. */
                        if (read_console(seq + 2, 1) == -1) break;
                        if (seq[2] == '~') {
                            switch (seq[1]) {
                                case '1': /* Home */
                                    gbl_pos = 0;
                                    refresh();
                                    break;
                                case '3': /* delete */
                                    kdelete(1);
                                    break;
                                case '4': /* End */
                                    gbl_pos = gbl_len;
                                    refresh();
                                    break;
                                default:
                                    break;
                            }
                        } else if (seq[2] == ';') {
                            if (read_console(seq + 3, 2) == -1) break;
                            if (seq[3] == '5') {
                                switch (seq[4]) {
                                    case 'C': /* ctrl-right */
                                        krightw();
                                        break;
                                    case 'D': /* ctrl-left */
                                        kleftw();
                                        break;
                                    default:
                                        break;
                                }
                            }
                        }
                    } else if (seq[0] == 'O') {
                        if (read_console(seq + 1, 1) == -1) break;
                        switch (seq[1]) {
                            default:
                                break;
                            case 'H': /* Home (some keyboards) */
                                gbl_pos = 0;
                                refresh();
                                break;
                            case 'F': /* End (some keyboards) */
                                gbl_pos = gbl_len;
                                refresh();
                                break;
                        }
                    } else {
                        switch (seq[1]) {
                            /* Single escape sequences */
                            default:
                                break;
                            case 'A': /* Up */
                                historymove(1);
                                break;
                            case 'B': /* Down */
                                historymove(-1);
                                break;
                            case 'C': /* Right */
                                kright();
                                break;
                            case 'D': /* Left */
                                kleft();
                                break;
                            case 'H': /* Home */
                                gbl_pos = 0;
                                refresh();
                                break;
                            case 'F': /* End */
                                gbl_pos = gbl_len;
                                refresh();
                                break;
                        }
                    }
                } else {
                    /* Check alt-(shift) bindings */
                    switch (seq[0]) {
                        default:
                            break;
                        case 'd': /* Alt-d */
                            kdeletew();
                            break;
                        case 'b': /* Alt-b */
                            kleftw();
                            break;
                        case 'f': /* Alt-f */
                            krightw();
                            break;
                        case ',': /* Alt-, */
                            historymove(BENDER_HISTORY_MAX);
                            break;
                        case '.': /* Alt-. */
                            historymove(-BENDER_HISTORY_MAX);
                            break;
                        case 127: /* Alt-backspace */
                            kbackspacew();
                            break;
                    }
                }
                break;
        }
    }
    return 0;
}

void bender_line_init() {
    ;
}

void bender_line_deinit() {
    norawmode();
    for (int i = 0; i < gbl_history_count; i++)
        bender_free(gbl_history[i]);
    gbl_historyi = 0;
    if (gbl_history_file) {
        bender_free(gbl_history_file);
        gbl_history_file = NULL;
    }
}

void bender_line_get(const char *p, BenderBuffer *buffer) {
    gbl_prompt = p;
    buffer->count = 0;
    gbl_historyi = 0;
    loadhistory();
    if (check_simpleline(buffer)) return;
    syntax_enabled = gbl_complete_env && syntax_terminal();
    FILE *out = bender_dynfile("err", stderr);
    if (line()) {
        norawmode();
        fputc('\n', out);
        return;
    }
    fflush(stdin);
    norawmode();
    fputc('\n', out);
    bender_buffer_ensure(buffer, gbl_len + 1, 2);
    memcpy(buffer->data, gbl_buf, gbl_len);
    buffer->data[gbl_len] = '\n';
    buffer->count = gbl_len + 1;
    replacehistory();
}

static void clear_at_exit(void) {
    if (!gbl_israwmode) {
        clearlines();
        norawmode();
    }
}

#endif

/*
 * Entry
 */

int main(int argc, char **argv) {
    int i, status;
    BenderArray *args;
    BenderTable *env;

#ifdef BENDER_PLAN9
    setfcr(0);
#endif

#ifdef _WIN32
    setup_console_output();
#endif

#if !defined(BENDER_SIMPLE_GETLINE)
    atexit(clear_at_exit);
#endif

#if defined(BENDER_PRF)
    uint8_t hash_key[BENDER_HASH_KEY_SIZE + 1] = {0};
#ifdef BENDER_REDUCED_OS
    char *envvar = NULL;
#else
    char *envvar = getenv("BENDER_HASHSEED");
#endif
    if (NULL != envvar) {
        strncpy((char *) hash_key, envvar, sizeof(hash_key) - 1);
        hash_key[BENDER_HASH_KEY_SIZE] = '\0'; /* in case copy didn't get null byte */
    } else if (bender_cryptorand(hash_key, BENDER_HASH_KEY_SIZE) != 0) {
        fputs("unable to initialize bender PRF hash function.\n", stderr);
        return 1;
    }
    bender_init_hash_key(hash_key);
#endif

    /* Set up VM */
    if (argc > 1 && !strcmp(argv[1], "--no-jit")) bender_execmem_forbid();
    bender_init();
    if (argc > 1 && !strcmp(argv[1], "--no-jit")) {
        bender_sandbox(BENDER_SANDBOX_FFI_JIT);
        if (argc > 2 && !strcmp(argv[2], "--aot")) {
            argv[1] = argv[2]; argv[2] = "--no-jit";
        } else {
            memmove(argv + 1, argv + 2, (size_t)(argc - 1) * sizeof(*argv));
            --argc;
        }
    } else {
        bender_auto_jit_start();
    }

    /* Replace original getline with new line getter */
    BenderTable *replacements = bender_table(0);
    bender_table_put(replacements, bender_csymbolv("getline"), bender_wrap_cfunction(bender_line_getter));
    bender_line_init();

    /* Get core env */
    env = bender_core_env(replacements);

    /* Create args tuple */
    args = bender_array(argc);
    for (i = 1; i < argc; i++)
        bender_array_push(args, bender_cstringv(argv[i]));

    /* Save current executable path to (dyn :executable) */
    bender_table_put(env, bender_ckeywordv("executable"), bender_cstringv(argv[0]));

    /* Run startup script */
    Bender mainfun;
    bender_resolve(env, bender_csymbol("cli-main"), &mainfun);
    Bender mainargs[1] = { bender_wrap_array(args) };
    BenderFiber *fiber = bender_fiber(bender_unwrap_function(mainfun), 64, 1, mainargs);
    bender_gcroot(bender_wrap_fiber(fiber));
    fiber->env = env;

    /* Run the fiber in an event loop */
    status = bender_loop_fiber(fiber);

#ifdef BENDER_EV
    /* Natural script end: with lanes default-on, worker threads hold
     * event-loop references and a live worker pins the process exit by
     * design (stragglers keep their program alive). A script that ends
     * without an explicit proc/lanes-stop must still terminate: the
     * program's last form is its program's end. Stop lanes only on
     * normal completion -- an error/exit propagates as before. */
    if (BENDER_STATUS_DEAD == status) {
        extern BENDER_API void bender_proc_lanes_stop_all(void);
        bender_proc_lanes_stop_all();
    }
#endif

    /* Deinitialize vm */

#if !defined(BENDER_SIMPLE_GETLINE)
    savehistory();
#endif
    /* main returns into exit() right after this. */
    bender_deinit_for_exit();
    bender_line_deinit();

    return status;
}
