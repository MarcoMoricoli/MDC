#include "ssd1306_graphics.h"
#include "ssd1306_driver.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

// ===== GLOBAL GRAPHICS STATE =====

static struct {
    int16_t cursor_x;
    int16_t cursor_y;
    uint16_t textcolor;
    uint8_t textsize;
} graphics_state = {0, 0, SSD1306_WHITE, 1};

// ===== FONT DATA =====

// Complete 5x8 bitmap font (ASCII 32-127)
static const uint8_t font5x8[] = {
    0x00, 0x00, 0x00, 0x00, 0x00,   // ' ' 0x20
    0x00, 0x00, 0x5f, 0x00, 0x00,   // '!' 0x21
    0x00, 0x07, 0x00, 0x07, 0x00,   // '"' 0x22
    0x14, 0x7f, 0x14, 0x7f, 0x14,   // '#' 0x23
    0x24, 0x2a, 0x7f, 0x2a, 0x12,   // '$' 0x24
    0x23, 0x13, 0x08, 0x64, 0x62,   // '%' 0x25
    0x36, 0x49, 0x55, 0x22, 0x50,   // '&' 0x26
    0x00, 0x05, 0x03, 0x00, 0x00,   // '\'' 0x27
    0x00, 0x1c, 0x22, 0x41, 0x00,   // '(' 0x28
    0x00, 0x41, 0x22, 0x1c, 0x00,   // ')' 0x29
    0x14, 0x08, 0x3e, 0x08, 0x14,   // '*' 0x2a
    0x08, 0x08, 0x3e, 0x08, 0x08,   // '+' 0x2b
    0x00, 0x50, 0x30, 0x00, 0x00,   // ',' 0x2c
    0x08, 0x08, 0x08, 0x08, 0x08,   // '-' 0x2d
    0x00, 0x60, 0x60, 0x00, 0x00,   // '.' 0x2e
    0x20, 0x10, 0x08, 0x04, 0x02,   // '/' 0x2f
    0x3e, 0x51, 0x49, 0x45, 0x3e,   // '0' 0x30
    0x00, 0x42, 0x7f, 0x40, 0x00,   // '1' 0x31
    0x42, 0x61, 0x51, 0x49, 0x46,   // '2' 0x32
    0x21, 0x41, 0x45, 0x4b, 0x31,   // '3' 0x33
    0x18, 0x14, 0x12, 0x7f, 0x10,   // '4' 0x34
    0x27, 0x45, 0x45, 0x45, 0x39,   // '5' 0x35
    0x3c, 0x4a, 0x49, 0x49, 0x30,   // '6' 0x36
    0x01, 0x71, 0x09, 0x05, 0x03,   // '7' 0x37
    0x36, 0x49, 0x49, 0x49, 0x36,   // '8' 0x38
    0x06, 0x49, 0x49, 0x29, 0x1e,   // '9' 0x39
    0x00, 0x36, 0x36, 0x00, 0x00,   // ':' 0x3a
    0x00, 0x56, 0x36, 0x00, 0x00,   // ';' 0x3b
    0x08, 0x14, 0x22, 0x41, 0x00,   // '<' 0x3c
    0x14, 0x14, 0x14, 0x14, 0x14,   // '=' 0x3d
    0x00, 0x41, 0x22, 0x14, 0x08,   // '>' 0x3e
    0x02, 0x01, 0x51, 0x09, 0x06,   // '?' 0x3f
    0x32, 0x49, 0x79, 0x41, 0x3e,   // '@' 0x40
    0x7e, 0x11, 0x11, 0x11, 0x7e,   // 'A' 0x41
    0x7f, 0x49, 0x49, 0x49, 0x36,   // 'B' 0x42
    0x3e, 0x41, 0x41, 0x41, 0x22,   // 'C' 0x43
    0x7f, 0x41, 0x41, 0x22, 0x1c,   // 'D' 0x44
    0x7f, 0x49, 0x49, 0x49, 0x41,   // 'E' 0x45
    0x7f, 0x09, 0x09, 0x09, 0x01,   // 'F' 0x46
    0x3e, 0x41, 0x49, 0x49, 0x7a,   // 'G' 0x47
    0x7f, 0x08, 0x08, 0x08, 0x7f,   // 'H' 0x48
    0x00, 0x41, 0x7f, 0x41, 0x00,   // 'I' 0x49
    0x20, 0x40, 0x41, 0x3f, 0x01,   // 'J' 0x4a
    0x7f, 0x08, 0x14, 0x22, 0x41,   // 'K' 0x4b
    0x7f, 0x40, 0x40, 0x40, 0x40,   // 'L' 0x4c
    0x7f, 0x02, 0x0c, 0x02, 0x7f,   // 'M' 0x4d
    0x7f, 0x04, 0x08, 0x10, 0x7f,   // 'N' 0x4e
    0x3e, 0x41, 0x41, 0x41, 0x3e,   // 'O' 0x4f
    0x7f, 0x09, 0x09, 0x09, 0x06,   // 'P' 0x50
    0x3e, 0x41, 0x51, 0x21, 0x5e,   // 'Q' 0x51
    0x7f, 0x09, 0x19, 0x29, 0x46,   // 'R' 0x52
    0x46, 0x49, 0x49, 0x49, 0x31,   // 'S' 0x53
    0x01, 0x01, 0x7f, 0x01, 0x01,   // 'T' 0x54
    0x3f, 0x40, 0x40, 0x40, 0x3f,   // 'U' 0x55
    0x1f, 0x20, 0x40, 0x20, 0x1f,   // 'V' 0x56
    0x3f, 0x40, 0x38, 0x40, 0x3f,   // 'W' 0x57
    0x63, 0x14, 0x08, 0x14, 0x63,   // 'X' 0x58
    0x07, 0x08, 0x70, 0x08, 0x07,   // 'Y' 0x59
    0x61, 0x51, 0x49, 0x45, 0x43,   // 'Z' 0x5a
    0x00, 0x7f, 0x41, 0x41, 0x00,   // '[' 0x5b
    0x02, 0x04, 0x08, 0x10, 0x20,   // '\' 0x5c
    0x00, 0x41, 0x41, 0x7f, 0x00,   // ']' 0x5d
    0x04, 0x02, 0x01, 0x02, 0x04,   // '^' 0x5e
    0x40, 0x40, 0x40, 0x40, 0x40,   // '_' 0x5f
    0x00, 0x01, 0x02, 0x04, 0x00,   // '`' 0x60
    0x20, 0x54, 0x54, 0x54, 0x78,   // 'a' 0x61
    0x7f, 0x48, 0x44, 0x44, 0x38,   // 'b' 0x62
    0x38, 0x44, 0x44, 0x44, 0x20,   // 'c' 0x63
    0x38, 0x44, 0x44, 0x48, 0x7f,   // 'd' 0x64
    0x38, 0x54, 0x54, 0x54, 0x18,   // 'e' 0x65
    0x08, 0x7e, 0x09, 0x01, 0x02,   // 'f' 0x66
    0x0c, 0x52, 0x52, 0x52, 0x3e,   // 'g' 0x67
    0x7f, 0x08, 0x04, 0x04, 0x78,   // 'h' 0x68
    0x00, 0x44, 0x7d, 0x40, 0x00,   // 'i' 0x69
    0x20, 0x40, 0x44, 0x3d, 0x00,   // 'j' 0x6a
    0x7f, 0x10, 0x28, 0x44, 0x00,   // 'k' 0x6b
    0x00, 0x41, 0x7f, 0x40, 0x00,   // 'l' 0x6c
    0x7c, 0x04, 0x18, 0x04, 0x78,   // 'm' 0x6d
    0x7c, 0x08, 0x04, 0x04, 0x78,   // 'n' 0x6e
    0x38, 0x44, 0x44, 0x44, 0x38,   // 'o' 0x6f
    0x7c, 0x14, 0x14, 0x14, 0x08,   // 'p' 0x70
    0x08, 0x14, 0x14, 0x18, 0x7c,   // 'q' 0x71
    0x7c, 0x08, 0x04, 0x04, 0x08,   // 'r' 0x72
    0x48, 0x54, 0x54, 0x54, 0x20,   // 's' 0x73
    0x04, 0x3f, 0x44, 0x40, 0x20,   // 't' 0x74
    0x3c, 0x40, 0x40, 0x20, 0x7c,   // 'u' 0x75
    0x1c, 0x20, 0x40, 0x20, 0x1c,   // 'v' 0x76
    0x3c, 0x40, 0x30, 0x40, 0x3c,   // 'w' 0x77
    0x44, 0x28, 0x10, 0x28, 0x44,   // 'x' 0x78
    0x0c, 0x50, 0x50, 0x50, 0x3c,   // 'y' 0x79
    0x44, 0x64, 0x54, 0x4c, 0x44,   // 'z' 0x7a
    0x00, 0x08, 0x36, 0x41, 0x00,   // '{' 0x7b
    0x00, 0x00, 0x7f, 0x00, 0x00,   // '|' 0x7c
    0x00, 0x41, 0x36, 0x08, 0x00,   // '}' 0x7d
    0x10, 0x08, 0x08, 0x10, 0x08,   // '~' 0x7e
    0x78, 0x46, 0x41, 0x46, 0x78    // DEL 0x7f
};

// ===== UTILITY FUNCTIONS =====

static inline int abs_int16(int16_t x) {
    return (x < 0) ? -x : x;
}

// Arduino-style wrapper functions REMOVED - use gfx_* functions instead

// ===== GFX LIBRARY FUNCTIONS (ADVANCED GRAPHICS) =====

static struct {
    uint8_t* buffer;
    uint16_t width;
    uint16_t height;
    int16_t cursor_x;
    int16_t cursor_y;
    uint16_t textcolor;
    uint16_t textbgcolor;
    uint8_t textsize;
    bool wrap;
} gfx_state;

void gfx_init(uint8_t* buffer, uint16_t width, uint16_t height) {
    gfx_state.buffer = buffer;
    gfx_state.width = width;
    gfx_state.height = height;
    gfx_state.cursor_x = 0;
    gfx_state.cursor_y = 0;
    gfx_state.textcolor = GFX_WHITE;
    gfx_state.textbgcolor = GFX_BLACK;
    gfx_state.textsize = 1;
    gfx_state.wrap = true;
}

void gfx_drawPixel(int16_t x, int16_t y, uint16_t color) {
    if ((x < 0) || (x >= gfx_state.width) || (y < 0) || (y >= gfx_state.height))
        return;
    
    // SSD1306 is organized in pages (8 pixels high)
    uint16_t page = y / 8;
    uint8_t bit = y % 8;
    uint16_t index = page * gfx_state.width + x;
    
    switch (color) {
        case GFX_WHITE:
            gfx_state.buffer[index] |= (1 << bit);
            break;
        case GFX_BLACK:
            gfx_state.buffer[index] &= ~(1 << bit);
            break;
        case GFX_INVERSE:
            gfx_state.buffer[index] ^= (1 << bit);
            break;
    }
}

uint8_t gfx_getPixel(int16_t x, int16_t y) {
    if ((x < 0) || (x >= gfx_state.width) || (y < 0) || (y >= gfx_state.height))
        return 0;
    
    uint16_t page = y / 8;
    uint8_t bit = y % 8;
    uint16_t index = page * gfx_state.width + x;
    
    return (gfx_state.buffer[index] >> bit) & 1;
}

void gfx_clearDisplay(void) {
    memset(gfx_state.buffer, 0, (gfx_state.width * gfx_state.height / 8));
}

void gfx_fillDisplay(uint16_t color) {
    uint8_t fill_value = (color == GFX_WHITE) ? 0xFF : 0x00;
    memset(gfx_state.buffer, fill_value, (gfx_state.width * gfx_state.height / 8));
}

void gfx_drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t color) {
    for (int16_t i = 0; i < w; i++) {
        gfx_drawPixel(x + i, y, color);
    }
}

void gfx_drawFastVLine(int16_t x, int16_t y, int16_t h, uint16_t color) {
    for (int16_t i = 0; i < h; i++) {
        gfx_drawPixel(x, y + i, color);
    }
}

void gfx_drawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint16_t color) {
    int16_t dx = abs_int16(x1 - x0);
    int16_t dy = abs_int16(y1 - y0);
    int16_t sx = (x0 < x1) ? 1 : -1;
    int16_t sy = (y0 < y1) ? 1 : -1;
    int16_t err = dx - dy;
    
    while (true) {
        gfx_drawPixel(x0, y0, color);
        
        if ((x0 == x1) && (y0 == y1)) break;
        
        int16_t e2 = 2 * err;
        if (e2 > -dy) {
            err -= dy;
            x0 += sx;
        }
        if (e2 < dx) {
            err += dx;
            y0 += sy;
        }
    }
}

void gfx_drawRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) {
    gfx_drawFastHLine(x, y, w, color);
    gfx_drawFastHLine(x, y + h - 1, w, color);
    gfx_drawFastVLine(x, y, h, color);
    gfx_drawFastVLine(x + w - 1, y, h, color);
}

void gfx_fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) {
    for (int16_t i = y; i < y + h; i++) {
        gfx_drawFastHLine(x, i, w, color);
    }
}

void gfx_drawCircle(int16_t x0, int16_t y0, int16_t r, uint16_t color) {
    int16_t x = r;
    int16_t y = 0;
    int16_t err = 0;

    while (x >= y) {
        gfx_drawPixel(x0 + x, y0 + y, color);
        gfx_drawPixel(x0 + y, y0 + x, color);
        gfx_drawPixel(x0 - y, y0 + x, color);
        gfx_drawPixel(x0 - x, y0 + y, color);
        gfx_drawPixel(x0 - x, y0 - y, color);
        gfx_drawPixel(x0 - y, y0 - x, color);
        gfx_drawPixel(x0 + y, y0 - x, color);
        gfx_drawPixel(x0 + x, y0 - y, color);

        if (err <= 0) {
            y += 1;
            err += 2*y + 1;
        }
        if (err > 0) {
            x -= 1;
            err -= 2*x + 1;
        }
    }
}

void gfx_fillCircle(int16_t x0, int16_t y0, int16_t r, uint16_t color) {
    gfx_drawFastVLine(x0, y0 - r, 2 * r + 1, color);
    
    int16_t x = 1;
    int16_t y = r;
    int16_t p = 1 - r;
    
    while (x <= y) {
        gfx_drawFastVLine(x0 + x, y0 - y, 2 * y + 1, color);
        gfx_drawFastVLine(x0 - x, y0 - y, 2 * y + 1, color);
        gfx_drawFastVLine(x0 + y, y0 - x, 2 * x + 1, color);
        gfx_drawFastVLine(x0 - y, y0 - x, 2 * x + 1, color);
        
        if (p < 0) {
            p += 2 * x + 1;
        } else {
            y--;
            p += 2 * (x - y) + 1;
        }
        x++;
    }
}

void gfx_drawChar(int16_t x, int16_t y, unsigned char c, uint16_t color, uint16_t bg, uint8_t size) {
    if (c < 32 || c > 127) c = 32;
    
    const uint8_t* char_data = &font5x8[(c - 32) * 5];
    
    for (int8_t i = 0; i < 5; i++) {
        uint8_t line = char_data[i];
        for (int8_t j = 0; j < 8; j++, line >>= 1) {
            if (line & 1) {
                if (size == 1) {
                    gfx_drawPixel(x + i, y + j, color);
                } else {
                    gfx_fillRect(x + i * size, y + j * size, size, size, color);
                }
            } else if (bg != color) {
                if (size == 1) {
                    gfx_drawPixel(x + i, y + j, bg);
                } else {
                    gfx_fillRect(x + i * size, y + j * size, size, size, bg);
                }
            }
        }
    }
}

void gfx_setCursor(int16_t x, int16_t y) {
    gfx_state.cursor_x = x;
    gfx_state.cursor_y = y;
}

void gfx_setTextSize(uint8_t s) {
    gfx_state.textsize = (s > 0) ? s : 1;
}

void gfx_setTextColor(uint16_t color) {
    gfx_state.textcolor = gfx_state.textbgcolor = color;
}

void gfx_setTextColorBg(uint16_t fg, uint16_t bg) {
    gfx_state.textcolor = fg;
    gfx_state.textbgcolor = bg;
}

void gfx_setTextWrap(bool wrap) {
    gfx_state.wrap = wrap;
}

void gfx_print(const char* str) {
    if (!str) return;
    
    while (*str) {
        if (*str == '\n') {
            gfx_state.cursor_x = 0;
            gfx_state.cursor_y += gfx_state.textsize * 8;
        } else if (*str == '\r') {
            gfx_state.cursor_x = 0;
        } else {
            gfx_drawChar(gfx_state.cursor_x, gfx_state.cursor_y, *str, 
                        gfx_state.textcolor, gfx_state.textbgcolor, gfx_state.textsize);
            gfx_state.cursor_x += gfx_state.textsize * 6;
            if (gfx_state.wrap && (gfx_state.cursor_x > (gfx_state.width - gfx_state.textsize * 6))) {
                gfx_state.cursor_x = 0;
                gfx_state.cursor_y += gfx_state.textsize * 8;
            }
        }
        str++;
    }
}

void gfx_println(const char* str) {
    gfx_print(str);
    gfx_state.cursor_x = 0;
    gfx_state.cursor_y += gfx_state.textsize * 8;
}

void gfx_printNumber(int32_t num) {
    char buffer[12];
    snprintf(buffer, sizeof(buffer), "%ld", (long)num);
    gfx_print(buffer);
}

uint16_t gfx_width(void) {
    return gfx_state.width;
}

uint16_t gfx_height(void) {
    return gfx_state.height;
}

uint8_t* gfx_getBuffer(void) {
    return gfx_state.buffer;
}
