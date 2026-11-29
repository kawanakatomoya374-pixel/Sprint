/* vt: a terminal emulator (VT100 / xterm subset) for the Terminal window: it eats the bytes a program writes to its pseudo terminal and keeps a grid of
 * character cells (colours, attributes), the cursor, a scrolling region, an alternate screen and a scrollback. The Sprint side asks for rows to draw.
 *
 *   vt.new(cols, rows, scrollback_lines) -> id          vt.free(id)          vt.resize(id, cols, rows)
 *   vt.feed(id, bytes_or_string) -> bytes               what the terminal answers back to the program (cursor position report, device attributes ...)
 *   vt.row(id, row, back) -> [[text, col, cells, fg, bg, flags], ...]   the runs of one row of the view (back = lines scrolled back); colours are 0xRRGGBB
 *                                                        or -1 for "the default"; flags: 1 bold 2 faint 4 italic 8 underline 32 inverse 128 strike
 *   vt.cursor(id) -> [col, row, visible]      vt.modes(id) -> [application cursor keys, bracketed paste, alternate screen, mouse mode, sgr mouse]
 *   vt.title(id)    vt.size(id) -> [cols, rows]    vt.scrollback(id) -> lines kept    vt.dump(id) -> the screen as text (for tests)
 */
#include "lib_int.h"

#define VT_MAX 16
#define VT_DEFAULT 0xFF000000u

enum { FL_BOLD = 1, FL_FAINT = 2, FL_ITALIC = 4, FL_UL = 8, FL_BLINK = 16, FL_INV = 32, FL_HIDDEN = 64, FL_STRIKE = 128 };

typedef struct {
    uint32_t cp, fg, bg;
    uint16_t fl;
    uint8_t w; /* 1: a normal cell, 2: the head of a wide character, 0: the second half of one */
} Cell;

typedef struct {
    Cell *cells;
    int w;
} SbLine;

typedef struct {
    int used;
    int cols, rows;
    Cell *main_grid, *alt_grid, *grid;
    int alt_on;
    SbLine *sb;
    int sb_cap, sb_len, sb_head;
    int cx, cy, wrap_pending;
    uint32_t fg, bg;
    uint16_t fl;
    int top, bot;
    int saved_cx, saved_cy, saved_wrap;
    uint32_t saved_fg, saved_bg;
    uint16_t saved_fl;
    uint8_t *tabs;
    int m_autowrap, m_origin, m_insert, m_cursor, m_appcur, m_bracketed, m_mouse, m_sgrmouse;
    int st;
    int params[16];
    int np;
    int have_param;
    int priv;
    int inter;
    char osc[200];
    int osc_len;
    uint32_t u;
    int ulen;
    char title[128];
    int g0_lines;
    unsigned char reply[256];
    int rlen;
} VT;

static VT g_vt[VT_MAX];

enum { ST_GROUND, ST_ESC, ST_CSI, ST_OSC, ST_STRING, ST_ESC_INTER, ST_OSC_ESC, ST_STRING_ESC };

/* ---- colours ---- */
static uint32_t palette_color(int n) {
    static const uint32_t base[16] = {0x000000, 0xcd0000, 0x00cd00, 0xcdcd00, 0x0000ee, 0xcd00cd, 0x00cdcd, 0xe5e5e5,
                                      0x7f7f7f, 0xff0000, 0x00ff00, 0xffff00, 0x5c5cff, 0xff00ff, 0x00ffff, 0xffffff};
    if (n < 16) return base[n];
    if (n < 232) {
        const int k = n - 16;
        const int r = k / 36, g = (k / 6) % 6, b = k % 6;
        const uint32_t lv[6] = {0, 95, 135, 175, 215, 255};
        return (lv[r] << 16) | (lv[g] << 8) | lv[b];
    }
    const uint32_t v = (uint32_t)(8 + (n - 232) * 10);
    return (v << 16) | (v << 8) | v;
}

/* ---- character widths ---- */
static int cp_width(uint32_t c) {
    if (c < 0x300) return 1;
    if ((c >= 0x300 && c <= 0x36F) || (c >= 0x200B && c <= 0x200F) || (c >= 0xFE00 && c <= 0xFE0F) || (c >= 0x20D0 && c <= 0x20FF)) return 0;
    if ((c >= 0x1100 && c <= 0x115F) || (c >= 0x2E80 && c <= 0x303E) || (c >= 0x3041 && c <= 0x33FF) || (c >= 0x3400 && c <= 0x4DBF) ||
        (c >= 0x4E00 && c <= 0x9FFF) || (c >= 0xA000 && c <= 0xA4CF) || (c >= 0xAC00 && c <= 0xD7A3) || (c >= 0xF900 && c <= 0xFAFF) ||
        (c >= 0xFE30 && c <= 0xFE6F) || (c >= 0xFF00 && c <= 0xFF60) || (c >= 0xFFE0 && c <= 0xFFE6) || (c >= 0x1F300 && c <= 0x1F64F) ||
        (c >= 0x1F900 && c <= 0x1F9FF) || (c >= 0x20000 && c <= 0x3FFFD))
        return 2;
    return 1;
}

/* ---- the grid ---- */
static Cell blank(const VT *t) {
    Cell c;
    c.cp = ' ';
    c.fg = VT_DEFAULT;
    c.bg = t->bg;
    c.fl = 0;
    c.w = 1;
    return c;
}

static void fill_cells(const VT *t, Cell *p, int n) {
    const Cell b = blank(t);
    for (int i = 0; i < n; i++) p[i] = b;
}

static Cell *at(const VT *t, int row, int col) { return &t->grid[(size_t)row * (size_t)t->cols + (size_t)col]; }

static void sb_free(VT *t) {
    for (int i = 0; i < t->sb_cap; i++) {
        free(t->sb[i].cells);
        t->sb[i].cells = NULL;
    }
    free(t->sb);
    t->sb = NULL;
    t->sb_len = t->sb_head = 0;
}

/* a row that scrolled off the top of the main screen goes to the scrollback ring */
static void sb_push(VT *t, int row) {
    if (t->sb_cap <= 0) return;
    SbLine *l = &t->sb[t->sb_head];
    free(l->cells);
    l->cells = malloc((size_t)t->cols * sizeof(Cell));
    if (!l->cells) return;
    memcpy(l->cells, at(t, row, 0), (size_t)t->cols * sizeof(Cell));
    l->w = t->cols;
    t->sb_head = (t->sb_head + 1) % t->sb_cap;
    if (t->sb_len < t->sb_cap) t->sb_len++;
}

/* line `i` (0 = the oldest) of the scrollback */
static const SbLine *sb_line(const VT *t, int i) {
    const int start = (t->sb_head - t->sb_len + t->sb_cap) % t->sb_cap;
    return &t->sb[(start + i) % t->sb_cap];
}

static void scroll_up(VT *t, int n) {
    const int h = t->bot - t->top + 1;
    if (n > h) n = h;
    if (n <= 0) return;
    if (!t->alt_on && t->top == 0)
        for (int i = 0; i < n; i++) sb_push(t, i);
    memmove(at(t, t->top, 0), at(t, t->top + n, 0), (size_t)(h - n) * (size_t)t->cols * sizeof(Cell));
    fill_cells(t, at(t, t->bot - n + 1, 0), n * t->cols);
}

static void scroll_down(VT *t, int n) {
    const int h = t->bot - t->top + 1;
    if (n > h) n = h;
    if (n <= 0) return;
    memmove(at(t, t->top + n, 0), at(t, t->top, 0), (size_t)(h - n) * (size_t)t->cols * sizeof(Cell));
    fill_cells(t, at(t, t->top, 0), n * t->cols);
}

static void index_down(VT *t) {
    if (t->cy == t->bot) scroll_up(t, 1);
    else if (t->cy < t->rows - 1) t->cy++;
}

static void index_up(VT *t) {
    if (t->cy == t->top) scroll_down(t, 1);
    else if (t->cy > 0) t->cy--;
}

static void goto_xy(VT *t, int x, int y) {
    if (x < 0) x = 0;
    if (x >= t->cols) x = t->cols - 1;
    if (t->m_origin) {
        y += t->top;
        if (y > t->bot) y = t->bot;
        if (y < t->top) y = t->top;
    } else {
        if (y < 0) y = 0;
        if (y >= t->rows) y = t->rows - 1;
    }
    t->cx = x;
    t->cy = y;
    t->wrap_pending = 0;
}

static void reply(VT *t, const char *s) {
    const size_t n = strlen(s);
    if ((size_t)t->rlen + n <= sizeof t->reply) {
        memcpy(t->reply + t->rlen, s, n);
        t->rlen += (int)n;
    }
}

static void reset_tabs(VT *t) {
    for (int i = 0; i < t->cols; i++) t->tabs[i] = (uint8_t)(i % 8 == 0);
}

static void reset_state(VT *t) {
    t->fg = VT_DEFAULT;
    t->bg = VT_DEFAULT;
    t->fl = 0;
    t->top = 0;
    t->bot = t->rows - 1;
    t->cx = t->cy = 0;
    t->wrap_pending = 0;
    t->m_autowrap = 1;
    t->m_origin = 0;
    t->m_insert = 0;
    t->m_cursor = 1;
    t->m_appcur = 0;
    t->m_bracketed = 0;
    t->m_mouse = 0;
    t->m_sgrmouse = 0;
    t->g0_lines = 0;
    t->st = ST_GROUND;
    t->ulen = 0;
    reset_tabs(t);
}

static int alloc_grids(VT *t, int cols, int rows) {
    Cell *a = malloc((size_t)cols * (size_t)rows * sizeof(Cell));
    Cell *b = malloc((size_t)cols * (size_t)rows * sizeof(Cell));
    uint8_t *tabs = malloc((size_t)cols);
    if (!a || !b || !tabs) {
        free(a);
        free(b);
        free(tabs);
        return -1;
    }
    free(t->main_grid);
    free(t->alt_grid);
    free(t->tabs);
    t->main_grid = a;
    t->alt_grid = b;
    t->tabs = tabs;
    t->cols = cols;
    t->rows = rows;
    t->grid = t->alt_on ? b : a;
    return 0;
}

/* ---- printing ---- */
static const uint32_t line_chars[] = {0x25C6, 0x2592, ' ', ' ', ' ', ' ', 0xB0, 0xB1, ' ', ' ', 0x2518, 0x2510, 0x250C, 0x2514, 0x253C, 0x23BA, 0x23BB,
                                      0x2500, 0x23BC, 0x23BD, 0x251C, 0x2524, 0x2534, 0x252C, 0x2502, 0x2264, 0x2265, 0x3C0, 0x2260, 0xA3, 0xB7};

static void put_char(VT *t, uint32_t c) {
    if (t->g0_lines && c >= 0x60 && c <= 0x7e) c = line_chars[c - 0x60];
    const int w = cp_width(c);
    if (w == 0) return;                                   /* combining marks are not drawn */
    if (t->wrap_pending && t->m_autowrap) {
        t->cx = 0;
        index_down(t);
    }
    t->wrap_pending = 0;
    if (w == 2 && t->cx == t->cols - 1) {                 /* a wide character does not fit: wrap first */
        if (t->m_autowrap) {
            *at(t, t->cy, t->cx) = blank(t);
            t->cx = 0;
            index_down(t);
        } else {
            return;
        }
    }
    if (t->m_insert) {
        Cell *row = at(t, t->cy, 0);
        for (int i = t->cols - 1; i >= t->cx + w; i--) row[i] = row[i - w];
    }
    Cell *p = at(t, t->cy, t->cx);
    p->cp = c;
    p->fg = t->fg;
    p->bg = t->bg;
    p->fl = t->fl;
    p->w = (uint8_t)w;
    if (w == 2 && t->cx + 1 < t->cols) {
        Cell *q = at(t, t->cy, t->cx + 1);
        *q = *p;
        q->cp = ' ';
        q->w = 0;
    }
    t->cx += w;
    if (t->cx >= t->cols) {
        t->cx = t->cols - 1;
        t->wrap_pending = 1;
    }
}

/* ---- escape sequences ---- */
static int param(const VT *t, int i, int def) {
    if (i >= t->np || t->params[i] < 0) return def;
    return t->params[i] == 0 && def == 1 ? 1 : t->params[i];
}

static void sgr(VT *t) {
    if (t->np == 0) {
        t->fg = t->bg = VT_DEFAULT;
        t->fl = 0;
        return;
    }
    for (int i = 0; i < t->np; i++) {
        const int p = t->params[i] < 0 ? 0 : t->params[i];
        if (p == 0) { t->fg = t->bg = VT_DEFAULT; t->fl = 0; }
        else if (p == 1) t->fl |= FL_BOLD;
        else if (p == 2) t->fl |= FL_FAINT;
        else if (p == 3) t->fl |= FL_ITALIC;
        else if (p == 4) t->fl |= FL_UL;
        else if (p == 5 || p == 6) t->fl |= FL_BLINK;
        else if (p == 7) t->fl |= FL_INV;
        else if (p == 8) t->fl |= FL_HIDDEN;
        else if (p == 9) t->fl |= FL_STRIKE;
        else if (p == 21 || p == 22) t->fl = (uint16_t)(t->fl & ~(FL_BOLD | FL_FAINT));
        else if (p == 23) t->fl = (uint16_t)(t->fl & ~FL_ITALIC);
        else if (p == 24) t->fl = (uint16_t)(t->fl & ~FL_UL);
        else if (p == 25) t->fl = (uint16_t)(t->fl & ~FL_BLINK);
        else if (p == 27) t->fl = (uint16_t)(t->fl & ~FL_INV);
        else if (p == 28) t->fl = (uint16_t)(t->fl & ~FL_HIDDEN);
        else if (p == 29) t->fl = (uint16_t)(t->fl & ~FL_STRIKE);
        else if (p >= 30 && p <= 37) t->fg = palette_color(p - 30);
        else if (p == 39) t->fg = VT_DEFAULT;
        else if (p >= 40 && p <= 47) t->bg = palette_color(p - 40);
        else if (p == 49) t->bg = VT_DEFAULT;
        else if (p >= 90 && p <= 97) t->fg = palette_color(p - 90 + 8);
        else if (p >= 100 && p <= 107) t->bg = palette_color(p - 100 + 8);
        else if (p == 38 || p == 48) {
            uint32_t col = VT_DEFAULT;
            if (i + 2 < t->np && t->params[i + 1] == 5) {
                const int n = t->params[i + 2];
                col = palette_color(n < 0 ? 0 : (n > 255 ? 255 : n));
                i += 2;
            } else if (i + 4 < t->np && t->params[i + 1] == 2) {
                const uint32_t r = (uint32_t)(t->params[i + 2] & 255), g = (uint32_t)(t->params[i + 3] & 255), b = (uint32_t)(t->params[i + 4] & 255);
                col = (r << 16) | (g << 8) | b;
                i += 4;
            }
            if (p == 38) t->fg = col; else t->bg = col;
        }
    }
}

static void erase_range(VT *t, int row, int c0, int c1) {          /* cells c0..c1-1 of a row */
    if (c0 < 0) c0 = 0;
    if (c1 > t->cols) c1 = t->cols;
    if (c1 > c0) fill_cells(t, at(t, row, c0), c1 - c0);
}

static void set_alt(VT *t, int on) {
    if (on == t->alt_on) return;
    t->alt_on = on;
    t->grid = on ? t->alt_grid : t->main_grid;
    if (on) {
        fill_cells(t, t->grid, t->cols * t->rows);
        t->top = 0;
        t->bot = t->rows - 1;
    }
}

static void set_mode(VT *t, int mode, int on) {
    if (t->priv) {
        switch (mode) {
        case 1: t->m_appcur = on; break;
        case 6: t->m_origin = on; goto_xy(t, 0, 0); break;
        case 7: t->m_autowrap = on; break;
        case 25: t->m_cursor = on; break;
        case 47: case 1047: set_alt(t, on); break;
        case 1049:
            if (on) { t->saved_cx = t->cx; t->saved_cy = t->cy; set_alt(t, 1); }
            else { set_alt(t, 0); t->cx = t->saved_cx; t->cy = t->saved_cy; }
            break;
        case 1000: case 1002: case 1003: t->m_mouse = on ? mode : 0; break;
        case 1006: t->m_sgrmouse = on; break;
        case 2004: t->m_bracketed = on; break;
        default: break;
        }
    } else if (mode == 4) {
        t->m_insert = on;
    }
}

static void csi(VT *t, int final) {
    const int n1 = param(t, 0, 1);
    char buf[40];
    switch (final) {
    case '@': {
        Cell *row = at(t, t->cy, 0);
        int n = n1 > t->cols - t->cx ? t->cols - t->cx : n1;
        for (int i = t->cols - 1; i >= t->cx + n; i--) row[i] = row[i - n];
        erase_range(t, t->cy, t->cx, t->cx + n);
        break;
    }
    case 'A': goto_xy(t, t->cx, (t->m_origin ? t->cy - t->top : t->cy) - n1); break;
    case 'B': case 'e': goto_xy(t, t->cx, (t->m_origin ? t->cy - t->top : t->cy) + n1); break;
    case 'C': case 'a': goto_xy(t, t->cx + n1, t->m_origin ? t->cy - t->top : t->cy); break;
    case 'D': goto_xy(t, t->cx - n1, t->m_origin ? t->cy - t->top : t->cy); break;
    case 'E': goto_xy(t, 0, (t->m_origin ? t->cy - t->top : t->cy) + n1); break;
    case 'F': goto_xy(t, 0, (t->m_origin ? t->cy - t->top : t->cy) - n1); break;
    case 'G': case '`': goto_xy(t, n1 - 1, t->m_origin ? t->cy - t->top : t->cy); break;
    case 'H': case 'f': goto_xy(t, param(t, 1, 1) - 1, n1 - 1); break;
    case 'd': goto_xy(t, t->cx, n1 - 1); break;
    case 'I': for (int i = 0; i < n1; i++) { do t->cx++; while (t->cx < t->cols - 1 && !t->tabs[t->cx]); } if (t->cx >= t->cols) t->cx = t->cols - 1; t->wrap_pending = 0; break;
    case 'Z': for (int i = 0; i < n1; i++) { do t->cx--; while (t->cx > 0 && !t->tabs[t->cx]); } if (t->cx < 0) t->cx = 0; t->wrap_pending = 0; break;
    case 'J': {
        const int m = param(t, 0, 0) == 1 && t->np > 0 && t->params[0] == 1 ? 1 : (t->np > 0 ? t->params[0] : 0);
        if (m == 0) { erase_range(t, t->cy, t->cx, t->cols); for (int r = t->cy + 1; r < t->rows; r++) erase_range(t, r, 0, t->cols); }
        else if (m == 1) { for (int r = 0; r < t->cy; r++) erase_range(t, r, 0, t->cols); erase_range(t, t->cy, 0, t->cx + 1); }
        else if (m == 2 || m == 3) { for (int r = 0; r < t->rows; r++) erase_range(t, r, 0, t->cols); }
        break;
    }
    case 'K': {
        const int m = t->np > 0 && t->params[0] > 0 ? t->params[0] : 0;
        if (m == 0) erase_range(t, t->cy, t->cx, t->cols);
        else if (m == 1) erase_range(t, t->cy, 0, t->cx + 1);
        else erase_range(t, t->cy, 0, t->cols);
        break;
    }
    case 'L': case 'M': {
        if (t->cy < t->top || t->cy > t->bot) break;
        const int save = t->top;
        t->top = t->cy;
        if (final == 'L') scroll_down(t, n1); else scroll_up(t, n1);
        t->top = save;
        t->cx = 0;
        t->wrap_pending = 0;
        break;
    }
    case 'P': {
        Cell *row = at(t, t->cy, 0);
        const int n = n1 > t->cols - t->cx ? t->cols - t->cx : n1;
        for (int i = t->cx; i < t->cols - n; i++) row[i] = row[i + n];
        erase_range(t, t->cy, t->cols - n, t->cols);
        break;
    }
    case 'X': erase_range(t, t->cy, t->cx, t->cx + n1); break;
    case 'S': scroll_up(t, n1); break;
    case 'T': scroll_down(t, n1); break;
    case 'm': if (!t->priv) sgr(t); break;
    case 'n':
        if (param(t, 0, 0) == 5) reply(t, "\x1b[0n");
        else if (param(t, 0, 0) == 6) {
            snprintf(buf, sizeof buf, "\x1b[%d;%dR", (t->m_origin ? t->cy - t->top : t->cy) + 1, t->cx + 1);
            reply(t, buf);
        }
        break;
    case 'c': if (t->inter == 0 && (t->np == 0 || t->params[0] <= 0)) reply(t, t->priv ? "" : "\x1b[?62;22c"); break;
    case 'r': {
        const int top = param(t, 0, 1) - 1;
        const int bot = (t->np > 1 && t->params[1] > 0 ? t->params[1] : t->rows) - 1;
        if (top >= 0 && bot < t->rows && top < bot) { t->top = top; t->bot = bot; goto_xy(t, 0, 0); }
        break;
    }
    case 's': t->saved_cx = t->cx; t->saved_cy = t->cy; break;
    case 'u': t->cx = t->saved_cx; t->cy = t->saved_cy; t->wrap_pending = 0; break;
    case 'h': case 'l':
        for (int i = 0; i < t->np; i++) set_mode(t, t->params[i], final == 'h');
        break;
    default: break;
    }
}

static void osc_done(VT *t) {
    t->osc[t->osc_len < (int)sizeof t->osc ? t->osc_len : (int)sizeof t->osc - 1] = 0;
    if ((t->osc[0] == '0' || t->osc[0] == '2') && t->osc[1] == ';') {
        snprintf(t->title, sizeof t->title, "%s", t->osc + 2);
    }
}

static void esc_final(VT *t, int c) {
    switch (c) {
    case 'D': index_down(t); break;
    case 'E': t->cx = 0; index_down(t); break;
    case 'M': index_up(t); break;
    case '7': t->saved_cx = t->cx; t->saved_cy = t->cy; t->saved_fg = t->fg; t->saved_bg = t->bg; t->saved_fl = t->fl; t->saved_wrap = t->wrap_pending; break;
    case '8': t->cx = t->saved_cx; t->cy = t->saved_cy; t->fg = t->saved_fg; t->bg = t->saved_bg; t->fl = t->saved_fl; t->wrap_pending = t->saved_wrap; break;
    case 'H': if (t->cx < t->cols) t->tabs[t->cx] = 1; break;
    case 'c': {
        t->alt_on = 0;
        t->grid = t->main_grid;
        reset_state(t);
        for (int r = 0; r < t->rows; r++) erase_range(t, r, 0, t->cols);
        break;
    }
    default: break;
    }
}

static void feed_byte(VT *t, unsigned char b) {
    switch (t->st) {
    case ST_OSC:
        if (b == 7) { osc_done(t); t->st = ST_GROUND; }
        else if (b == 0x1b) t->st = ST_OSC_ESC;
        else if (t->osc_len < (int)sizeof t->osc - 1) t->osc[t->osc_len++] = (char)b;
        return;
    case ST_OSC_ESC:
        if (b == '\\') { osc_done(t); t->st = ST_GROUND; }
        else t->st = ST_OSC;
        return;
    case ST_STRING:
        if (b == 7) t->st = ST_GROUND;
        else if (b == 0x1b) t->st = ST_STRING_ESC;
        return;
    case ST_STRING_ESC:
        t->st = b == '\\' ? ST_GROUND : ST_STRING;
        return;
    case ST_ESC_INTER:
        if (t->inter == '(' ) t->g0_lines = b == '0';
        t->st = ST_GROUND;
        return;
    default: break;
    }
    if (b == 0x1b) { t->st = ST_ESC; return; }
    if (t->st == ST_ESC) {
        if (b == '[') { t->st = ST_CSI; t->np = 0; t->have_param = 0; t->priv = 0; t->inter = 0; for (int i = 0; i < 16; i++) t->params[i] = -1; }
        else if (b == ']') { t->st = ST_OSC; t->osc_len = 0; }
        else if (b == 'P' || b == '_' || b == '^' || b == 'X') t->st = ST_STRING;
        else if (b == '(' || b == ')' || b == '*' || b == '+' || b == '#' || b == '%') { t->inter = b; t->st = ST_ESC_INTER; }
        else { esc_final(t, b); t->st = ST_GROUND; }
        return;
    }
    if (t->st == ST_CSI) {
        if (b >= '0' && b <= '9') {
            if (t->np == 0) t->np = 1;
            int *p = &t->params[t->np - 1];
            *p = (*p < 0 ? 0 : *p) * 10 + (b - '0');
            if (*p > 100000) *p = 100000;
            t->have_param = 1;
        } else if (b == ';' || b == ':') {
            if (t->np == 0) t->np = 1;
            if (t->np < 16) t->np++;
        } else if (b == '?' || b == '>' || b == '<' || b == '=') {
            t->priv = b == '?' ? 1 : 2;
        } else if (b >= 0x20 && b <= 0x2f) {
            t->inter = b;
        } else if (b >= 0x40 && b <= 0x7e) {
            csi(t, b);
            t->st = ST_GROUND;
        } else if (b < 0x20) {
            /* a control character inside a sequence acts at once */
            if (b == '\n' || b == 0x0b || b == 0x0c) index_down(t);
            else if (b == '\r') { t->cx = 0; t->wrap_pending = 0; }
            else if (b == '\b' && t->cx > 0) { t->cx--; t->wrap_pending = 0; }
        } else {
            t->st = ST_GROUND;
        }
        return;
    }
    /* ground */
    if (b < 0x20) {
        switch (b) {
        case '\n': case 0x0b: case 0x0c: index_down(t); t->wrap_pending = 0; break;
        case '\r': t->cx = 0; t->wrap_pending = 0; break;
        case '\b': if (t->cx > 0) t->cx--; t->wrap_pending = 0; break;
        case '\t': do t->cx++; while (t->cx < t->cols - 1 && !t->tabs[t->cx]); if (t->cx >= t->cols) t->cx = t->cols - 1; t->wrap_pending = 0; break;
        default: break;
        }
        return;
    }
    if (b == 0x7f) return;
    if (b < 0x80) { t->ulen = 0; put_char(t, b); return; }
    /* UTF-8 */
    if (b >= 0xC0) {
        t->u = b >= 0xF0 ? (uint32_t)(b & 7) : (b >= 0xE0 ? (uint32_t)(b & 15) : (uint32_t)(b & 31));
        t->ulen = b >= 0xF0 ? 3 : (b >= 0xE0 ? 2 : 1);
    } else if (t->ulen > 0) {
        t->u = (t->u << 6) | (b & 63u);
        if (--t->ulen == 0) put_char(t, t->u);
    }
}

/* ---- the Sprint side ---- */
static VT *get_vt(VM *vm, SpValue v) {
    int64_t id;
    if (need_int(vm, v, "terminal id", &id)) return NULL;
    if (id < 0 || id >= VT_MAX || !g_vt[id].used) {
        vm_set_error(vm, E_VALUE, "vt: no such terminal");
        return NULL;
    }
    return &g_vt[id];
}

static int vt_new(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    int64_t cols, rows, sb;
    if (need_int(vm, argv[0], "cols", &cols) || need_int(vm, argv[1], "rows", &rows) || need_int(vm, argv[2], "scrollback", &sb)) return 1;
    if (cols < 2 || cols > 500 || rows < 1 || rows > 300 || sb < 0 || sb > 20000) return vm_set_error(vm, E_VALUE, "vt.new: size out of range");
    for (int i = 0; i < VT_MAX; i++) {
        if (g_vt[i].used) continue;
        VT *t = &g_vt[i];
        memset(t, 0, sizeof *t);
        if (alloc_grids(t, (int)cols, (int)rows)) return vm_set_error(vm, E_MEMORY, "out of memory");
        t->sb_cap = (int)sb;
        if (sb > 0) {
            t->sb = calloc((size_t)sb, sizeof(SbLine));
            if (!t->sb) { free(t->main_grid); free(t->alt_grid); free(t->tabs); memset(t, 0, sizeof *t); return vm_set_error(vm, E_MEMORY, "out of memory"); }
        }
        t->used = 1;
        reset_state(t);
        fill_cells(t, t->main_grid, t->cols * t->rows);
        fill_cells(t, t->alt_grid, t->cols * t->rows);
        *ret = v_int(i);
        return 0;
    }
    return vm_set_error(vm, E_VALUE, "vt.new: too many terminals");
}

static int vt_free(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    VT *t = get_vt(vm, argv[0]);
    if (!t) return 1;
    sb_free(t);
    free(t->main_grid);
    free(t->alt_grid);
    free(t->tabs);
    memset(t, 0, sizeof *t);
    *ret = v_nil();
    return 0;
}

static int vt_resize(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    VT *t = get_vt(vm, argv[0]);
    int64_t cols, rows;
    if (!t || need_int(vm, argv[1], "cols", &cols) || need_int(vm, argv[2], "rows", &rows)) return 1;
    if (cols < 2 || cols > 500 || rows < 1 || rows > 300) return vm_set_error(vm, E_VALUE, "vt.resize: size out of range");
    const int oc = t->cols, orow = t->rows;
    Cell *om = t->main_grid, *oa = t->alt_grid;
    t->main_grid = t->alt_grid = NULL;
    uint8_t *otabs = t->tabs;
    t->tabs = NULL;
    if (alloc_grids(t, (int)cols, (int)rows)) { t->main_grid = om; t->alt_grid = oa; t->tabs = otabs; return vm_set_error(vm, E_MEMORY, "out of memory"); }
    fill_cells(t, t->main_grid, t->cols * t->rows);
    fill_cells(t, t->alt_grid, t->cols * t->rows);
    /* keep the lines nearest the cursor: the content shifts up when the screen gets shorter */
    const int shift = t->cy >= t->rows ? t->cy - t->rows + 1 : 0;
    for (int r = 0; r < t->rows; r++) {
        const int sr = r + shift;
        if (sr >= orow) break;
        const int n = oc < t->cols ? oc : t->cols;
        memcpy(&t->main_grid[(size_t)r * (size_t)t->cols], &om[(size_t)sr * (size_t)oc], (size_t)n * sizeof(Cell));
        memcpy(&t->alt_grid[(size_t)r * (size_t)t->cols], &oa[(size_t)sr * (size_t)oc], (size_t)n * sizeof(Cell));
    }
    free(om);
    free(oa);
    free(otabs);
    t->grid = t->alt_on ? t->alt_grid : t->main_grid;
    t->cy -= shift;
    if (t->cy >= t->rows) t->cy = t->rows - 1;
    if (t->cx >= t->cols) t->cx = t->cols - 1;
    t->top = 0;
    t->bot = t->rows - 1;
    t->wrap_pending = 0;
    reset_tabs(t);
    *ret = v_nil();
    return 0;
}

static int vt_feed(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    VT *t = get_vt(vm, argv[0]);
    if (!t) return 1;
    const unsigned char *p;
    size_t n;
    if (argv[1].type == T_STRING) {
        p = (const unsigned char *)AS_STR(argv[1])->dp;
        n = (size_t)AS_STR(argv[1])->len;
    } else if (typed_u8_data(argv[1])) {
        p = typed_u8_data(argv[1]);
        n = (size_t)typed_len(argv[1]);
    } else {
        return vm_set_error(vm, E_TYPE, "vt.feed takes a string or typed.u8 bytes");
    }
    t->rlen = 0;
    for (size_t i = 0; i < n; i++) feed_byte(t, p[i]);
    *ret = typed_u8_from(vm, t->reply, (size_t)t->rlen);
    t->rlen = 0;
    return 0;
}

static size_t utf8_put(char *out, uint32_t c) {
    if (c < 0x80) { out[0] = (char)c; return 1; }
    if (c < 0x800) { out[0] = (char)(0xC0 | (c >> 6)); out[1] = (char)(0x80 | (c & 63)); return 2; }
    if (c < 0x10000) { out[0] = (char)(0xE0 | (c >> 12)); out[1] = (char)(0x80 | ((c >> 6) & 63)); out[2] = (char)(0x80 | (c & 63)); return 3; }
    out[0] = (char)(0xF0 | (c >> 18)); out[1] = (char)(0x80 | ((c >> 12) & 63)); out[2] = (char)(0x80 | ((c >> 6) & 63)); out[3] = (char)(0x80 | (c & 63));
    return 4;
}

/* the cell at view row `r` (0 = the top of what is shown) when `back` lines are scrolled back; a default blank outside what exists */
static Cell view_cell(const VT *t, int r, int col, int back, const Cell *def) {
    int line = t->alt_on ? r : t->sb_len - back + r;
    if (!t->alt_on && line < t->sb_len) {
        if (line < 0) return *def;
        const SbLine *l = sb_line(t, line);
        return col < l->w ? l->cells[col] : *def;
    }
    line -= t->alt_on ? 0 : t->sb_len;
    if (line < 0 || line >= t->rows) return *def;
    return *at(t, line, col);
}

static int vt_row(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    VT *t = get_vt(vm, argv[0]);
    int64_t r, back;
    if (!t || need_int(vm, argv[1], "row", &r) || need_int(vm, argv[2], "back", &back)) return 1;
    if (r < 0 || r >= t->rows) return vm_set_error(vm, E_VALUE, "vt.row: no such row");
    if (back < 0) back = 0;
    if (back > t->sb_len) back = t->sb_len;
    SArray *runs = vm_new_array(vm, 4);
    *ret = v_obj(T_ARRAY, runs);
    const Cell def = blank(t);
    char *text = malloc((size_t)t->cols * 4 + 4);
    if (!text) return vm_set_error(vm, E_MEMORY, "out of memory");
    int col = 0;
    while (col < t->cols) {
        Cell c0 = view_cell(t, (int)r, col, (int)back, &def);
        size_t len = 0;
        int cells = 0;
        const int start = col;
        int spaces_only = 1;
        while (col < t->cols) {
            const Cell c = view_cell(t, (int)r, col, (int)back, &def);
            if (c.fg != c0.fg || c.bg != c0.bg || c.fl != c0.fl) break;
            if (c.w != 0) {
                len += utf8_put(text + len, c.cp);
                if (c.cp != ' ') spaces_only = 0;
            }
            cells++;
            col++;
        }
        const int visible = !(spaces_only && c0.bg == VT_DEFAULT && !(c0.fl & (FL_UL | FL_INV | FL_STRIKE)));
        if (!visible) continue;
        SArray *run = vm_new_array(vm, 6);
        SpValue rv = v_obj(T_ARRAY, run);
        array_push(vm, runs, rv);
        array_push(vm, run, vstr(vm, text, len));
        array_push(vm, run, v_int(start));
        array_push(vm, run, v_int(cells));
        array_push(vm, run, v_int(c0.fg == VT_DEFAULT ? -1 : (int64_t)c0.fg));
        array_push(vm, run, v_int(c0.bg == VT_DEFAULT ? -1 : (int64_t)c0.bg));
        array_push(vm, run, v_int(c0.fl));
    }
    free(text);
    return 0;
}

static int vt_cursor(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    VT *t = get_vt(vm, argv[0]);
    if (!t) return 1;
    SpValue v[3] = {v_int(t->cx), v_int(t->cy), v_int(t->m_cursor)};
    *ret = v_obj(T_ARRAY, array_from(vm, v, 3));
    return 0;
}

static int vt_modes(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    VT *t = get_vt(vm, argv[0]);
    if (!t) return 1;
    SpValue v[5] = {v_int(t->m_appcur), v_int(t->m_bracketed), v_int(t->alt_on), v_int(t->m_mouse), v_int(t->m_sgrmouse)};
    *ret = v_obj(T_ARRAY, array_from(vm, v, 5));
    return 0;
}

static int vt_title(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    VT *t = get_vt(vm, argv[0]);
    if (!t) return 1;
    *ret = vstr(vm, t->title, strlen(t->title));
    return 0;
}

static int vt_size(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    VT *t = get_vt(vm, argv[0]);
    if (!t) return 1;
    SpValue v[2] = {v_int(t->cols), v_int(t->rows)};
    *ret = v_obj(T_ARRAY, array_from(vm, v, 2));
    return 0;
}

static int vt_scrollback(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    VT *t = get_vt(vm, argv[0]);
    if (!t) return 1;
    *ret = v_int(t->sb_len);
    return 0;
}

/* the screen as plain text: one line per row, trailing blanks dropped (for tests) */
static int vt_dump(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    VT *t = get_vt(vm, argv[0]);
    if (!t) return 1;
    char *out = malloc((size_t)t->rows * ((size_t)t->cols * 4 + 1) + 1);
    if (!out) return vm_set_error(vm, E_MEMORY, "out of memory");
    size_t len = 0;
    for (int r = 0; r < t->rows; r++) {
        size_t end = len;
        for (int c = 0; c < t->cols; c++) {
            const Cell *p = at(t, r, c);
            if (p->w == 0) continue;
            len += utf8_put(out + len, p->cp);
            if (p->cp != ' ') end = len;
        }
        len = end;
        if (r < t->rows - 1) out[len++] = '\n';
    }
    *ret = vstr(vm, out, len);
    free(out);
    return 0;
}

const NativeDesc lib_vt_fns[] = {
    {"new", 3, 3, vt_new}, {"free", 1, 1, vt_free}, {"resize", 3, 3, vt_resize}, {"feed", 2, 2, vt_feed}, {"row", 3, 3, vt_row},
    {"cursor", 1, 1, vt_cursor}, {"modes", 1, 1, vt_modes}, {"title", 1, 1, vt_title}, {"size", 1, 1, vt_size},
    {"scrollback", 1, 1, vt_scrollback}, {"dump", 1, 1, vt_dump}, {NULL, 0, 0, NULL}};
