#pragma once

struct Glyph
{
    int w;
    int h;
    char data[2048];
};

typedef struct Glyph Glyph;

void set_font_size(int s);
int  get_font_size(void);
int  font_line_height(void);
void font_init();

Glyph* getglyph(int c);
void print(Glyph *g);

