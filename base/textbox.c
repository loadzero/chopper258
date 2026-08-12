//
// Word-wrapping text layout for the CGA screen (Phase 1). See textbox.h.
//

#include "textbox.h"
#include "turbo.h"
#include "font.h"

#include <stddef.h>

// Per-line callback used by the wrap core. `line` is a NUL-terminated,
// space-normalized copy of one wrapped line; `width` is its pixel width.
typedef void (*line_emit_fn)(void *ctx, const char *line, int width, int index);

static int glyph_w(unsigned char c) { return getglyph(c)->w; }

// The shared wrapping pass: greedily pack whitespace-separated words into lines
// no wider than w, honoring '\n' as a hard break and hard-breaking any single
// word wider than the box. Calls emit() once per finished line and returns the
// number of lines. emit may be NULL to just count.
static int wrap_core(int font_size, int w, const char *s,
                     line_emit_fn emit, void *ctx)
{
    set_font_size(font_size);
    const int space_w = glyph_w(' ');

    char line[512];
    int  line_len = 0;
    int  line_w   = 0;
    int  n_lines  = 0;

    #define FLUSH()                                        \
        do {                                               \
            line[line_len] = '\0';                         \
            if (emit) emit(ctx, line, line_w, n_lines);    \
            n_lines++; line_len = 0; line_w = 0;           \
        } while (0)

    const char *p = s;
    while (*p) {
        if (*p == '\n') { FLUSH(); p++; continue; }
        if (*p == ' ' || *p == '\t' || *p == '\r') { p++; continue; }

        // read one word
        const char *ws = p;
        while (*p && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') p++;
        int wlen = (int)(p - ws);

        int ww = 0;
        for (int i = 0; i < wlen; i++) ww += glyph_w((unsigned char) ws[i]);

        // a word wider than the whole box: break it character by character
        if (ww > w) {
            if (line_len) FLUSH();
            for (int i = 0; i < wlen; i++) {
                int cw = glyph_w((unsigned char) ws[i]);
                if (line_len && line_w + cw > w) FLUSH();
                if (line_len + 1 < (int) sizeof line) {
                    line[line_len++] = ws[i];
                    line_w += cw;
                }
            }
            continue;
        }

        int add = (line_len ? space_w : 0) + ww;
        if (line_len && line_w + add > w) FLUSH();

        if (line_len && line_len + 1 < (int) sizeof line) {
            line[line_len++] = ' ';
            line_w += space_w;
        }
        for (int i = 0; i < wlen && line_len + 1 < (int) sizeof line; i++)
            line[line_len++] = ws[i];
        line_w += ww;
    }
    if (line_len) FLUSH();

    #undef FLUSH
    return n_lines;
}

int text_measure(int font_size, const char *s)
{
    set_font_size(font_size);
    int width = 0;
    for (const char *p = s; *p; p++)
        width += glyph_w((unsigned char) *p);
    return width;
}

int text_line_count(int font_size, int w, const char *s)
{
    return wrap_core(font_size, w, s, NULL, NULL);
}

typedef struct {
    int              x, y, w, h;
    const TextStyle *style;
    int              line_h;
    int              used;
} box_ctx;

static void draw_line(void *vctx, const char *line, int width, int index)
{
    box_ctx *c = vctx;

    int ly = c->y + index * c->line_h;
    if (c->h > 0 && ly + c->line_h > c->y + c->h)
        return;   // this line falls outside the box -- clip it

    int lx = c->x;
    if (c->style->align == TEXT_CENTER)      lx = c->x + (c->w - width) / 2;
    else if (c->style->align == TEXT_RIGHT)  lx = c->x + (c->w - width);

    setcolor((uint16_t) c->style->color);
    outtextxy((int16_t) lx, (int16_t) ly, line);
    c->used = ly + c->line_h - c->y;
}

int text_box(int x, int y, int w, int h, const TextStyle *style, const char *s)
{
    settextstyle(2, 0, (uint16_t) style->font_size);   // set the game's font state
    box_ctx c = { x, y, w, h, style, font_line_height() + style->leading, 0 };
    wrap_core(style->font_size, w, s, draw_line, &c);
    return c.used;
}
