//
// Self-test for base/textbox.c. Links only textbox.c + font.c (real font data)
// with stubbed turbo draw calls, so it runs headless with no SDL. Exercises
// measurement, wrapping to width, hard-break, explicit newlines, clipping, and
// alignment -- verifying that every drawn line actually fits the box.
//
// Build+run: make test-text
//

#include "base/textbox.h"
#include "base/font.h"
#include "base/turbo.h"   // for getglyph via font.h; declarations of the stubs

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

// ---- captured draw calls (stubs stand in for the turbo primitives) ----
#define MAXCAP 256
static struct { int x, y; char s[512]; } cap[MAXCAP];
static int capn = 0;

void outtextxy(int16_t x, int16_t y, const char *s)
{
    if (capn < MAXCAP) {
        cap[capn].x = x;
        cap[capn].y = y;
        snprintf(cap[capn].s, sizeof cap[capn].s, "%s", s);
        capn++;
    }
}
void settextstyle(uint16_t f, uint16_t d, uint16_t c) { (void)f;(void)d;(void)c; }
void setcolor(uint16_t c) { (void)c; }

static int failures = 0;
#define CHECK(cond, msg) do { \
    if (cond) { printf("  ok   %s\n", msg); } \
    else { printf("  FAIL %s\n", msg); failures++; } \
} while (0)

static void reset(void) { capn = 0; }

int main(void)
{
    font_init();

    // 1. measurement equals the sum of glyph widths
    {
        int expect = 0;
        set_font_size(4);
        const char *w = "Hello";
        for (const char *p = w; *p; p++) expect += getglyph((unsigned char)*p)->w;
        CHECK(text_measure(4, w) == expect, "text_measure sums glyph widths");
        CHECK(text_measure(4, "") == 0, "empty string measures 0");
    }

    // 2. wrapping: every drawn line fits the box width, and the draw count
    //    matches text_line_count
    {
        const int fs = 4, W = 120;
        const char *para =
            "Your mission is to fly three screens to the right, then shoot "
            "down the enemy helicopter and return home before you run out of fuel.";
        reset();
        TextStyle st = { fs, 2, 1, TEXT_LEFT };
        int used = text_box(10, 20, W, 0, &st, para);

        int n = text_line_count(fs, W, para);
        CHECK(n > 1, "long paragraph wraps to multiple lines");
        CHECK(capn == n, "drawn line count matches text_line_count");
        CHECK(used > 0, "text_box reports height used");

        int all_fit = 1, any_empty = 0;
        for (int i = 0; i < capn; i++) {
            if (text_measure(fs, cap[i].s) > W) all_fit = 0;
            if (cap[i].s[0] == '\0') any_empty = 1;
        }
        CHECK(all_fit, "every wrapped line fits within the box width");
        CHECK(!any_empty, "no wrapped line is empty");
    }

    // 3. explicit newlines force breaks
    {
        reset();
        TextStyle st = { 4, 2, 0, TEXT_LEFT };
        text_box(0, 0, 300, 0, &st, "alpha\nbeta\ngamma");
        CHECK(capn == 3, "two newlines produce three lines");
        CHECK(strcmp(cap[0].s, "alpha") == 0 &&
              strcmp(cap[2].s, "gamma") == 0, "newline lines keep their words");
    }

    // 4. a word wider than the box is hard-broken, still fitting
    {
        const int fs = 6, W = 60;
        char big[201];
        memset(big, 'M', 200); big[200] = '\0';
        reset();
        TextStyle st = { fs, 3, 0, TEXT_LEFT };
        text_box(0, 0, W, 0, &st, big);
        int fit = 1;
        for (int i = 0; i < capn; i++)
            if (text_measure(fs, cap[i].s) > W) fit = 0;
        CHECK(capn > 1, "over-long word hard-breaks across lines");
        CHECK(fit, "hard-broken pieces each fit the box");
    }

    // 5. vertical clipping keeps lines inside the box height
    {
        const int fs = 4, W = 80, H = 2 * (font_line_height() /*+leading 0*/);
        reset();
        set_font_size(fs);
        int lh = font_line_height();
        TextStyle st = { fs, 2, 0, TEXT_LEFT };
        text_box(0, 0, W, H, &st,
                 "one two three four five six seven eight nine ten eleven twelve");
        int inside = 1;
        for (int i = 0; i < capn; i++)
            if (cap[i].y + lh > H) inside = 0;
        CHECK(capn >= 1, "clipped box still draws at least one line");
        CHECK(inside, "no drawn line exceeds the box height");
    }

    // 6. centered alignment positions the line by its measured width
    {
        const int fs = 4, X = 20, W = 200;
        reset();
        TextStyle st = { fs, 2, 0, TEXT_CENTER };
        text_box(X, 0, W, 0, &st, "centered");
        int mw = text_measure(fs, "centered");
        CHECK(capn == 1, "single centered line");
        CHECK(cap[0].x == X + (W - mw) / 2, "centered line x is offset by width");
    }

    printf(failures ? "\ntext_selftest: %d FAILURES\n" : "\ntext_selftest: all passed\n",
           failures);
    return failures ? 1 : 0;
}
