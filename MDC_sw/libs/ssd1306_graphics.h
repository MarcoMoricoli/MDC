#ifndef SSD1306_GRAPHICS_H
#define SSD1306_GRAPHICS_H

#include <stdint.h>
#include <stdbool.h>
#include "ssd1306_driver.h"

// Graphics colors (for monochrome display)
#define GFX_WHITE   1
#define GFX_BLACK   0
#define GFX_INVERSE 2

// Arduino-compatible color constants
#define SSD1306_BLACK   0 
#define SSD1306_WHITE   1
#define SSD1306_INVERSE 2

// Font definitions
#define FONT_WIDTH  5
#define FONT_HEIGHT 8
#define FONT_SPACING 1

// Display dimensions
#define GFX_WIDTH  128
#define GFX_HEIGHT 64

// ===== CORE GRAPHICS PRIMITIVES =====

/*
 * Initialize graphics system
 * Must be called before using any graphics functions
 */
void gfx_init(uint8_t* buffer, uint16_t width, uint16_t height);

/*
 * Set a single pixel
 * Fast optimized version with bounds checking
 */
void gfx_drawPixel(int16_t x, int16_t y, uint16_t color);

/*
 * Get pixel state (for collision detection, etc.)
 */
uint8_t gfx_getPixel(int16_t x, int16_t y);

/*
 * Clear entire display buffer (optimized)
 */
void gfx_clearDisplay(void);

/*
 * Fill entire display with color
 */
void gfx_fillDisplay(uint16_t color);

// ===== OPTIMIZED LINE DRAWING =====

/*
 * Fast horizontal line (optimized for SSD1306 page structure)
 */
void gfx_drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t color);

/*
 * Fast vertical line (optimized for SSD1306 page structure)
 */
void gfx_drawFastVLine(int16_t x, int16_t y, int16_t h, uint16_t color);

/*
 * General line drawing (Bresenham algorithm)
 */
void gfx_drawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint16_t color);

// ===== RECTANGLE FUNCTIONS =====

/*
 * Rectangle outline
 */
void gfx_drawRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color);

/*
 * Filled rectangle (optimized)
 */
void gfx_fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color);

/*
 * Rounded rectangle outline
 */
void gfx_drawRoundRect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, uint16_t color);

/*
 * Filled rounded rectangle
 */
void gfx_fillRoundRect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, uint16_t color);

// ===== CIRCLE FUNCTIONS =====

/*
 * Circle outline
 */
void gfx_drawCircle(int16_t x0, int16_t y0, int16_t r, uint16_t color);

/*
 * Filled circle
 */
void gfx_fillCircle(int16_t x0, int16_t y0, int16_t r, uint16_t color);

/*
 * Circle quadrant helper (for rounded rectangles)
 */
void gfx_drawCircleHelper(int16_t x0, int16_t y0, int16_t r, uint8_t corners, uint16_t color);

/*
 * Filled circle quadrant helper
 */
void gfx_fillCircleHelper(int16_t x0, int16_t y0, int16_t r, uint8_t corners, int16_t delta, uint16_t color);

// ===== TRIANGLE FUNCTIONS =====

/*
 * Triangle outline
 */
void gfx_drawTriangle(int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, uint16_t color);

/*
 * Filled triangle
 */
void gfx_fillTriangle(int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, uint16_t color);

// ===== TEXT RENDERING =====

/*
 * Draw a single character
 */
void gfx_drawChar(int16_t x, int16_t y, unsigned char c, uint16_t color, uint16_t bg, uint8_t size);

/*
 * Set text cursor position
 */
void gfx_setCursor(int16_t x, int16_t y);

/*
 * Set text size (1=normal, 2=double, etc.)
 */
void gfx_setTextSize(uint8_t s);

/*
 * Set text color (foreground only)
 */
void gfx_setTextColor(uint16_t color);

/*
 * Set text color (foreground and background)
 */
void gfx_setTextColorBg(uint16_t fg, uint16_t bg);

/*
 * Set text wrap mode
 */
void gfx_setTextWrap(bool wrap);

/*
 * Print a string at current cursor
 */
void gfx_print(const char* str);

/*
 * Print a string with newline
 */
void gfx_println(const char* str);

/*
 * Print a number
 */
void gfx_printNumber(int32_t num);

/*
 * Print a floating point number
 */
void gfx_printFloat(float num, uint8_t decimals);

// ===== BITMAP FUNCTIONS =====

/*
 * Draw bitmap from PROGMEM
 */
void gfx_drawBitmap(int16_t x, int16_t y, const uint8_t bitmap[], int16_t w, int16_t h, uint16_t color);

/*
 * Draw XBM bitmap
 */
void gfx_drawXBitmap(int16_t x, int16_t y, const uint8_t bitmap[], int16_t w, int16_t h, uint16_t color);

// ===== ADVANCED GRAPHICS =====

/*
 * Scroll display content
 */
void gfx_scrollDisplay(int16_t dx, int16_t dy);

/*
 * Invert display colors
 */
void gfx_invertDisplay(bool invert);

/*
 * Dim display
 */
void gfx_dimDisplay(bool dim);

/*
 * Get text bounds for string (for centering, etc.)
 */
void gfx_getTextBounds(const char* str, int16_t x, int16_t y, int16_t* x1, int16_t* y1, uint16_t* w, uint16_t* h);

// ===== UTILITY FUNCTIONS =====

/*
 * Get display width
 */
uint16_t gfx_width(void);

/*
 * Get display height
 */
uint16_t gfx_height(void);

/*
 * Get buffer pointer
 */
uint8_t* gfx_getBuffer(void);

// ===== ARDUINO-COMPATIBLE WRAPPER FUNCTIONS REMOVED =====
// Use gfx_* functions instead for better performance and smaller code

#endif // SSD1306_GRAPHICS_H
