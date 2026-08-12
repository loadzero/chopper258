#pragma once
//
// Word-wrapping text layout for the CGA screen (Phase 1).
//
// The original game places every string at a literal pixel coordinate
// (missiona.h), which makes authoring any real amount of text miserable and is
// why the plan wants a layout engine before the Phase 5 mission rewrite. This is
// that engine: measure a proportional string, wrap it into a box, draw it.
//
// The font is the game's own proportional font (base/font.c) -- each glyph has
// its own width, and outtextxy advances by that width -- so measuring is just
// summing glyph widths at the chosen size. Text is treated as bytes / CP437 (the
// font is 256 glyphs); it is not multibyte-UTF-8 aware, because the CGA font has
// no glyphs beyond 255.
//
// This module is new code and draws only through the existing turbo primitives;
// it does not touch any ported code, so it carries no replay risk on its own.

#include <stdint.h>

typedef enum { TEXT_LEFT, TEXT_CENTER, TEXT_RIGHT } text_align_t;

typedef struct {
    int          font_size;  // settextstyle charsize: 0 (BIOS) or 4/5/6/10 (stroked)
    int          color;      // CGA ink, 0..3
    int          leading;    // extra pixels added between lines (may be negative)
    text_align_t align;      // within the box width
} TextStyle;

// Pixel width of s on a single line at font_size (no drawing, no wrapping).
int text_measure(int font_size, const char *s);

// How many lines s wraps into at width w and font_size (honors '\n'). No drawing.
int text_line_count(int font_size, int w, const char *s);

// Wrap s into the box at (x,y) width w, and draw it. '\n' forces a line break;
// a word wider than w is hard-broken. Lines whose top would fall outside the box
// height h are clipped (pass h <= 0 for no vertical clipping). Returns the pixel
// height actually used.
int text_box(int x, int y, int w, int h, const TextStyle *style, const char *s);
