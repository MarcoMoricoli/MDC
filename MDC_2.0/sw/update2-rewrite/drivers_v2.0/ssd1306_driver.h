#ifndef SSD1306_DRIVER_H
#define SSD1306_DRIVER_H

#include <stdint.h>
#include <stdbool.h>

// Display size constants 
#define SSD1306_WIDTH 128
#define SSD1306_HEIGHT 64
#define SSD1306_PAGES (SSD1306_HEIGHT / 8)
#define SSD1306_BUFFER_SIZE (SSD1306_WIDTH * SSD1306_PAGES)

// I2C address
#define SSD1306_I2C_ADDRESS 0x3D

// VCC state
#define SSD1306_SWITCHCAPVCC 0x02
#define SSD1306_EXTERNALVCC  0x01

// SSD1306 Commands
#define SSD1306_MEMORYMODE          0x20
#define SSD1306_COLUMNADDR          0x21
#define SSD1306_PAGEADDR            0x22
#define SSD1306_SETCONTRAST         0x81
#define SSD1306_CHARGEPUMP          0x8D
#define SSD1306_SEGREMAP            0xA0
#define SSD1306_DISPLAYALLON_RESUME 0xA4
#define SSD1306_DISPLAYALLON        0xA5
#define SSD1306_NORMALDISPLAY       0xA6
#define SSD1306_INVERTDISPLAY       0xA7
#define SSD1306_SETMULTIPLEX        0xA8
#define SSD1306_DISPLAYOFF          0xAE
#define SSD1306_DISPLAYON           0xAF
#define SSD1306_COMSCANINC          0xC0
#define SSD1306_COMSCANDEC          0xC8
#define SSD1306_SETDISPLAYOFFSET    0xD3
#define SSD1306_SETDISPLAYCLOCKDIV  0xD5
#define SSD1306_SETPRECHARGE        0xD9
#define SSD1306_SETCOMPINS          0xDA
#define SSD1306_SETVCOMDETECT       0xDB
#define SSD1306_SETLOWCOLUMN        0x00
#define SSD1306_SETHIGHCOLUMN       0x10
#define SSD1306_SETSTARTLINE        0x40
#define SSD1306_ACTIVATE_SCROLL     0x2F
#define SSD1306_DEACTIVATE_SCROLL   0x2E
#define SSD1306_SET_VERTICAL_SCROLL_AREA 0xA3
#define SSD1306_RIGHT_HORIZONTAL_SCROLL 0x26
#define SSD1306_LEFT_HORIZONTAL_SCROLL  0x27
#define SSD1306_VERTICAL_AND_RIGHT_HORIZONTAL_SCROLL 0x29
#define SSD1306_VERTICAL_AND_LEFT_HORIZONTAL_SCROLL  0x2A

// ===== PERFORMANCE TUNING CONSTANTS =====
// Configurazione SINGLE TRANSACTION - modalità testata funzionante

// I2C Transaction Timing (valori testati che funzionavano)
#define SSD1306_WAIT_TIMEOUT_MS     20      // Timeout per operazioni I2C
#define SSD1306_WAIT_INTERVAL_BYTES 26      // Intervallo di attesa ogni N bytes  
#define SSD1306_SETUP_DELAY_US      24000   // Delay dopo setup comandi

// MODALITÀ OPERATIVA - SOLO SINGLE TRANSACTION
#define SSD1306_USE_SINGLE_TRANSACTION  1   // Modalità che funzionava
#define SSD1306_USE_FAST_MODE_400KHZ    1   // I2C a 400kHz

// Debug control
#define SSD1306_ENABLE_DEBUG        1       // Debug abilitato per diagnostica

// Result type
typedef enum {
    SSD1306_SUCCESS = 0,
    SSD1306_ERROR_I2C_INIT = -1,
    SSD1306_ERROR_I2C_COMM = -2,
    SSD1306_ERROR_NOT_INITIALIZED = -3
} ssd1306_result_t;

// Function declarations - SOLO CONTROLLO HARDWARE
ssd1306_result_t ssd1306_init_shared(volatile void* axi_base);
ssd1306_result_t ssd1306_begin(uint8_t vccstate, uint8_t i2caddr);
ssd1306_result_t ssd1306_display(void);
ssd1306_result_t ssd1306_displayPartial(uint8_t start_page, uint8_t end_page, uint8_t start_col, uint8_t end_col);
ssd1306_result_t ssd1306_displayRegion(int16_t x, int16_t y, int16_t width, int16_t height);
ssd1306_result_t ssd1306_displayLine(int16_t y);
void ssd1306_invertDisplay(bool invert);
void ssd1306_setContrast(uint8_t contrast);
int16_t ssd1306_width(void);
int16_t ssd1306_height(void);
ssd1306_result_t ssd1306_command(uint8_t cmd);
ssd1306_result_t ssd1306_commandList(const uint8_t* commands, uint8_t count);
// Hardware management functions
ssd1306_result_t ssd1306_init_hardware(void);
void ssd1306_cleanup_hardware(void);
ssd1306_result_t ssd1306_sendBuffer(void);

// Debug and utility functions
uint8_t* ssd1306_getBuffer(void);
void ssd1306_dumpRegisters(void);
void ssd1306_setDebugMode(bool enable_debug, bool enable_i2c_debug, bool enable_hw_debug);
const char* ssd1306_getErrorString(ssd1306_result_t error);
void ssd1306_setI2CAddress(uint8_t addr);
uint8_t ssd1306_getI2CAddress(void);

#endif
