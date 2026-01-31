/*
 * SSD1306 OLED Display Driver Implementation
 * Arduino Adafruit-compatible API for DE10-Nano
 * Hardware: SSD1306 128x64 STEMMA QT I2C Display + Altera Avalon I2C Master
 */

#include "ssd1306_driver.h"
#include "hps_0.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <stdbool.h>

// Include HAL for proper I2C configuration (faster than manual register access)
#ifdef SSD1306_USE_FAST_MODE_400KHZ
// Note: We would include altera_avalon_i2c.h here, but for now we'll configure manually
#endif

// ===== HARDWARE CONFIGURATION =====
#define HW_REGS_BASE          HPS_AXI_BRIDGE_BASE  // 0xC0000000 from hps_0.h (normal bridge)
#define HW_REGS_SPAN          HPS_AXI_BRIDGE_SPAN  // 0x40000000 from hps_0.h  
#define I2C_BASE_OFFSET       I2C_1_BASE           // 0x9000 from hps_0.h (I2C_1)

// Altera Avalon I2C Registers (from altera_avalon_i2c_regs.h)
#define ALT_AVALON_I2C_TFR_CMD_REG    0
#define ALT_AVALON_I2C_RX_DATA_REG    1
#define ALT_AVALON_I2C_CTRL_REG       2
#define ALT_AVALON_I2C_ISER_REG       3
#define ALT_AVALON_I2C_ISR_REG        4
#define ALT_AVALON_I2C_STATUS_REG     5

// Transfer Command Register bits
#define ALT_AVALON_I2C_TFR_CMD_STA_MSK    (1 << 9)   // START condition
#define ALT_AVALON_I2C_TFR_CMD_STO_MSK    (1 << 8)   // STOP condition
#define ALT_AVALON_I2C_TFR_CMD_AD_OFST    1           // Address field offset
#define ALT_AVALON_I2C_TFR_CMD_RW_D_MSK   (1 << 0)   // R/W bit

// Control Register bits
#define ALT_AVALON_I2C_CTRL_EN_MSK        (1 << 0)   // Enable I2C

// ISR bits
#define ALT_AVALON_I2C_ISR_NACK_DET_MSK   (1 << 2)   // NACK detected
#define ALT_AVALON_I2C_ISR_TX_READY_MSK   (1 << 0)   // TX ready

// Status Register bits
#define ALT_AVALON_I2C_STATUS_BUSY_MSK    (1 << 0)   // I2C busy

// Debug macros - Controlled by header constant for maximum speed
#if SSD1306_ENABLE_DEBUG
    #define DEBUG_PRINT(fmt, ...) printf("[SSD1306-DBG] " fmt, ##__VA_ARGS__)
    #define ERROR_PRINT(fmt, ...) printf("[SSD1306-ERR] " fmt, ##__VA_ARGS__)
    #define I2C_DEBUG_PRINT(fmt, ...) printf("[I2C-DBG] " fmt, ##__VA_ARGS__)
    #define HW_DEBUG_PRINT(fmt, ...) printf("[HW-DBG] " fmt, ##__VA_ARGS__)
#else
    #define DEBUG_PRINT(fmt, ...) do {} while(0)
    #define ERROR_PRINT(fmt, ...) do {} while(0)
    #define I2C_DEBUG_PRINT(fmt, ...) do {} while(0)
    #define HW_DEBUG_PRINT(fmt, ...) do {} while(0)
#endif

// Enhanced debugging flags
static bool debug_enabled = true;
static bool i2c_debug_enabled = true;
static bool hw_debug_enabled = true;

// ===== GLOBAL VARIABLES =====
static volatile uint32_t *i2c_base = NULL;
static uint8_t display_buffer[SSD1306_BUFFER_SIZE];
static int16_t cursor_x = 0, cursor_y = 0;
static uint8_t text_size = 1;
static uint16_t text_color = 1;  // 1 = white pixel
static bool initialized = false;
static bool display_setup_done = false;  // Track if display addressing is already configured
uint8_t i2c_address = SSD1306_I2C_ADDRESS;  // Make this global for testing

// Shared memory support
static bool use_shared_mapping = false;
static volatile void* shared_axi_base = NULL;

// FIXED: Add direct mapping variables for working approach
static void* direct_virtual_base = NULL;
static int direct_fd = -1;

// Forward declaration
static ssd1306_result_t ssd1306_init_i2c_controller(void);

// Helper macros
#define I2C_WRITE_REG(reg, val) (i2c_base[reg] = (val))
#define I2C_READ_REG(reg) (i2c_base[reg])

// ===== 5x7 FONT DATA =====
static const uint8_t font5x7[][5] = {
    {0x00, 0x00, 0x00, 0x00, 0x00}, // ' ' (space)
    {0x00, 0x00, 0x5F, 0x00, 0x00}, // '!'
    {0x00, 0x07, 0x00, 0x07, 0x00}, // '"'
    {0x14, 0x7F, 0x14, 0x7F, 0x14}, // '#'
    {0x24, 0x2A, 0x7F, 0x2A, 0x12}, // '$'
    {0x23, 0x13, 0x08, 0x64, 0x62}, // '%'
    {0x36, 0x49, 0x55, 0x22, 0x50}, // '&'
    {0x00, 0x05, 0x03, 0x00, 0x00}, // '''
    {0x00, 0x1C, 0x22, 0x41, 0x00}, // '('
    {0x00, 0x41, 0x22, 0x1C, 0x00}, // ')'
    {0x08, 0x2A, 0x1C, 0x2A, 0x08}, // '*'
    {0x08, 0x08, 0x3E, 0x08, 0x08}, // '+'
    {0x00, 0x50, 0x30, 0x00, 0x00}, // ','
    {0x08, 0x08, 0x08, 0x08, 0x08}, // '-'
    {0x00, 0x60, 0x60, 0x00, 0x00}, // '.'
    {0x20, 0x10, 0x08, 0x04, 0x02}, // '/'
    {0x3E, 0x51, 0x49, 0x45, 0x3E}, // '0'
    {0x00, 0x42, 0x7F, 0x40, 0x00}, // '1'
    {0x42, 0x61, 0x51, 0x49, 0x46}, // '2'
    {0x21, 0x41, 0x45, 0x4B, 0x31}, // '3'
    {0x18, 0x14, 0x12, 0x7F, 0x10}, // '4'
    {0x27, 0x45, 0x45, 0x45, 0x39}, // '5'
    {0x3C, 0x4A, 0x49, 0x49, 0x30}, // '6'
    {0x01, 0x71, 0x09, 0x05, 0x03}, // '7'
    {0x36, 0x49, 0x49, 0x49, 0x36}, // '8'
    {0x06, 0x49, 0x49, 0x29, 0x1E}, // '9'
    {0x00, 0x36, 0x36, 0x00, 0x00}, // ':'
    {0x00, 0x56, 0x36, 0x00, 0x00}, // ';'
    {0x00, 0x08, 0x14, 0x22, 0x41}, // '<'
    {0x14, 0x14, 0x14, 0x14, 0x14}, // '='
    {0x41, 0x22, 0x14, 0x08, 0x00}, // '>'
    {0x02, 0x01, 0x51, 0x09, 0x06}, // '?'
    {0x32, 0x49, 0x79, 0x41, 0x3E}, // '@'
    {0x7E, 0x11, 0x11, 0x11, 0x7E}, // 'A'
    {0x7F, 0x49, 0x49, 0x49, 0x36}, // 'B'
    {0x3E, 0x41, 0x41, 0x41, 0x22}, // 'C'
    {0x7F, 0x41, 0x41, 0x22, 0x1C}, // 'D'
    {0x7F, 0x49, 0x49, 0x49, 0x41}, // 'E'
    {0x7F, 0x09, 0x09, 0x01, 0x01}, // 'F'
    {0x3E, 0x41, 0x41, 0x51, 0x32}, // 'G'
    {0x7F, 0x08, 0x08, 0x08, 0x7F}, // 'H'
    {0x00, 0x41, 0x7F, 0x41, 0x00}, // 'I'
    {0x20, 0x40, 0x41, 0x3F, 0x01}, // 'J'
    {0x7F, 0x08, 0x14, 0x22, 0x41}, // 'K'
    {0x7F, 0x40, 0x40, 0x40, 0x40}, // 'L'
    {0x7F, 0x02, 0x04, 0x02, 0x7F}, // 'M'
    {0x7F, 0x04, 0x08, 0x10, 0x7F}, // 'N'
    {0x3E, 0x41, 0x41, 0x41, 0x3E}, // 'O'
    {0x7F, 0x09, 0x09, 0x09, 0x06}, // 'P'
    {0x3E, 0x41, 0x51, 0x21, 0x5E}, // 'Q'
    {0x7F, 0x09, 0x19, 0x29, 0x46}, // 'R'
    {0x46, 0x49, 0x49, 0x49, 0x31}, // 'S'
    {0x01, 0x01, 0x7F, 0x01, 0x01}, // 'T'
    {0x3F, 0x40, 0x40, 0x40, 0x3F}, // 'U'
    {0x1F, 0x20, 0x40, 0x20, 0x1F}, // 'V'
    {0x7F, 0x20, 0x18, 0x20, 0x7F}, // 'W'
    {0x63, 0x14, 0x08, 0x14, 0x63}, // 'X'
    {0x03, 0x04, 0x78, 0x04, 0x03}, // 'Y'
    {0x61, 0x51, 0x49, 0x45, 0x43}, // 'Z'
};

// ===== LOW-LEVEL I2C FUNCTIONS =====

/*
 * Wait for I2C TX ready with Arduino-like efficiency
 */
static ssd1306_result_t i2c_wait_tx_ready(int timeout_ms) {
    int count = timeout_ms * 1000;
    uint32_t isr_val;
    
    // FIXED: Più conservativo e deterministico
    // Il problema era il timing troppo ottimistico
    
    // Primo check immediato
    isr_val = I2C_READ_REG(ALT_AVALON_I2C_ISR_REG);
    
    // Quick path: se ready immediatamente
    if (isr_val & ALT_AVALON_I2C_ISR_TX_READY_MSK) {
        return SSD1306_SUCCESS;
    }
    
    // Check per NACK immediato
    if (isr_val & ALT_AVALON_I2C_ISR_NACK_DET_MSK) {
        if (i2c_debug_enabled) {
            I2C_DEBUG_PRINT("NACK detected immediately! ISR=0x%08X\n", isr_val);
        }
        I2C_WRITE_REG(ALT_AVALON_I2C_ISR_REG, ALT_AVALON_I2C_ISR_NACK_DET_MSK);
        return SSD1306_ERROR_I2C_COMM;
    }
    
    // Loop di attesa più deterministico
    while (count-- > 0) {
        isr_val = I2C_READ_REG(ALT_AVALON_I2C_ISR_REG);
        
        // Check NACK prima di tutto
        if (isr_val & ALT_AVALON_I2C_ISR_NACK_DET_MSK) {
            if (i2c_debug_enabled) {
                I2C_DEBUG_PRINT("NACK during wait! ISR=0x%08X\n", isr_val);
            }
            I2C_WRITE_REG(ALT_AVALON_I2C_ISR_REG, ALT_AVALON_I2C_ISR_NACK_DET_MSK);
            return SSD1306_ERROR_I2C_COMM;
        }
        
        // Check TX ready
        if (isr_val & ALT_AVALON_I2C_ISR_TX_READY_MSK) {
            return SSD1306_SUCCESS;
        }
        
        // FIXED: Wait pattern più conservativo e deterministico
        // Invece di busy wait variabile, usiamo delay fisso piccolo
        if (count > (timeout_ms * 500)) {
            // Prima metà: delay minimo per operazioni veloci
            continue; // No delay per i primi 50% dei tentativi
        } else {
            // Seconda metà: delay deterministico
            usleep(2); // 2μs fisso - più stabile del previous pattern
        }
    }
    
    ERROR_PRINT("I2C TX timeout after %dms, final ISR=0x%08X\n", timeout_ms, isr_val);
    return SSD1306_ERROR_I2C_COMM;
}

/*
 * Send single byte over I2C (command or data)
 */
static ssd1306_result_t i2c_send_byte(uint8_t control_byte, uint8_t data_byte) {
    // Clear any previous interrupts
    I2C_WRITE_REG(ALT_AVALON_I2C_ISR_REG, 0xFFFFFFFF);
    
    // Send: START + Address + STOP + Control Byte
    uint32_t cmd1 = ALT_AVALON_I2C_TFR_CMD_STA_MSK | 
                    ALT_AVALON_I2C_TFR_CMD_STO_MSK |
                    (i2c_address << ALT_AVALON_I2C_TFR_CMD_AD_OFST) |
                    control_byte;
    
    I2C_WRITE_REG(ALT_AVALON_I2C_TFR_CMD_REG, cmd1);
    
    if (i2c_wait_tx_ready(50) != SSD1306_SUCCESS) {
        return SSD1306_ERROR_I2C_COMM;
    }
    
    // Send data byte
    uint32_t cmd2 = data_byte;
    I2C_WRITE_REG(ALT_AVALON_I2C_TFR_CMD_REG, cmd2);
    
    return i2c_wait_tx_ready(50);
}

/*
 * Send command with retry logic for NACK recovery
 */
static ssd1306_result_t ssd1306_command_with_retry(uint8_t cmd) {
    for (int retry = 0; retry < 3; retry++) {
        ssd1306_result_t result = ssd1306_command(cmd);
        if (result == SSD1306_SUCCESS) {
            return result;
        }
        
        // I2C controller reset on error
        if (retry < 2) {
            HW_DEBUG_PRINT("Retry %d for command 0x%02X - resetting I2C controller\n", retry + 1, cmd);
            I2C_WRITE_REG(ALT_AVALON_I2C_CTRL_REG, 0);
            usleep(1000);
            I2C_WRITE_REG(ALT_AVALON_I2C_ISR_REG, 0xFF);
            usleep(1000); 
            I2C_WRITE_REG(ALT_AVALON_I2C_CTRL_REG, ALT_AVALON_I2C_CTRL_EN_MSK);
            usleep(5000); // More time for recovery
        }
    }
    
    return SSD1306_ERROR_I2C_COMM;
}

/*
 * Send command to SSD1306 (Adafruit-compatible transaction with debugging)
 */
ssd1306_result_t ssd1306_command(uint8_t cmd) {
    if (i2c_debug_enabled) {
        I2C_DEBUG_PRINT("Sending command 0x%02X to address 0x%02X\n", cmd, i2c_address);
    }
    
    // Clear any previous interrupts
    I2C_WRITE_REG(ALT_AVALON_I2C_ISR_REG, 0xFFFFFFFF);
    
    // Phase 1: START + Address (7-bit shifted left + write bit = 0)
    uint32_t address_cmd = ALT_AVALON_I2C_TFR_CMD_STA_MSK | 
                          ((i2c_address << 1) | 0);  // 0x3D << 1 = 0x7A + write(0) = 0x7A
    
    if (i2c_debug_enabled) {
        I2C_DEBUG_PRINT("Phase 1: Sending address 0x%02X (0x%02X<<1|0)\n", 
                        (i2c_address << 1), i2c_address);
    }
    
    I2C_WRITE_REG(ALT_AVALON_I2C_TFR_CMD_REG, address_cmd);
    
    ssd1306_result_t result = i2c_wait_tx_ready(50);
    if (result != SSD1306_SUCCESS) {
        ERROR_PRINT("Address phase failed for cmd 0x%02X\n", cmd);
        return result;
    }
    
    // Phase 2: Control byte Co=0, D/C=0 (command mode)
    if (i2c_debug_enabled) {
        I2C_DEBUG_PRINT("Phase 2: Sending control byte 0x00 (command mode)\n");
    }
    
    I2C_WRITE_REG(ALT_AVALON_I2C_TFR_CMD_REG, 0x00);
    
    result = i2c_wait_tx_ready(50);
    if (result != SSD1306_SUCCESS) {
        ERROR_PRINT("Control byte phase failed for cmd 0x%02X\n", cmd);
        return result;
    }
    
    // Phase 3: Command byte with STOP
    if (i2c_debug_enabled) {
        I2C_DEBUG_PRINT("Phase 3: Sending command byte 0x%02X with STOP\n", cmd);
    }
    
    uint32_t cmd_with_stop = ALT_AVALON_I2C_TFR_CMD_STO_MSK | cmd;
    I2C_WRITE_REG(ALT_AVALON_I2C_TFR_CMD_REG, cmd_with_stop);
    
    result = i2c_wait_tx_ready(50);
    if (result == SSD1306_SUCCESS && i2c_debug_enabled) {
        I2C_DEBUG_PRINT("Command 0x%02X sent successfully!\n", cmd);
    }
    
    return result;
}

/*
 * Send multiple commands in a single I2C transaction (Adafruit-compatible)
 * This is the KEY function that was missing!
 */
ssd1306_result_t ssd1306_commandList(const uint8_t* commands, uint8_t count) {
    if (i2c_debug_enabled) {
        I2C_DEBUG_PRINT("Sending command list (%d commands) to address 0x%02X\n", count, i2c_address);
    }
    
    // Clear any previous interrupts
    I2C_WRITE_REG(ALT_AVALON_I2C_ISR_REG, 0xFFFFFFFF);
    
    // Phase 1: START + Address
    uint32_t address_cmd = ALT_AVALON_I2C_TFR_CMD_STA_MSK | 
                          ((i2c_address << 1) | 0);
    
    if (i2c_debug_enabled) {
        I2C_DEBUG_PRINT("Starting batch transaction with address 0x%02X\n", (i2c_address << 1));
    }
    
    I2C_WRITE_REG(ALT_AVALON_I2C_TFR_CMD_REG, address_cmd);
    
    ssd1306_result_t result = i2c_wait_tx_ready(50);
    if (result != SSD1306_SUCCESS) {
        ERROR_PRINT("Address phase failed for command list\n");
        return result;
    }
    
    // Phase 2: Control byte Co=0, D/C=0 (command mode)
    if (i2c_debug_enabled) {
        I2C_DEBUG_PRINT("Sending control byte 0x00 for batch\n");
    }
    
    I2C_WRITE_REG(ALT_AVALON_I2C_TFR_CMD_REG, 0x00);
    
    result = i2c_wait_tx_ready(50);
    if (result != SSD1306_SUCCESS) {
        ERROR_PRINT("Control byte phase failed for command list\n");
        return result;
    }
    
    // Phase 3: Send all commands in sequence (without STOP until the last one)
    for (uint8_t i = 0; i < count; i++) {
        uint8_t cmd = commands[i];
        
        if (i2c_debug_enabled) {
            I2C_DEBUG_PRINT("  Batch cmd %d: 0x%02X%s\n", i+1, cmd, 
                           (i == count-1) ? " (with STOP)" : "");
        }
        
        // Last command gets STOP, others don't
        uint32_t cmd_data = (i == count-1) ? 
                           (ALT_AVALON_I2C_TFR_CMD_STO_MSK | cmd) : cmd;
        
        I2C_WRITE_REG(ALT_AVALON_I2C_TFR_CMD_REG, cmd_data);
        
        result = i2c_wait_tx_ready(50);
        if (result != SSD1306_SUCCESS) {
            ERROR_PRINT("Failed at batch command %d (0x%02X)\n", i+1, cmd);
            return result;
        }
    }
    
    if (i2c_debug_enabled) {
        I2C_DEBUG_PRINT("Command list sent successfully! ✅\n");
    }
    
    return SSD1306_SUCCESS;
}

/*
 * Send data to SSD1306 (Arduino-compatible transaction)
 */
static ssd1306_result_t ssd1306_data(uint8_t data) {
    // Clear any previous interrupts
    I2C_WRITE_REG(ALT_AVALON_I2C_ISR_REG, 0xFFFFFFFF);
    
    // Start I2C transaction: address (7-bit shifted left + write bit)
    uint32_t address_cmd = ALT_AVALON_I2C_TFR_CMD_STA_MSK | 
                          ((i2c_address << 1) | 0);  // 7-bit address shifted + write bit
    
    I2C_WRITE_REG(ALT_AVALON_I2C_TFR_CMD_REG, address_cmd);
    
    if (i2c_wait_tx_ready(50) != SSD1306_SUCCESS) {
        return SSD1306_ERROR_I2C_COMM;
    }
    
    // Send control byte: Co=0, D/C=1 (data)
    I2C_WRITE_REG(ALT_AVALON_I2C_TFR_CMD_REG, 0x40);
    
    if (i2c_wait_tx_ready(50) != SSD1306_SUCCESS) {
        return SSD1306_ERROR_I2C_COMM;
    }
    
    // Send data byte with STOP
    uint32_t data_with_stop = ALT_AVALON_I2C_TFR_CMD_STO_MSK | data;
    I2C_WRITE_REG(ALT_AVALON_I2C_TFR_CMD_REG, data_with_stop);
    
    return i2c_wait_tx_ready(50);
}

// ===== HARDWARE INITIALIZATION =====

/*
 * Initialize SSD1306 with shared memory mapping (for MDC system integration)
 */
ssd1306_result_t ssd1306_init_shared(volatile void* axi_base) {
    DEBUG_PRINT("Initializing SSD1306 with shared memory mapping...\n");
    
    if (axi_base == NULL) {
        ERROR_PRINT("Invalid shared AXI base pointer\n");
        return SSD1306_ERROR_I2C_INIT;
    }
    
    // Use shared memory mapping
    use_shared_mapping = true;
    shared_axi_base = axi_base;
    
    // Calculate I2C base from shared mapping (consistent with FDC2112)
    i2c_base = (volatile uint32_t*)((char*)axi_base + (I2C_BASE_OFFSET & HPS_AXI_BRIDGE_MASK));
    DEBUG_PRINT("✅ SSD1306 using SHARED memory mapping\n");
    DEBUG_PRINT("   • Shared AXI base: %p\n", axi_base);
    DEBUG_PRINT("   • I2C base: %p (I2C_1 offset 0x%X)\n", i2c_base, I2C_BASE_OFFSET);
    
    // Initialize I2C controller 
    return ssd1306_init_i2c_controller();
}

/*
 * Initialize I2C controller - WORKING SIMPLE APPROACH
 */
static ssd1306_result_t ssd1306_init_i2c_controller(void) {
    if (i2c_base == NULL) {
        ERROR_PRINT("I2C base not initialized\n");
        return SSD1306_ERROR_I2C_INIT;
    }
    
    HW_DEBUG_PRINT("=== I2C_1 Simple Controller Setup (working approach) ===\n");
    
    // Simple disable
    HW_DEBUG_PRINT("Disabling I2C controller...\n");
    I2C_WRITE_REG(ALT_AVALON_I2C_CTRL_REG, 0);
    
    // Clear all interrupts
    HW_DEBUG_PRINT("Clearing interrupt flags...\n");
    I2C_WRITE_REG(ALT_AVALON_I2C_ISR_REG, 0xFFFFFFFF);
    
    // Enable I2C controller
    HW_DEBUG_PRINT("Enabling I2C controller...\n");
    I2C_WRITE_REG(ALT_AVALON_I2C_CTRL_REG, ALT_AVALON_I2C_CTRL_EN_MSK);
    
    // Read back status (but DON'T fail on BUSY like working_graphs3)
    uint32_t ctrl_reg = I2C_READ_REG(ALT_AVALON_I2C_CTRL_REG);
    uint32_t status_reg = I2C_READ_REG(ALT_AVALON_I2C_STATUS_REG);
    uint32_t isr_reg = I2C_READ_REG(ALT_AVALON_I2C_ISR_REG);
    
    HW_DEBUG_PRINT("Post-init register status:\n");
    HW_DEBUG_PRINT("  CTRL: 0x%08X (expected: 0x%08X)\n", ctrl_reg, ALT_AVALON_I2C_CTRL_EN_MSK);
    HW_DEBUG_PRINT("  STATUS: 0x%08X (accepting ANY state)\n", status_reg);
    HW_DEBUG_PRINT("  ISR: 0x%08X\n", isr_reg);
    
    // WORKING APPROACH: Only check if controller is enabled, ignore BUSY state
    if (!(ctrl_reg & ALT_AVALON_I2C_CTRL_EN_MSK)) {
        ERROR_PRINT("Failed to enable I2C controller!\n");
        return SSD1306_ERROR_I2C_INIT;
    }
    
    HW_DEBUG_PRINT("✅ I2C controller initialized successfully (working approach)\n");
    return SSD1306_SUCCESS;
}

/*
 * Initialize hardware and memory mapping - WORKING VERSION
 */
ssd1306_result_t ssd1306_init_hardware(void) {
    DEBUG_PRINT("Initializing hardware with DIRECT mapping (working approach)...\n");
    
    if (use_shared_mapping) {
        DEBUG_PRINT("Using existing shared memory mapping\n");
        return ssd1306_init_i2c_controller();
    }
    
    // WORKING APPROACH: Direct memory mapping like working_graphs3
    DEBUG_PRINT("Opening /dev/mem for DIRECT I2C_1 access...\n");
    direct_fd = open("/dev/mem", O_RDWR | O_SYNC);
    if (direct_fd == -1) {
        ERROR_PRINT("Cannot open /dev/mem\n");
        return SSD1306_ERROR_I2C_INIT;
    }
    
    // Map hardware registers directly
    direct_virtual_base = mmap(NULL, HW_REGS_SPAN, PROT_READ | PROT_WRITE, 
                              MAP_SHARED, direct_fd, HW_REGS_BASE);
    
    if (direct_virtual_base == MAP_FAILED) {
        ERROR_PRINT("mmap failed\n");
        close(direct_fd);
        return SSD1306_ERROR_I2C_INIT;
    }
    
    // Get I2C base address (direct mapping - working approach)
    i2c_base = (volatile uint32_t*)((char*)direct_virtual_base + I2C_BASE_OFFSET);
    DEBUG_PRINT("✅ I2C_1 mapped DIRECTLY to %p (base=0x%X + offset=0x%X)\n", 
                i2c_base, HW_REGS_BASE, I2C_BASE_OFFSET);
    
    // WORKING APPROACH: Simple I2C initialization (like working_graphs3)
    HW_DEBUG_PRINT("=== Simple I2C_1 Controller Setup ===\n");
    
    // Simple disable
    HW_DEBUG_PRINT("Disabling I2C controller...\n");
    I2C_WRITE_REG(ALT_AVALON_I2C_CTRL_REG, 0);
    
    // Simple interrupt clear
    HW_DEBUG_PRINT("Clearing interrupt flags...\n");
    I2C_WRITE_REG(ALT_AVALON_I2C_ISR_REG, 0xFFFFFFFF);
    
    // Simple enable
    HW_DEBUG_PRINT("Enabling I2C controller...\n");
    I2C_WRITE_REG(ALT_AVALON_I2C_CTRL_REG, ALT_AVALON_I2C_CTRL_EN_MSK);
    
    // WORKING APPROACH: Minimal verification (accept busy state)
    uint32_t ctrl_reg = I2C_READ_REG(ALT_AVALON_I2C_CTRL_REG);
    uint32_t status_reg = I2C_READ_REG(ALT_AVALON_I2C_STATUS_REG);
    uint32_t isr_reg = I2C_READ_REG(ALT_AVALON_I2C_ISR_REG);
    
    HW_DEBUG_PRINT("Post-init register status:\n");
    HW_DEBUG_PRINT("  CTRL: 0x%08X (expected: 0x%08X)\n", ctrl_reg, ALT_AVALON_I2C_CTRL_EN_MSK);
    HW_DEBUG_PRINT("  STATUS: 0x%08X (accepting any state)\n", status_reg);
    HW_DEBUG_PRINT("  ISR: 0x%08X\n", isr_reg);
    
    if (!(ctrl_reg & ALT_AVALON_I2C_CTRL_EN_MSK)) {
        ERROR_PRINT("Failed to enable I2C controller!\n");
        return SSD1306_ERROR_I2C_INIT;
    }
    
    HW_DEBUG_PRINT("✅ I2C_1 controller initialized successfully (working approach)\n");
    return SSD1306_SUCCESS;
}

// ===== ARDUINO ADAFRUIT COMPATIBLE API =====

/*
 * Initialize SSD1306 display (Arduino: display.begin()) - Complete sequence as single command list
 */
ssd1306_result_t ssd1306_begin(uint8_t vccstate, uint8_t i2caddr) {
    DEBUG_PRINT("Begin SSD1306 initialization (vcc=%d, addr=0x%02X)\n", vccstate, i2caddr);
    
    // Set I2C address
    i2c_address = i2caddr;
    
    // FIXED: Initialize hardware with proper error handling
    ssd1306_result_t hw_result = ssd1306_init_hardware();
    if (hw_result != SSD1306_SUCCESS) {
        ERROR_PRINT("Hardware initialization failed: %s\n", ssd1306_getErrorString(hw_result));
        return hw_result;
    }
    
    // FIXED: Additional delay per stabilizzazione post-hardware init
    DEBUG_PRINT("Hardware ready - waiting for I2C stabilization...\n");
    usleep(100000); // 100ms extra per stabilizzazione I2C_1
    
    // Test I2C connectivity BEFORE sending init sequence
    DEBUG_PRINT("Testing I2C connectivity to SSD1306...\n");
    ssd1306_result_t test_result = ssd1306_command(SSD1306_DISPLAYOFF);
    if (test_result != SSD1306_SUCCESS) {
        ERROR_PRINT("I2C connectivity test failed - SSD1306 not responding\n");
        return test_result;
    }
    DEBUG_PRINT("✅ SSD1306 responding to I2C commands\n");
    
    // Additional settling time dopo test
    usleep(50000); // 50ms
    
    // Calculate parameters for 128x64 STEMMA QT display
    uint8_t com_pins = 0x12;  // 128x64 configuration
    uint8_t contrast = (vccstate == SSD1306_SWITCHCAPVCC) ? 0xCF : 0x9F;
    uint8_t precharge = (vccstate == SSD1306_SWITCHCAPVCC) ? 0xF1 : 0x22;
    uint8_t charge_pump_val = (vccstate == SSD1306_SWITCHCAPVCC) ? 0x14 : 0x10;
    
    // Complete initialization sequence as one large command list
    DEBUG_PRINT("Sending complete initialization sequence as single command batch...\n");
    
    const uint8_t complete_init_sequence[] = {
        // Phase 1: Basic setup
        SSD1306_DISPLAYOFF,         // 0xAE
        SSD1306_SETDISPLAYCLOCKDIV, // 0xD5  
        0x80,                       // suggested ratio 0x80
        SSD1306_SETMULTIPLEX,       // 0xA8
        SSD1306_HEIGHT - 1,         // 0x3F (63) for 128x64
        
        // Phase 2: Display configuration  
        SSD1306_SETDISPLAYOFFSET,   // 0xD3
        0x00,                       // no offset
        SSD1306_SETSTARTLINE | 0x0, // 0x40 line #0
        SSD1306_CHARGEPUMP,         // 0x8D
        charge_pump_val,            // 0x14 or 0x10
        
        // Phase 3: Memory and display configuration
        SSD1306_MEMORYMODE,         // 0x20
        0x00,                       // horizontal addressing mode
        SSD1306_SEGREMAP | 0x1,     // 0xA1 rotate segment mapper
        SSD1306_COMSCANDEC,         // 0xC8
        
        // Phase 4: COM pins and contrast
        SSD1306_SETCOMPINS,         // 0xDA
        com_pins,                   // 0x12 for 128x64
        SSD1306_SETCONTRAST,        // 0x81
        contrast,                   // 0xCF or 0x9F
        
        // Phase 5: Final configuration
        SSD1306_SETPRECHARGE,       // 0xD9
        precharge,                  // 0xF1 or 0x22
        SSD1306_SETVCOMDETECT,      // 0xDB
        0x40,                       // VCOM detect
        SSD1306_DISPLAYALLON_RESUME, // 0xA4
        SSD1306_NORMALDISPLAY,      // 0xA6
        SSD1306_DEACTIVATE_SCROLL,  // 0x2E
        SSD1306_DISPLAYON           // 0xAF - turn on display
    };
    
    ssd1306_result_t init_result = ssd1306_commandList(complete_init_sequence, sizeof(complete_init_sequence));
    if (init_result != SSD1306_SUCCESS) {
        ERROR_PRINT("Failed during complete initialization sequence: %s\n", ssd1306_getErrorString(init_result));
        return init_result;
    }
    
    DEBUG_PRINT("Initialization complete, allowing display to settle...\n");
    usleep(100000); // 100ms delay per stabilizzazione SSD1306
    
    // Clear the buffer memory
    memset(display_buffer, 0, SSD1306_BUFFER_SIZE);
    
    initialized = true;
    DEBUG_PRINT("✅ SSD1306 initialization complete!\n");
    return SSD1306_SUCCESS;
}

/*
 * Update display with buffer contents (Arduino: display.display())
 * Follows exact Arduino sequence but combines all commands in single transaction
 */
ssd1306_result_t ssd1306_display(void) {
    if (!initialized) return SSD1306_ERROR_NOT_INITIALIZED;
    
    // Small delay after initialization (SSD1306 needs time to settle)
    usleep(1000); // 1ms delay
    
    // Arduino approach but with ALL commands in ONE transaction
    // This is the key: SSD1306 expects all setup commands together!
    const uint8_t complete_setup_commands[] = {
        SSD1306_PAGEADDR,    // 0x22 - Page addressing mode
        0,                   // Start page (0)
        0xFF,                // End page (not exact, but Arduino uses this)
        SSD1306_COLUMNADDR,  // 0x21 - Column addressing mode
        0,                   // Column start (0)
        SSD1306_WIDTH - 1    // Column end (127)
    };
    
    if (ssd1306_commandList(complete_setup_commands, sizeof(complete_setup_commands)) != SSD1306_SUCCESS) {
        return SSD1306_ERROR_I2C_COMM;
    }
    
    // Critical delay: SSD1306 needs time to process setup commands before accepting data
    // Use configurable timing from header for maximum performance
    usleep(SSD1306_SETUP_DELAY_US);
    // SINGLE TRANSACTION MODE - modalità testata che funziona
    // Clear interrupts
    I2C_WRITE_REG(ALT_AVALON_I2C_ISR_REG, 0xFFFFFFFF);
    
    // Start I2C transaction: address (7-bit shifted left + write bit)
    uint32_t address_cmd = ALT_AVALON_I2C_TFR_CMD_STA_MSK | ((i2c_address << 1) | 0);
    I2C_WRITE_REG(ALT_AVALON_I2C_TFR_CMD_REG, address_cmd);
    if (i2c_wait_tx_ready(SSD1306_WAIT_TIMEOUT_MS) != SSD1306_SUCCESS) {
        return SSD1306_ERROR_I2C_COMM;
    }
    
    // Send control byte: Co=0, D/C=1 (data mode) = 0x40
    I2C_WRITE_REG(ALT_AVALON_I2C_TFR_CMD_REG, 0x40);
    if (i2c_wait_tx_ready(SSD1306_WAIT_TIMEOUT_MS) != SSD1306_SUCCESS) {
        return SSD1306_ERROR_I2C_COMM;
    }
    
    // Send ALL 1024 bytes in single transaction
    for (uint16_t i = 0; i < SSD1306_BUFFER_SIZE; i++) {
        bool is_last_byte = (i == SSD1306_BUFFER_SIZE - 1);
        
        if (is_last_byte) {
            // Last byte with STOP (end transaction)
            uint32_t last_byte_with_stop = display_buffer[i] | ALT_AVALON_I2C_TFR_CMD_STO_MSK;
            I2C_WRITE_REG(ALT_AVALON_I2C_TFR_CMD_REG, last_byte_with_stop);
        } else {
            // Regular data byte (no STOP)
            I2C_WRITE_REG(ALT_AVALON_I2C_TFR_CMD_REG, display_buffer[i]);
        }
        
        // Wait pattern testato funzionante
        bool need_to_wait = is_last_byte || 
                           ((i % SSD1306_WAIT_INTERVAL_BYTES) == (SSD1306_WAIT_INTERVAL_BYTES - 1));
        
        if (need_to_wait) {
            if (i2c_wait_tx_ready(SSD1306_WAIT_TIMEOUT_MS) != SSD1306_SUCCESS) {
                return SSD1306_ERROR_I2C_COMM;
            }
        }
    }
    
    return SSD1306_SUCCESS;
}

/*
 * Update only a specific region of the display (FAST PARTIAL REFRESH)
 * start_page, end_page: 0-7 (pages are 8 pixels tall)
 * start_col, end_col: 0-127 (columns)
 */
ssd1306_result_t ssd1306_displayPartial(uint8_t start_page, uint8_t end_page, uint8_t start_col, uint8_t end_col) {
    if (!initialized) return SSD1306_ERROR_NOT_INITIALIZED;
    
    // Validate parameters
    if (start_page > 7 || end_page > 7 || start_page > end_page) return SSD1306_ERROR_I2C_COMM;
    if (start_col > 127 || end_col > 127 || start_col > end_col) return SSD1306_ERROR_I2C_COMM;
    
    // Set the addressing window for partial update
    const uint8_t partial_setup_commands[] = {
        SSD1306_PAGEADDR,    // 0x22 - Page addressing mode
        start_page,          // Start page
        end_page,            // End page
        SSD1306_COLUMNADDR,  // 0x21 - Column addressing mode
        start_col,           // Column start
        end_col              // Column end
    };
    
    if (ssd1306_commandList(partial_setup_commands, sizeof(partial_setup_commands)) != SSD1306_SUCCESS) {
        return SSD1306_ERROR_I2C_COMM;
    }
    
    // Small delay for command processing
    usleep(1000);
    
    // Calculate bytes to send for this region
    uint16_t cols_to_send = end_col - start_col + 1;
    uint16_t pages_to_send = end_page - start_page + 1;
    uint16_t total_bytes = cols_to_send * pages_to_send;
    
    // Clear interrupts
    I2C_WRITE_REG(ALT_AVALON_I2C_ISR_REG, 0xFFFFFFFF);
    
    // Start I2C transaction
    uint32_t address_cmd = ALT_AVALON_I2C_TFR_CMD_STA_MSK | ((i2c_address << 1) | 0);
    I2C_WRITE_REG(ALT_AVALON_I2C_TFR_CMD_REG, address_cmd);
    if (i2c_wait_tx_ready(SSD1306_WAIT_TIMEOUT_MS) != SSD1306_SUCCESS) {
        return SSD1306_ERROR_I2C_COMM;
    }
    
    // Send control byte
    I2C_WRITE_REG(ALT_AVALON_I2C_TFR_CMD_REG, 0x40);
    if (i2c_wait_tx_ready(SSD1306_WAIT_TIMEOUT_MS) != SSD1306_SUCCESS) {
        return SSD1306_ERROR_I2C_COMM;
    }
    
    // Send data for the specified region
    uint16_t bytes_sent = 0;
    for (uint8_t page = start_page; page <= end_page; page++) {
        for (uint8_t col = start_col; col <= end_col; col++) {
            uint16_t buffer_index = page * SSD1306_WIDTH + col;
            bool is_last_byte = (bytes_sent == total_bytes - 1);
            
            if (is_last_byte) {
                uint32_t last_byte_with_stop = display_buffer[buffer_index] | ALT_AVALON_I2C_TFR_CMD_STO_MSK;
                I2C_WRITE_REG(ALT_AVALON_I2C_TFR_CMD_REG, last_byte_with_stop);
            } else {
                I2C_WRITE_REG(ALT_AVALON_I2C_TFR_CMD_REG, display_buffer[buffer_index]);
            }
            
            bytes_sent++;
            
            // Wait every N bytes or on last byte
            if (is_last_byte || ((bytes_sent % SSD1306_WAIT_INTERVAL_BYTES) == 0)) {
                if (i2c_wait_tx_ready(SSD1306_WAIT_TIMEOUT_MS) != SSD1306_SUCCESS) {
                    return SSD1306_ERROR_I2C_COMM;
                }
            }
        }
    }
    
    return SSD1306_SUCCESS;
}

/*
 * Update a rectangular region (pixel coordinates)
 */
ssd1306_result_t ssd1306_displayRegion(int16_t x, int16_t y, int16_t width, int16_t height) {
    // Convert pixel coordinates to page/column coordinates
    uint8_t start_page = y / 8;
    uint8_t end_page = (y + height - 1) / 8;
    uint8_t start_col = x;
    uint8_t end_col = x + width - 1;
    
    // Clamp to display bounds
    if (start_col > 127) start_col = 127;
    if (end_col > 127) end_col = 127;
    if (start_page > 7) start_page = 7;
    if (end_page > 7) end_page = 7;
    
    return ssd1306_displayPartial(start_page, end_page, start_col, end_col);
}

/*
 * Update just one horizontal line (8 pixels tall = 1 page)
 */
ssd1306_result_t ssd1306_displayLine(int16_t y) {
    uint8_t page = y / 8;
    if (page > 7) return SSD1306_ERROR_I2C_COMM;
    
    return ssd1306_displayPartial(page, page, 0, 127);
}

/*
 * Dump I2C controller registers for debugging
 */
void ssd1306_dumpRegisters(void) {
    if (!i2c_base) {
        ERROR_PRINT("I2C not initialized!\n");
        return;
    }
    
    printf("=== I2C Register Dump ===\n");
    printf("TFR_CMD:  0x%08X\n", I2C_READ_REG(ALT_AVALON_I2C_TFR_CMD_REG));
    printf("RX_DATA:  0x%08X\n", I2C_READ_REG(ALT_AVALON_I2C_RX_DATA_REG));
    printf("CTRL:     0x%08X\n", I2C_READ_REG(ALT_AVALON_I2C_CTRL_REG));
    printf("ISER:     0x%08X\n", I2C_READ_REG(ALT_AVALON_I2C_ISER_REG));
    printf("ISR:      0x%08X\n", I2C_READ_REG(ALT_AVALON_I2C_ISR_REG));
    printf("STATUS:   0x%08X\n", I2C_READ_REG(ALT_AVALON_I2C_STATUS_REG));
    printf("========================\n");
}

/*
 * Set debug modes
 */
void ssd1306_setDebugMode(bool enable_debug, bool enable_i2c_debug, bool enable_hw_debug) {
    debug_enabled = enable_debug;
    i2c_debug_enabled = enable_i2c_debug;
    hw_debug_enabled = enable_hw_debug;
    
    printf("Debug modes updated:\n");
    printf("  General: %s\n", debug_enabled ? "ON" : "OFF");
    printf("  I2C: %s\n", i2c_debug_enabled ? "ON" : "OFF");
    printf("  Hardware: %s\n", hw_debug_enabled ? "ON" : "OFF");
}

/*
 * Get human-readable error string
 */
const char* ssd1306_getErrorString(ssd1306_result_t error) {
    switch (error) {
        case SSD1306_SUCCESS:
            return "Success";
        case SSD1306_ERROR_I2C_INIT:
            return "I2C Initialization Error";
        case SSD1306_ERROR_I2C_COMM:
            return "I2C Communication Error";
        case SSD1306_ERROR_NOT_INITIALIZED:
            return "Display Not Initialized";
        default:
            return "Unknown Error";
    }
}

/*
 * Set I2C address for testing
 */
void ssd1306_setI2CAddress(uint8_t addr) {
    i2c_address = addr;
    printf("I2C address changed to 0x%02X\n", addr);
}

/*
 * Get current I2C address
 */
uint8_t ssd1306_getI2CAddress(void) {
    return i2c_address;
}

/*
 * Get display width (Arduino: display.width())
 */
int16_t ssd1306_width(void) {
    return SSD1306_WIDTH;
}

/*
 * Get display height (Arduino: display.height())
 */
int16_t ssd1306_height(void) {
    return SSD1306_HEIGHT;
}

/*
 * Get buffer pointer (for advanced users)
 */
uint8_t* ssd1306_getBuffer(void) {
    return display_buffer;
}

/*
 * Send buffer to display (alias for ssd1306_display)
 */
ssd1306_result_t ssd1306_sendBuffer(void) {
    return ssd1306_display();
}

/*
 * Cleanup hardware mapping - WORKING VERSION
 */
void ssd1306_cleanup_hardware(void) {
    DEBUG_PRINT("Cleaning up hardware resources...\n");
    
    if (use_shared_mapping) {
        DEBUG_PRINT("Using shared mapping - no cleanup needed\n");
        return;
    }
    
    // Clean up direct mapping
    if (direct_virtual_base && direct_virtual_base != MAP_FAILED) {
        DEBUG_PRINT("Unmapping direct virtual base...\n");
        munmap(direct_virtual_base, HW_REGS_SPAN);
        direct_virtual_base = NULL;
    }
    
    if (direct_fd >= 0) {
        DEBUG_PRINT("Closing direct fd...\n");
        close(direct_fd);
        direct_fd = -1;
    }
    
    i2c_base = NULL;
    DEBUG_PRINT("Hardware cleanup complete\n");
}
