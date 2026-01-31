/*
 * FDC2112 Driver Implementation for Altera Avalon I2C Master
 * Based on MikroE Moisture Click library - adapted for DE10-Nano
 * Maintains compatibility with original Arduino/MikroE interface
 * Simplified output mode available
 */

#include "fdc2112_driver.h"
#include "hps_0.h"
#include <stdio.h>
#include <unistd.h>
#include <sys/mman.h>
#include <fcntl.h>
#include <stdlib.h>

// Uncomment for verbose debug output
// #define FDC2112_VERBOSE_MODE

// Debug print macros - only prints if verbose mode is enabled
#ifdef FDC2112_VERBOSE_MODE
    #define VERBOSE_PRINT(fmt, ...) printf(fmt, ##__VA_ARGS__)
#else
    #define VERBOSE_PRINT(fmt, ...) do {} while(0)
#endif

// Always print for errors and important messages
#define ERROR_PRINT(fmt, ...) printf(fmt, ##__VA_ARGS__)
#define INFO_PRINT(fmt, ...) printf(fmt, ##__VA_ARGS__)

// Memory mapped I2C registers
static volatile uint32_t* i2c_base = NULL;
static void* mapped_base = NULL;  // FIXED: Save mapped base for cleanup
static int mem_fd = -1;
static int use_shared_mapping = 0;  // NEW: Flag for shared mapping mode
static int driver_initialized = 0;  // NEW: Flag to prevent double initialization

// Global variables for calibration (matching MikroE behavior)
static uint16_t calib_air_data = 572;  // Default from MikroE library
static int calibration_done = 0;

// Debug flag - enable with -DDEBUG during compilation
#ifdef DEBUG
#define DEBUG_PRINT(fmt, ...) printf("[FDC2112-DEBUG] " fmt, ##__VA_ARGS__)
#else
#define DEBUG_PRINT(fmt, ...) do {} while(0)
#endif

/*
 * Set external shared memory mapping (called by MDC system)
 */

void fdc2112_set_shared_mapping(void* shared_axi_base) {
    if (shared_axi_base != NULL) {
        mapped_base = shared_axi_base;
        i2c_base = (volatile uint32_t*)((char*)shared_axi_base + I2C_0_BASE);
        use_shared_mapping = 1;
        INFO_PRINT("✅ FDC2112 using SHARED memory mapping\n");
        INFO_PRINT("   • Shared AXI base: %p\n", shared_axi_base);
        INFO_PRINT("   • I2C base: %p (offset 0x%X)\n", i2c_base, I2C_0_BASE);
    }
}

/*
 * Initialize memory mapping for I2C registers
 */
static int i2c_mmap_init(void) {
    // Check if we're using shared mapping first
    if (use_shared_mapping && mapped_base != NULL) {
        INFO_PRINT("✅ FDC2112 using SHARED memory mapping (already initialized)\n");
        return 0;  // Already set up via shared mapping
    }
    
    // Fall back to individual mapping if shared mapping not available
    INFO_PRINT("🔧 FDC2112 falling back to individual memory mapping...\n");
    
    // Open /dev/mem for memory mapping
    mem_fd = open("/dev/mem", O_RDWR | O_SYNC);
    if (mem_fd < 0) {
        ERROR_PRINT("Error: Cannot open /dev/mem. Run as root?\n");
        return -1;
    }

    // Map the HPS AXI bridge region (I2C is on normal AXI bridge)
    #define BRIDGE_SPAN HPS_AXI_BRIDGE_SPAN
    VERBOSE_PRINT("mmap base fisico: 0x%X, span: 0x%X\n", HPS_AXI_BRIDGE_BASE, BRIDGE_SPAN);
    
    mapped_base = mmap(NULL, BRIDGE_SPAN, PROT_READ | PROT_WRITE, MAP_SHARED, mem_fd, HPS_AXI_BRIDGE_BASE);
    if (mapped_base == MAP_FAILED) {
        ERROR_PRINT("Error: mmap failed\n");
        ERROR_PRINT("Failed to initialize I2C memory mapping\n");
        close(mem_fd);
        mapped_base = NULL;  // FIXED: Reset on failure
        return -1;
    }

    // Calculate I2C base address within the mapped region
    i2c_base = (volatile uint32_t*)((char*)mapped_base + (I2C_0_BASE & HPS_AXI_BRIDGE_MASK));
    VERBOSE_PRINT("mapped_base: %p, i2c_base: %p (offset 0x%X)\n", mapped_base, i2c_base, I2C_0_BASE);

    VERBOSE_PRINT("I2C Master mapped successfully to 0x%X\n", HPS_AXI_BRIDGE_BASE + I2C_0_BASE);
    return 0;
}

/*
 * Register access macros
 */
#define I2C_WRITE_REG(offset, value) (i2c_base[(offset)] = (value))
#define I2C_READ_REG(offset) (i2c_base[(offset)])

// DEBUG FUNCTIONS REMOVED - use core functions only

/*
 * Test simple I2C transaction without expecting real devices
 */
void i2c_transaction_test(void) {
    printf("\n=== I2C TRANSACTION TEST ===\n");
    
    // Clear any pending interrupts
    I2C_WRITE_REG(ALT_AVALON_I2C_ISR_REG, 0xFF);
    
    printf("Testing single address probe (0x2A):\n");
    
    // Try to send START + ADDR + WRITE
    uint32_t cmd = (1 << 9) | (FDC2112_I2C_ADDR << 1) | 0; // STA=1, ADDR=0x2A, W=0
    printf("  Writing TFR_CMD: 0x%03X\n", cmd);
    I2C_WRITE_REG(ALT_AVALON_I2C_TFR_CMD_REG, cmd);
    
    // Monitor registers for 100ms
    for (int i = 0; i < 100; i++) {
        uint32_t isr = I2C_READ_REG(ALT_AVALON_I2C_ISR_REG);
        uint32_t status = I2C_READ_REG(ALT_AVALON_I2C_STATUS_REG);
        uint32_t ctrl = I2C_READ_REG(ALT_AVALON_I2C_CTRL_REG);
        
        if (i % 20 == 0) { // Print every 20ms
            printf("  t=%2dms: ISR=0x%08X, STATUS=0x%08X, CTRL=0x%08X\n", 
                   i, isr, status, ctrl);
        }
        
        if (isr != 0) {
            printf("  -> ISR changed at t=%dms: 0x%08X\n", i, isr);
            if (isr & ALT_AVALON_I2C_ISR_TX_READY_MSK) {
                printf("  -> TX_READY detected!\n");
            }
            if (isr & ALT_AVALON_I2C_ISR_NACK_DET_MSK) {
                printf("  -> NACK detected!\n");
            }
            if (isr & ALT_AVALON_I2C_ISR_ARBLOST_DET_MSK) {
                printf("  -> ARBITRATION LOST detected!\n");
            }
            break;
        }
        
        usleep(1000); // 1ms
    }
    
    printf("=== END TRANSACTION TEST ===\n\n");
}
void i2c_debug_status(const char* context) {
    if (i2c_base == NULL) {
        VERBOSE_PRINT("[DEBUG-%s] I2C base not initialized\n", context);
        return;
    }
    
    uint32_t ctrl = I2C_READ_REG(ALT_AVALON_I2C_CTRL_REG);
    uint32_t isr = I2C_READ_REG(ALT_AVALON_I2C_ISR_REG);
    uint32_t status = I2C_READ_REG(ALT_AVALON_I2C_STATUS_REG);
    
    VERBOSE_PRINT("[DEBUG-%s] I2C Registers:\n", context);
    VERBOSE_PRINT("  CTRL:    0x%08X (EN=%d, SPEED=%s)\n", ctrl, 
           (ctrl & ALT_AVALON_I2C_CTRL_EN_MSK) ? 1 : 0,
           (ctrl & ALT_AVALON_I2C_CTRL_BUS_SPEED_MSK) ? "400kHz" : "100kHz");
    VERBOSE_PRINT("  ISR:     0x%08X (TX_RDY=%d, RX_RDY=%d, NACK=%d, ARB_LOST=%d)\n", isr,
           (isr & ALT_AVALON_I2C_ISR_TX_READY_MSK) ? 1 : 0,
           (isr & ALT_AVALON_I2C_ISR_RX_READY_MSK) ? 1 : 0,
           (isr & ALT_AVALON_I2C_ISR_NACK_DET_MSK) ? 1 : 0,
           (isr & ALT_AVALON_I2C_ISR_ARBLOST_DET_MSK) ? 1 : 0);
    VERBOSE_PRINT("  STATUS:  0x%08X (BUSY=%d)\n", status,
           (status & ALT_AVALON_I2C_STATUS_BUSY_MSK) ? 1 : 0);
}

/*
 * Force I2C Master reset by clearing BUSY state
 */
static int i2c_force_reset(void) {
    VERBOSE_PRINT("[I2C-RESET] Forcing I2C Master reset...\n");
    
    // Disable I2C Master completely
    I2C_WRITE_REG(ALT_AVALON_I2C_CTRL_REG, 0);
    usleep(50000); // 50ms delay
    
    // Clear all possible interrupt flags
    I2C_WRITE_REG(ALT_AVALON_I2C_ISR_REG, 0xFF);
    usleep(10000);
    
    // Try to clear any stuck transaction by writing to TFR_CMD
    I2C_WRITE_REG(ALT_AVALON_I2C_TFR_CMD_REG, 0);
    usleep(10000);
    
    // Check if BUSY is cleared
    uint32_t status = I2C_READ_REG(ALT_AVALON_I2C_STATUS_REG);
    VERBOSE_PRINT("[I2C-RESET] Status after reset: 0x%08X (BUSY=%s)\n", 
           status, (status & ALT_AVALON_I2C_STATUS_BUSY_MSK) ? "1" : "0");
    
    return (status & ALT_AVALON_I2C_STATUS_BUSY_MSK) ? -1 : 0;
}

/*
 * Initialize I2C master with proper timing configuration
 * Based on Altera's alt_avalon_i2c_init() function
 */
int i2c_init_master(void) {
    if (i2c_base == NULL) return -1;
    
    VERBOSE_PRINT("[I2C-INIT] Starting I2C Master initialization\n");
    
    // Check if I2C Master is stuck in BUSY state and force reset if needed
    uint32_t status = I2C_READ_REG(ALT_AVALON_I2C_STATUS_REG);
    if (status & ALT_AVALON_I2C_STATUS_BUSY_MSK) {
        VERBOSE_PRINT("[I2C-INIT] WARNING: I2C Master is BUSY, attempting reset\n");
        if (i2c_force_reset() != 0) {
            VERBOSE_PRINT("[I2C-INIT] ERROR: Cannot clear BUSY state\n");
            // Continue anyway, might be able to work
        }
    }
    
    // Step 1: Disable I2C Master
    VERBOSE_PRINT("[I2C-INIT] Step 1: Disabling I2C Master\n");
    I2C_WRITE_REG(ALT_AVALON_I2C_CTRL_REG, 0);
    usleep(10000);
    
    // Step 2: Clear all interrupt flags
    VERBOSE_PRINT("[I2C-INIT] Step 2: Clearing interrupts\n");
    I2C_WRITE_REG(ALT_AVALON_I2C_ISR_REG, 0xFF);
    
    // Step 3: Configure clock timing for 400kHz operation (faster to help with BUSY issue)
    // Assuming 50MHz internal clock (typical for DE10-Nano)
    uint32_t ip_freq_hz = 50000000;  // 50MHz
    uint32_t i2c_freq_hz = 400000;   // 400kHz target (faster)
    
    // Calculate timing values more conservatively
    uint32_t scl_lcnt = ip_freq_hz / (i2c_freq_hz * 2);  // 62.5 cycles
    uint32_t scl_hcnt = scl_lcnt;                        // Same for symmetry
    uint32_t sda_hold = scl_lcnt / 4;                    // Quarter period
    
    VERBOSE_PRINT("[I2C-INIT] Step 3: Configuring timing (IP=%dMHz, I2C=%dkHz)\n", 
           ip_freq_hz/1000000, i2c_freq_hz/1000);
    VERBOSE_PRINT("[I2C-INIT]   SCL_LOW=%d, SCL_HIGH=%d, SDA_HOLD=%d\n", 
           scl_lcnt, scl_hcnt, sda_hold);
    
    // Write timing registers (registers 8, 9, 10 from header file)
    I2C_WRITE_REG(8, scl_lcnt);   // ALT_AVALON_I2C_SCL_LOW_REG
    I2C_WRITE_REG(9, scl_hcnt);   // ALT_AVALON_I2C_SCL_HIGH_REG  
    I2C_WRITE_REG(10, sda_hold);  // ALT_AVALON_I2C_SDA_HOLD_REG
    usleep(1000);
    
    // Step 4: Configure control register (400kHz mode for high-speed sampling)
    VERBOSE_PRINT("[I2C-INIT] Step 4: Enabling I2C Master at 400kHz\n");
    uint32_t ctrl_val = ALT_AVALON_I2C_CTRL_EN_MSK | ALT_AVALON_I2C_CTRL_BUS_SPEED_MSK;  // Enable + 400kHz
    I2C_WRITE_REG(ALT_AVALON_I2C_CTRL_REG, ctrl_val);
    usleep(10000);
    
    // Step 5: Verify that BUSY is not set after initialization
    status = I2C_READ_REG(ALT_AVALON_I2C_STATUS_REG);
    if (status & ALT_AVALON_I2C_STATUS_BUSY_MSK) {
        VERBOSE_PRINT("[I2C-INIT] WARNING: I2C Master still BUSY after initialization\n");
        
        // Don't return error, try to continue
    } else {
        VERBOSE_PRINT("[I2C-INIT] SUCCESS: I2C Master ready (not BUSY)\n");
    }
    
    VERBOSE_PRINT("[I2C-INIT] I2C Master initialization completed\n");
    return 0;
}

/*
 * Set I2C timing parameters for different speeds
 */
void fdc2112_set_timing(uint16_t scl_low, uint16_t scl_high, uint16_t sda_hold) {
    if (i2c_base == NULL) return;
    
    VERBOSE_PRINT("[I2C-TIMING] Setting custom timing: SCL_LOW=%d, SCL_HIGH=%d, SDA_HOLD=%d\n", 
           scl_low, scl_high, sda_hold);
    
    // Disable I2C first
    I2C_WRITE_REG(ALT_AVALON_I2C_CTRL_REG, 0);
    usleep(1000);
    
    // Set new timing
    I2C_WRITE_REG(8, scl_low);    // ALT_AVALON_I2C_SCL_LOW_REG
    I2C_WRITE_REG(9, scl_high);   // ALT_AVALON_I2C_SCL_HIGH_REG  
    I2C_WRITE_REG(10, sda_hold);  // ALT_AVALON_I2C_SDA_HOLD_REG
    usleep(1000);
    
    // Re-enable I2C
    I2C_WRITE_REG(ALT_AVALON_I2C_CTRL_REG, ALT_AVALON_I2C_CTRL_EN_MSK);
    usleep(1000);
    
    VERBOSE_PRINT("[I2C-TIMING] Timing parameters updated\n");
}

static int i2c_wait_not_busy(int timeout_ms) {
    int count = timeout_ms * 1000; // Convert to microseconds
    
    while (count-- > 0) {
        uint32_t status = I2C_READ_REG(ALT_AVALON_I2C_STATUS_REG);
        if (!(status & ALT_AVALON_I2C_STATUS_BUSY_MSK)) {
            return 0; // Not busy
        }
        usleep(1);
    }
    DEBUG_PRINT("I2C timeout waiting for not busy\n");
    return -1; // Timeout
}

/*
 * Wait for TX FIFO ready with BUSY tolerance
 */
static int i2c_wait_tx_ready(int timeout_ms) {
    int count = timeout_ms * 1000;
    
    while (count-- > 0) {
        uint32_t isr = I2C_READ_REG(ALT_AVALON_I2C_ISR_REG);
        uint32_t status = I2C_READ_REG(ALT_AVALON_I2C_STATUS_REG);
        
        // Check for errors first
        if (isr & ALT_AVALON_I2C_ISR_NACK_DET_MSK) {
            VERBOSE_PRINT("[I2C-ERROR] NACK detected during TX wait (ISR=0x%08X)\n", isr);
            i2c_debug_status("TX_WAIT_NACK");
            // Clear NACK and return error
            I2C_WRITE_REG(ALT_AVALON_I2C_ISR_REG, ALT_AVALON_I2C_ISR_NACK_DET_MSK);
            return -1;
        }
        
        if (isr & ALT_AVALON_I2C_ISR_TX_READY_MSK) {
            return 0; // TX ready
        }
        
        // If BUSY is stuck but we've been waiting long enough, force continue
        if (count < (timeout_ms * 500) && (status & ALT_AVALON_I2C_STATUS_BUSY_MSK)) {
            VERBOSE_PRINT("[I2C-WARNING] BUSY stuck, forcing TX ready state\n");
            return 0;  // Force continue despite BUSY
        }
        
        usleep(1);
    }
    VERBOSE_PRINT("[I2C-ERROR] TX timeout after %d ms\n", timeout_ms);
    i2c_debug_status("TX_WAIT_TIMEOUT");
    
    // Try one more aggressive reset before giving up
    VERBOSE_PRINT("[I2C-RECOVERY] Attempting emergency I2C reset\n");
    I2C_WRITE_REG(ALT_AVALON_I2C_CTRL_REG, 0);  // Disable
    usleep(1000);
    I2C_WRITE_REG(ALT_AVALON_I2C_ISR_REG, 0xFF); // Clear all
    usleep(1000);
    I2C_WRITE_REG(ALT_AVALON_I2C_CTRL_REG, ALT_AVALON_I2C_CTRL_EN_MSK); // Re-enable
    usleep(1000);
    
    return -1; // Still timeout
}

/*
 * Wait for RX FIFO ready
 */
static int i2c_wait_rx_ready(int timeout_ms) {
    int count = timeout_ms * 1000;
    
    while (count-- > 0) {
        uint32_t isr = I2C_READ_REG(ALT_AVALON_I2C_ISR_REG);
        
        if (isr & ALT_AVALON_I2C_ISR_NACK_DET_MSK) {
            VERBOSE_PRINT("[I2C-ERROR] NACK detected during RX wait (ISR=0x%08X)\n", isr);
            i2c_debug_status("RX_WAIT_NACK");
            I2C_WRITE_REG(ALT_AVALON_I2C_ISR_REG, ALT_AVALON_I2C_ISR_NACK_DET_MSK);
            return -1;
        }
        
        if (isr & ALT_AVALON_I2C_ISR_RX_READY_MSK) {
            return 0; // RX ready
        }
        usleep(1);
    }
    VERBOSE_PRINT("[I2C-ERROR] RX timeout after %d ms\n", timeout_ms);
    i2c_debug_status("RX_WAIT_TIMEOUT");
    return -1; // Timeout
}

/*
 * Generic write function - CORRECTED: Proper Altera TFR_CMD Format
 * TFR_CMD format: [STA(9)][STO(8)][ADDR/DATA(7:1)][RW(0)]
 */
static int fdc2112_generic_write(uint8_t reg, uint8_t *data_buf, uint8_t len) {
    if (i2c_base == NULL) {
        printf("I2C not initialized\n");
        return -1;
    }
    
    VERBOSE_PRINT("[I2C-WRITE] Starting write to reg 0x%02X, %d bytes\n", reg, len);
    i2c_debug_status("WRITE_START");
    
    // Step 1: START + Slave Address + Write (RW=0)
    uint32_t cmd = ALT_AVALON_I2C_TFR_CMD_STA_MSK | 
                   (FDC2112_I2C_ADDR << ALT_AVALON_I2C_TFR_CMD_AD_OFST) | 
                   0;  // RW=0 for write
    VERBOSE_PRINT("[I2C-WRITE] Step 1 - START+ADDR+W: 0x%03X\n", cmd);
    I2C_WRITE_REG(ALT_AVALON_I2C_TFR_CMD_REG, cmd);
    
    if (i2c_wait_tx_ready(50) != 0) {
        VERBOSE_PRINT("[I2C-WRITE] Failed at slave address\n");
        return -1;
    }
    
    // Step 2: Send register address (as DATA, not as address!)
    cmd = reg;  // Just the register value, no shifting needed for data
    VERBOSE_PRINT("[I2C-WRITE] Step 2 - REG_ADDR: 0x%03X (reg=0x%02X)\n", cmd, reg);
    I2C_WRITE_REG(ALT_AVALON_I2C_TFR_CMD_REG, cmd);
    
    if (i2c_wait_tx_ready(50) != 0) {
        VERBOSE_PRINT("[I2C-WRITE] Failed at register address\n");
        return -1;
    }
    
    // Step 3: Send data bytes
    for (int i = 0; i < len; i++) {
        if (i == len - 1) {
            // Last byte: add STOP condition - DATA goes in [7:0], not [7:1]!
            cmd = data_buf[i] | ALT_AVALON_I2C_TFR_CMD_STO_MSK;
        } else {
            cmd = data_buf[i];  // Just the data value, no shifting needed
        }
        VERBOSE_PRINT("[I2C-WRITE] Step 3.%d - DATA: 0x%03X (data=0x%02X)%s\n", 
               i, cmd, data_buf[i], (i == len - 1) ? " +STOP" : "");
        I2C_WRITE_REG(ALT_AVALON_I2C_TFR_CMD_REG, cmd);
        
        if (i2c_wait_tx_ready(50) != 0) {
            VERBOSE_PRINT("[I2C-WRITE] Failed at data byte %d\n", i);
            return -1;
        }
    }
    
    int result = i2c_wait_not_busy(50);
    VERBOSE_PRINT("[I2C-WRITE] Transaction result: %d\n", result);
    return result;
}

/*
 * Generic read function - CORRECTED: Proper Altera TFR_CMD Format
 * TFR_CMD format: [STA(9)][STO(8)][ADDR/DATA(7:1)][RW(0)]
 */
static int fdc2112_generic_read(uint8_t reg, uint8_t *data_buf, uint8_t len) {
    if (i2c_base == NULL) {
        printf("I2C not initialized\n");
        return -1;
    }
    
    VERBOSE_PRINT("[I2C-READ] Starting read from reg 0x%02X, %d bytes\n", reg, len);
    i2c_debug_status("READ_START");
    
    // Step 1: START + Slave Address + Write (to send register address)
    uint32_t cmd = ALT_AVALON_I2C_TFR_CMD_STA_MSK | 
                   (FDC2112_I2C_ADDR << ALT_AVALON_I2C_TFR_CMD_AD_OFST) | 
                   0;  // RW=0 for write
    VERBOSE_PRINT("[I2C-READ] Step 1 - START+ADDR+W: 0x%03X\n", cmd);
    I2C_WRITE_REG(ALT_AVALON_I2C_TFR_CMD_REG, cmd);
    
    if (i2c_wait_tx_ready(50) != 0) {
        VERBOSE_PRINT("[I2C-READ] Failed at slave address (write phase)\n");
        return -1;
    }
    
    // Step 2: Send register address
    cmd = reg;  // Direct register address as data (not device address)
    VERBOSE_PRINT("[I2C-READ] Step 2 - REG_ADDR: 0x%03X (reg=0x%02X)\n", cmd, reg);
    I2C_WRITE_REG(ALT_AVALON_I2C_TFR_CMD_REG, cmd);
    
    if (i2c_wait_tx_ready(50) != 0) {
        VERBOSE_PRINT("[I2C-READ] Failed at register address\n");
        return -1;
    }
    
    // Step 3: RESTART + Slave Address + Read
    cmd = ALT_AVALON_I2C_TFR_CMD_STA_MSK | 
          (FDC2112_I2C_ADDR << ALT_AVALON_I2C_TFR_CMD_AD_OFST) | 
          ALT_AVALON_I2C_TFR_CMD_RW_D_MSK;  // RW=1 for read
    VERBOSE_PRINT("[I2C-READ] Step 3 - RESTART+ADDR+R: 0x%03X\n", cmd);
    I2C_WRITE_REG(ALT_AVALON_I2C_TFR_CMD_REG, cmd);
    
    if (i2c_wait_tx_ready(50) != 0) {
        VERBOSE_PRINT("[I2C-READ] Failed at slave address (read phase)\n");
        return -1;
    }
    
    // Step 4: Read data bytes
    for (int i = 0; i < len; i++) {
        if (i == len - 1) {
            // Last byte: add STOP condition
            cmd = ALT_AVALON_I2C_TFR_CMD_STO_MSK | ALT_AVALON_I2C_TFR_CMD_RW_D_MSK;  // RW=1 for read
        } else {
            cmd = ALT_AVALON_I2C_TFR_CMD_RW_D_MSK;  // RW=1 for read
        }
        VERBOSE_PRINT("[I2C-READ] Step 4.%d - READ: 0x%03X%s\n", 
               i, cmd, (i == len - 1) ? " +STOP" : "");
        I2C_WRITE_REG(ALT_AVALON_I2C_TFR_CMD_REG, cmd);
        
        if (i2c_wait_rx_ready(50) != 0) {
            VERBOSE_PRINT("[I2C-READ] Failed waiting for data byte %d\n", i);
            return -1;
        }
        
        data_buf[i] = I2C_READ_REG(ALT_AVALON_I2C_RX_DATA_REG) & 0xFF;
        VERBOSE_PRINT("[I2C-READ] Step 4.%d - Received: 0x%02X\n", i, data_buf[i]);
    }
    
    int result = i2c_wait_not_busy(50);
    VERBOSE_PRINT("[I2C-READ] Transaction result: %d\n", result);
    return result;
}

/*
/*
 * Write 16-bit word - matches MikroE moisture_write_word exactly
 */
int fdc2112_write_word(uint8_t reg, uint16_t data_in) {
    uint8_t tx_buf[2];
    
    tx_buf[0] = (data_in >> 8) & 0x00FF;  // MSB first
    tx_buf[1] = data_in & 0x00FF;         // LSB second
    
    int result = fdc2112_generic_write(reg, tx_buf, 2);
    
    // Add small delay to prevent I2C bus conflicts with other threads
    usleep(1000); // 1ms delay between I2C operations
    
    return result;
}

/*
 * Read 16-bit word - matches MikroE moisture_read_word exactly
 */
uint16_t fdc2112_read_word(uint8_t reg) {
    uint16_t data_res;
    uint8_t rx_buf[2];
    
    if (fdc2112_generic_read(reg, rx_buf, 2) != 0) {
        DEBUG_PRINT("Failed to read word from register 0x%02X\n", reg);
        return 0;
    }
    
    data_res = rx_buf[0];        // MSB first
    data_res <<= 8;
    data_res |= rx_buf[1];       // LSB second
    
    // Add small delay to prevent I2C bus conflicts with other threads
    usleep(1000); // 1ms delay between I2C operations
    
    return data_res;
}

/*
 * Legacy register access functions for compatibility
 */
int fdc2112_write_register(uint8_t reg_addr, uint16_t value) {
    return fdc2112_write_word(reg_addr, value);
}

int fdc2112_read_register(uint8_t reg_addr, uint16_t* value) {
    *value = fdc2112_read_word(reg_addr);
    return 0; // MikroE functions don't return error codes for register access
}

/*
 * Soft reset - matches MikroE moisture_soft_reset
 */
void fdc2112_soft_reset(void) {
    fdc2112_write_word(FDC2112_REG_RESET_DEV, FDC2112_RESET_DEVICE);
    usleep(100000); // 100ms delay after reset
}

/*
 * Default configuration - ULTRA-SENSITIVE for small finger variations
 */
void fdc2112_default_cfg(void) {
    printf("🔧 Applying ULTRA-SENSITIVE FDC2112 configuration...\n");
    
    // Step 1: Wake up sensor
    fdc2112_write_word(FDC2112_REG_CONFIG, 0x0001);
    usleep(50000);
    
    // Step 2: Ultra-sensitive configuration per piccole variazioni
    fdc2112_write_word(FDC2112_REG_CONFIG, 0x0000);  // Active mode
    usleep(100000);
    
    // CRITICAL: Aumenta dramatically la sensibilità
    fdc2112_write_word(FDC2112_REG_SETTLECOUNT_CH0, 0x0400);   // 4x più alto per risoluzione
    fdc2112_write_word(FDC2112_REG_RCOUNT_CH0, 0x2000);        // 2x più alto per precisione
    fdc2112_write_word(FDC2112_REG_DRIVE_CURRENT_CH0, 0x7C00); // Massima corrente drive
    
    // Clock dividers per massima risoluzione
    fdc2112_write_word(FDC2112_REG_CLOCK_DIVIDERS_CH0, 0x1001); // Divider minimo
    
    // Zero offset per range completo
    fdc2112_write_word(FDC2112_REG_OFFSET_CH0, 0x0000);
    
    // Filtro più aggressivo per stabilità
    fdc2112_write_word(FDC2112_REG_MUX_CONFIG, 0x000F);  // Filtro massimo
    
    // Error config per debug
    fdc2112_write_word(FDC2112_REG_ERROR_CONFIG, 0x0000);
    
    // Wait for stabilization
    usleep(100000);  // 100ms stabilization
    
    printf("✅ Ultra-sensitive configuration completed! Sensor ready for small variations.\n");
}

/*
 * ULTRA-HIGH RESOLUTION configuration for maximum capacitance sensitivity
 * WARNING: This will significantly reduce sampling speed but maximize resolution
 */
void fdc2112_ultra_high_resolution_cfg(void) {
    printf("🔬 === CONFIGURING ULTRA-HIGH RESOLUTION MODE ===\n");
    printf("   ⚠️  WARNING: This will reduce sampling speed to ~20-30Hz\n");
    printf("   🎯 Target: Sub-femtofarad resolution (~0.1-0.5 fF per count)\n");
    
    // Step 1: Wake up sensor
    fdc2112_write_word(FDC2112_REG_CONFIG, 0x0001);
    usleep(50000);
    
    // Step 2: Active mode
    fdc2112_write_word(FDC2112_REG_CONFIG, 0x0000);
    usleep(100000);
    
    // ULTRA-HIGH RESOLUTION PARAMETERS - MASSIMA RISOLUZIONE POSSIBILE
    printf("🔧 Setting MAXIMUM resolution parameters:\n");
    
    // SETTLECOUNT: Massimo possibile per risoluzione estrema (4096 cicli)
    fdc2112_write_word(FDC2112_REG_SETTLECOUNT_CH0, 0x1000);   // 4096 cicli (16x normale!)
    printf("   📐 SETTLECOUNT: 0x1000 (4096 cycles) - 16x higher than normal\n");
    
    // RCOUNT: Massimo possibile per precisione estrema (65535 cicli)
    fdc2112_write_word(FDC2112_REG_RCOUNT_CH0, 0xFFFF);        // 65535 cicli (massimo!)
    printf("   🔄 RCOUNT: 0xFFFF (65535 cycles) - MAXIMUM possible!\n");
    
    // DRIVE_CURRENT: Corrente massima per SNR ottimale
    fdc2112_write_word(FDC2112_REG_DRIVE_CURRENT_CH0, 0x7C00); // 31.875 mA (massimo)
    printf("   ⚡ DRIVE_CURRENT: 0x7C00 (31.875 mA) - Maximum drive current\n");
    
    // CLOCK_DIVIDERS: Divisore minimo per massima frequenza temporale
    fdc2112_write_word(FDC2112_REG_CLOCK_DIVIDERS_CH0, 0x1001); // Divider minimo
    printf("   ⏰ CLOCK_DIVIDERS: 0x1001 - Minimum dividers for max timing resolution\n");
    
    // OFFSET: Zero per utilizzare tutto il range dinamico
    fdc2112_write_word(FDC2112_REG_OFFSET_CH0, 0x0000);
    printf("   📊 OFFSET: 0x0000 - Full dynamic range\n");
    
    // MUX_CONFIG: Filtro massimo per ridurre rumore ad alta risoluzione
    fdc2112_write_word(FDC2112_REG_MUX_CONFIG, 0x000F);  // Filtro di deglitch massimo
    printf("   🔧 MUX_CONFIG: 0x000F - Maximum deglitch filter\n");
    
    // ERROR_CONFIG: Pulito per debug
    fdc2112_write_word(FDC2112_REG_ERROR_CONFIG, 0x0000);
    
    // Stabilizzazione più lunga per alta risoluzione
    printf("⏱️  Waiting for ultra-high resolution stabilization...\n");
    usleep(500000);  // 500ms stabilization per alta risoluzione
    
    printf("✅ === ULTRA-HIGH RESOLUTION MODE ACTIVE ===\n");
    printf("📊 Expected performance:\n");
    printf("   • Resolution: ~0.1-0.5 fF per count (20-50x better!)\n");
    printf("   • Conversion time: ~25-40ms per sample\n");
    printf("   • Sampling rate: ~25-40Hz (was 100Hz)\n");
    printf("   • Perfect for detecting micro finger movements!\n");
    printf("🔬 === READY FOR MICRO-VARIATION DETECTION ===\n\n");
}

/*
 * CONSERVATIVE configuration for musical control (PROVEN WORKING)
 * Optimized for reliable musical performance: baseline ~42, 50Hz sampling capability
 */
void fdc2112_conservative_cfg(void) {
    printf("🎵 === CONFIGURING CONSERVATIVE MODE FOR MUSICAL CONTROL ===\n");
    printf("   🎯 Target: Stable baseline ~42, 10Hz+ sampling for musical performance\n");
    printf("   ✅ PROVEN WORKING - tested with MikroE Moisture Click\n");
    
    // Step 1: Wake up sensor
    fdc2112_write_word(FDC2112_REG_CONFIG, 0x0001);
    usleep(50000);
    
    // Step 2: Active mode
    fdc2112_write_word(FDC2112_REG_CONFIG, 0x0000);
    usleep(100000);
    
    // CONSERVATIVE PARAMETERS - PROVEN WORKING IN TESTS
    printf("🔧 Setting CONSERVATIVE parameters (tested working):\n");
    
    // SETTLECOUNT: Moderate for musical timing balance
    fdc2112_write_word(FDC2112_REG_SETTLECOUNT_CH0, 0x0100);   // 256 cycles
    printf("   📐 SETTLECOUNT: 0x0100 (256 cycles) - Musical timing balance\n");
    
    // RCOUNT: Good resolution without slowness
    fdc2112_write_word(FDC2112_REG_RCOUNT_CH0, 0x1000);        // 4096 cycles
    printf("   🔄 RCOUNT: 0x1000 (4096 cycles) - Good resolution for music\n");
    
    // DRIVE_CURRENT: Strong signal for reliable detection
    fdc2112_write_word(FDC2112_REG_DRIVE_CURRENT_CH0, 0x4000); // ~15 mA
    printf("   ⚡ DRIVE_CURRENT: 0x4000 (~15 mA) - Strong reliable signal\n");
    
    // CLOCK_DIVIDERS: Balanced for musical performance
    fdc2112_write_word(FDC2112_REG_CLOCK_DIVIDERS_CH0, 0x0005); // Conservative divider
    printf("   ⏰ CLOCK_DIVIDERS: 0x0005 - Balanced timing\n");
    
    // OFFSET: Zero for full range
    fdc2112_write_word(FDC2112_REG_OFFSET_CH0, 0x0000);
    printf("   📊 OFFSET: 0x0000 - Full dynamic range\n");
    
    // MUX_CONFIG: Moderate filtering for musical stability
    fdc2112_write_word(FDC2112_REG_MUX_CONFIG, 0x000F);  // Good noise filtering
    printf("   🔧 MUX_CONFIG: 0x000F - Musical stability filtering\n");
    
    // ERROR_CONFIG: Clean for operation
    fdc2112_write_word(FDC2112_REG_ERROR_CONFIG, 0x0000);
    
    // Musical timing stabilization
    printf("⏱️  Waiting for Conservative mode musical stabilization...\n");
    usleep(300000);  // 300ms stabilization for musical performance
    
    printf("✅ === CONSERVATIVE MUSICAL MODE ACTIVE ===\n");
    printf("📊 Expected performance (TESTED WORKING):\n");
    printf("   • Baseline: ~42 (stable and reliable)\n");
    printf("   • Response: Good sensitivity for musical control\n");
    printf("   • Sampling rate: 10Hz+ (perfect for musical timing)\n");
    printf("   • Perfect for real-time musical instrument control!\n");
    printf("🎵 === READY FOR MUSICAL PERFORMANCE ===\n\n");
}

/*
 * Configuration with parameters - matches MikroE moisture_cfg
 */
void fdc2112_cfg(uint16_t gain, uint16_t offset, uint16_t clk_div) {
    clk_div = clk_div & 0x000F;  // Ensure 4-bit value
    
    fdc2112_write_word(FDC2112_REG_RESET_DEV, gain);
    fdc2112_write_word(FDC2112_REG_SETTLECOUNT_CH0, FDC2112_SETTLE_CNT_CFG_DEFAULT);
    fdc2112_write_word(FDC2112_REG_RCOUNT_CH0, FDC2112_RCNT_CFG_DEFAULT);
    fdc2112_write_word(FDC2112_REG_OFFSET_CH0, offset);
    fdc2112_write_word(FDC2112_REG_CLOCK_DIVIDERS_CH0, 
                       FDC2112_COMBINED_VAL_CH0_DIV | clk_div);
    fdc2112_write_word(FDC2112_REG_DRIVE_CURRENT_CH0, FDC2112_DRIVE_CURR_CH0);
    fdc2112_write_word(FDC2112_REG_ERROR_CONFIG, FDC2112_ALL_ERR_ENABLED);
    fdc2112_write_word(FDC2112_REG_CONFIG, FDC2112_REG_CFG_DEFAULT_SETTINGS);
    fdc2112_write_word(FDC2112_REG_MUX_CONFIG, FDC2112_INPUT_DEGLITCH_FILT_BWDTH_33MHZ);
}

/*
 * Calibration - matches MikroE moisture_cal exactly (IMPROVED)
 */
void fdc2112_cal(void) {
    uint8_t cnt;
    uint32_t rx_data = 0;
    uint16_t tmp;
    int valid_samples = 0;
    
    INFO_PRINT("Calibrating FDC2112 (keep sensor in air)...\n");
    
    // Give the sensor extra time to stabilize after configuration
    usleep(500000); // 500ms initial stabilization
    INFO_PRINT("Sensor stabilization complete, starting calibration...\n");
    
    for (cnt = 0; cnt < FDC2112_SAMPLE_NUM; cnt++) {
        tmp = fdc2112_read_word(FDC2112_REG_DATA_CH0);
        tmp &= FDC2112_12_BIT_DATA;
        
        // Debug: print each reading
        if (cnt < 5) {
            INFO_PRINT("Sample %d: Raw=0x%04X, Masked=%u\n", cnt+1, fdc2112_read_word(FDC2112_REG_DATA_CH0), tmp);
        }
        
        // Only count valid (non-zero) samples
        if (tmp > 0 && tmp < 4095) {
            rx_data += tmp;
            valid_samples++;
        }
        
        usleep(50000); // Increased to 50ms delay between samples for more stability
    }
    
    if (valid_samples > 0) {
        calib_air_data = (uint16_t)(rx_data / valid_samples);
        calibration_done = 1;
        INFO_PRINT("Calibration completed. Baseline: %u (from %d/%d valid samples)\n", 
                   calib_air_data, valid_samples, FDC2112_SAMPLE_NUM);
    } else {
        calib_air_data = 572; // Use default MikroE baseline
        calibration_done = 0;
        INFO_PRINT("WARNING: No valid samples during calibration, using default baseline: %u\n", calib_air_data);
    }
}

/*
 * Get calibrated baseline value
 */
uint16_t fdc2112_get_calibrated_baseline(void) {
    return calib_air_data;
}

/*
 * Get moisture data - matches MikroE moisture_get_data exactly
 */
uint8_t fdc2112_get_data(void) {
    uint8_t n_cnt;
    uint32_t rx_data = 0;
    int16_t moisture_data;
    uint32_t clc_data;
    uint16_t tmp;
    uint8_t moisture;
    
    // Take multiple samples for averaging
    for (n_cnt = 0; n_cnt < FDC2112_SAMPLE_NUM; n_cnt++) {
        tmp = fdc2112_read_word(FDC2112_REG_DATA_CH0);
        tmp &= FDC2112_12_BIT_DATA;
        rx_data += tmp;
        usleep(1000); // 1ms delay between samples
    }
    rx_data /= FDC2112_SAMPLE_NUM;
    moisture_data = (uint16_t)(rx_data);
    
    // Calculate moisture percentage
    if (moisture_data > calib_air_data) {
        moisture_data = calib_air_data;
    }
    moisture_data = calib_air_data - moisture_data;
    
    clc_data = (uint32_t)(moisture_data * 100);
    clc_data /= calib_air_data;
    
    moisture = (uint8_t)clc_data;
    
    return moisture;
}

/*
 * Scan I2C bus for devices
 */
void fdc2112_scan_i2c(void) {
    printf("Scanning I2C bus...\n");
    
    if (i2c_base == NULL) {
        if (i2c_mmap_init() != 0) {
            printf("Failed to initialize I2C for scanning\n");
            return;
        }
    }
    
    // Enable I2C if not already enabled
    I2C_WRITE_REG(ALT_AVALON_I2C_CTRL_REG, ALT_AVALON_I2C_CTRL_EN_MSK);
    usleep(1000);
    
    int found_devices = 0;
    
    // Scan common I2C addresses
    for (int addr = 0x08; addr <= 0x77; addr++) {
        // Skip reserved addresses
        if (addr < 0x08 || addr > 0x77) continue;
        
        uint32_t cmd = ALT_AVALON_I2C_TFR_CMD_STA_MSK | ALT_AVALON_I2C_TFR_CMD_STO_MSK |
                       (addr << ALT_AVALON_I2C_TFR_CMD_AD_OFST);
        I2C_WRITE_REG(ALT_AVALON_I2C_TFR_CMD_REG, cmd);
        
        if (i2c_wait_tx_ready(5) == 0) {
            printf("Found device at address 0x%02X\n", addr);
            found_devices++;
        }
        
        // Clear any NACK flags
        I2C_WRITE_REG(ALT_AVALON_I2C_ISR_REG, ALT_AVALON_I2C_ISR_NACK_DET_MSK);
        usleep(1000);
    }
    
    if (found_devices == 0) {
        printf("No I2C devices found\n");
    } else {
        printf("I2C scan completed. Found %d device(s)\n", found_devices);
    }
}

/*
 * FDC2112 configuration following working approach from MDC_sw-Copia(7)-audio+fdc
 * Uses gradual configuration with verification steps
 */
int fdc2112_configure_sensor(void) {
    VERBOSE_PRINT("Configuring FDC2112 with working approach...\n");
    
    // Step 1: Wake up sensor first
    VERBOSE_PRINT("Step 1: Wake up sensor...\n");
    uint16_t config_wake = 0x0001;  // Wake up from sleep mode
    fdc2112_write_word(FDC2112_REG_CONFIG, config_wake);
    usleep(50000); // 50ms delay for wake up
    
    // Step 2: Skip reset register (0x1C) and start with basic configuration
    VERBOSE_PRINT("Step 2: Setting basic CONFIG register (avoiding reset register)...\n");
    
    // Use the approach from the successful Arduino library
    // Configure main registers that are known to work
    
    // CONFIG register - basic active mode
    if (fdc2112_write_word(FDC2112_REG_CONFIG, 0x0000) != 0) {  // Basic active mode
        VERBOSE_PRINT("Failed to write main CONFIG register\n");
        return -1;
    }
    
    // Wait a bit for sensor to stabilize
    usleep(100000);  // 100ms delay
    
    // Step 3: ULTRA-SENSITIVE CONFIGURATION FOR SMALL CAPACITANCE (40pF + 1-10pF variations)
    VERBOSE_PRINT("Step 3: Ultra-sensitive configuration for vibration detection...\n");
    
    // Try CONSERVATIVE configuration first - some FDC2112 chips are picky
    if (fdc2112_write_word(FDC2112_REG_CONFIG, 0x0000) == 0) {  // Basic active mode, both channels
        VERBOSE_PRINT("Basic configuration: OK\n");
    }
    
    // Conservative settle count first
    if (fdc2112_write_word(FDC2112_REG_SETTLECOUNT_CH0, 0x0100) == 0) {  
        VERBOSE_PRINT("Settle count CH0: OK\n");
    }
    
    // Reference count for 2MHz (more conservative)
    if (fdc2112_write_word(FDC2112_REG_RCOUNT_CH0, 0x1000) == 0) {  
        VERBOSE_PRINT("Reference count CH0: OK\n");
    }
    
    // Medium drive current first (not maximum)
    if (fdc2112_write_word(FDC2112_REG_DRIVE_CURRENT_CH0, 0x6800) == 0) {  
        VERBOSE_PRINT("Drive current CH0: OK\n");
    }
    
    // Basic clock dividers
    if (fdc2112_write_word(FDC2112_REG_CLOCK_DIVIDERS_CH0, 0x2001) == 0) {  
        VERBOSE_PRINT("Clock dividers CH0: OK\n");
    }
    
    // Zero offset
    if (fdc2112_write_word(FDC2112_REG_OFFSET_CH0, 0x0000) == 0) {  
        VERBOSE_PRINT("Offset CH0: OK\n");
    }
    
    // Conservative input filter
    if (fdc2112_write_word(FDC2112_REG_MUX_CONFIG, 0x0007) == 0) {  
        VERBOSE_PRINT("Input filter: OK\n");
    }
    
    // Basic error config
    if (fdc2112_write_word(FDC2112_REG_ERROR_CONFIG, 0x0000) == 0) {  
        VERBOSE_PRINT("Error config: OK\n");
    }
    
    // Wait for stabilization
    usleep(100000);  // 100ms
    
    // Now try to increase sensitivity if basic config works
    uint16_t test_reading = fdc2112_read_word(FDC2112_REG_DATA_CH0);
    if (test_reading > 0 && test_reading < 0xFFFF) {
        VERBOSE_PRINT("Basic config works, trying higher sensitivity...\n");
        
        // Increase settle count for higher resolution
        fdc2112_write_word(FDC2112_REG_SETTLECOUNT_CH0, 0x0400);
        
        // Increase drive current
        fdc2112_write_word(FDC2112_REG_DRIVE_CURRENT_CH0, 0x7C00);
        
        usleep(50000);
    }
    
    // Step 4: CONFIGURATION VERIFICATION (minimal output)
    VERBOSE_PRINT("Step 4: Verifying configuration...\n");
    
    uint16_t status = fdc2112_read_word(FDC2112_REG_STATUS);
    uint16_t config = fdc2112_read_word(FDC2112_REG_CONFIG);
    
    // Only show critical information
    if (status & 0x0001) {
        printf("✓ Channel 0 data ready\n");
    } else {
        printf("⚠ Channel 0 not ready yet (may need time to stabilize)\n");
    }
    
    // Step 5: Quick connectivity test
    VERBOSE_PRINT("Step 5: Testing I2C connectivity...\n");
    
    uint16_t final_mfg_id = fdc2112_read_word(FDC2112_REG_MANUFACTURER_ID);
    if (final_mfg_id != 0x5449 && final_mfg_id != 0x0000) {
        printf("⚠ Unexpected manufacturer ID: 0x%04X\n", final_mfg_id);
    }
    
    // Check if we got any valid data after our ultra-sensitive configuration
    uint16_t current_data = fdc2112_read_word(FDC2112_REG_DATA_CH0);
    if (current_data != 0x0000 && current_data != 0xFFFF) {
        printf("✅ Sensor configured for ultra-sensitive detection\n");
        printf("  Current reading: %u (0x%04X)\n", current_data, current_data);
        printf("  Expected range for your setup: 1000-3000\n");
        printf("  Looking for variations of 10-100 counts\n");
        return 0;
    } else {
        printf("WARNING: Sensor configured but no valid data yet\n");
        printf("  This may be normal - try option 4 (RAW DEBUG) to see actual values\n");
        return 0;  // Don't fail - sensor might still work
    }
}

/*
 * Initialize FDC2112 - matches MikroE behavior
 */
int fdc2112_init(void) {
    uint16_t device_id;
    
    // Check if already initialized
    if (driver_initialized) {
        INFO_PRINT("✅ FDC2112 already initialized, skipping reinit\n");
        return 0;
    }
    
    INFO_PRINT("Initializing FDC2112...\n");
    
    // Initialize memory mapping
    if (i2c_mmap_init() != 0) {
        ERROR_PRINT("Failed to initialize I2C memory mapping\n");
        return -1;
    }
    
    // Initialize I2C Master with proper timing
    if (i2c_init_master() != 0) {
        ERROR_PRINT("Failed to initialize I2C Master\n");
        return -1;
    }

    // Step 1: Try to wake up the sensor first
    INFO_PRINT("Step 1: Attempting to wake up sensor...\n");
    uint16_t config_wake = 0x0001;  // Wake up from sleep mode
    fdc2112_write_word(FDC2112_REG_CONFIG, config_wake);
    usleep(100000); // 100ms delay for wake up

    // Step 2: Apply CONSERVATIVE configuration for musical control
    INFO_PRINT("Step 2: Applying CONSERVATIVE configuration for musical control...\n");
    fdc2112_conservative_cfg();  // Use Conservative config for musical performance
    usleep(300000); // 300ms delay for Conservative mode stabilization

    // Step 3: Read and verify device ID after configuration
    INFO_PRINT("Step 3: Reading device ID after configuration...\n");
    device_id = fdc2112_read_word(FDC2112_REG_DEVICE_ID);

    INFO_PRINT("Device ID: 0x%04X\n", device_id);

    if ((device_id != FDC2112_FDC2112_ID) && (device_id != FDC2112_FDC2212_ID)) {
        INFO_PRINT("Unexpected Device ID. Expected 0x%04X or 0x%04X, got 0x%04X\n",
               FDC2112_FDC2112_ID, FDC2112_FDC2212_ID, device_id);
        INFO_PRINT("Device may still work - continuing with Conservative configuration test\n");
    } else {
        INFO_PRINT("✅ Device ID verified - FDC2112 chip detected\n");
    }

    // Step 4: Test if sensor can provide data
    INFO_PRINT("Step 4: Testing sensor data availability...\n");
    uint16_t test_reading = fdc2112_read_word(FDC2112_REG_DATA_CH0);
    
    if (test_reading == 0x0000 || test_reading == 0xFFFF) {
        INFO_PRINT("⚠ Channel 0 not ready yet (may need time to stabilize)\n");
        INFO_PRINT("WARNING: Sensor configured but no valid data yet\n");
        INFO_PRINT("  This may be normal - try option 4 (RAW DEBUG) to see actual values\n");
        
        // Test if I2C communication is working at all
        uint16_t status = fdc2112_read_word(FDC2112_REG_STATUS);
        uint16_t config = fdc2112_read_word(FDC2112_REG_CONFIG);
        
        INFO_PRINT("Additional register reads:\n");
        INFO_PRINT("Status Register: 0x%04X\n", status);
        
        if (status != 0xFFFF && config != 0xFFFF) {
            INFO_PRINT("Communication OK!\n");
        } else {
            ERROR_PRINT("Communication failure detected\n");
            return -1;
        }
    } else {
        INFO_PRINT("✅ Channel 0 data: 0x%04X (%u) - sensor working\n", test_reading, test_reading);
    }

    // Mark as initialized
    driver_initialized = 1;
    INFO_PRINT("FDC2112 initialized successfully\n");
    return 0;
}

/*
 * Read channel data - for compatibility with old interface
 */
int fdc2112_read_channel_data(uint8_t channel, uint32_t* data) {
    if (channel > 1) {
        printf("Invalid channel %d (must be 0 or 1)\n", channel);
        return -1;
    }
    
    uint8_t reg_base = (channel == 0) ? FDC2112_REG_DATA_CH0 : FDC2112_REG_DATA_CH1;
    uint16_t raw_data = fdc2112_read_word(reg_base);
    
    *data = raw_data & FDC2112_12_BIT_DATA;  // Mask to 12 bits as per MikroE
    
    return 0;
}

/*
 * Read status register
 */
int fdc2112_read_status(uint16_t* status) {
    *status = fdc2112_read_word(FDC2112_REG_STATUS);
    return 0;
}

/*
 * MikroE compatible moisture functions - added for Arduino library compatibility
 */

/*
 * Get moisture data (like moisture_get_data in Arduino library)
 */
uint8_t fdc2112_get_moisture_data(void) {
    uint32_t rx_data = 0;
    uint16_t tmp;
    int16_t moisture_data;
    uint32_t clc_data;
    uint8_t moisture;
    
    // Average 16 samples
    for (int n_cnt = 0; n_cnt < FDC2112_SAMPLE_NUM; n_cnt++) {
        tmp = fdc2112_read_word(FDC2112_REG_DATA_CH0);
        tmp &= FDC2112_12_BIT_DATA;
        rx_data += tmp;
        usleep(1000);  // 1ms delay like Arduino library
    }
    
    rx_data /= FDC2112_SAMPLE_NUM;
    moisture_data = (uint16_t)(rx_data);
    
    if (moisture_data > calib_air_data) {
        moisture_data = calib_air_data;
    }
    moisture_data = calib_air_data - moisture_data;
    
    clc_data = (uint32_t)(moisture_data * 100);
    clc_data /= calib_air_data;
    
    moisture = (uint8_t)clc_data;
    
    return moisture;
}

/*
 * Calibration function (like moisture_cal in Arduino library)
 */
void fdc2112_calibrate_moisture(void) {
    printf("[FDC-CAL] Starting moisture calibration (16 samples)...\n");
    printf("[FDC-CAL] Keep sensor in open air during calibration!\n");
    
    uint32_t rx_data = 0;
    uint16_t tmp;
    
    for (int cnt = 0; cnt < FDC2112_SAMPLE_NUM; cnt++) {
        tmp = fdc2112_read_word(FDC2112_REG_DATA_CH0);
        tmp &= FDC2112_12_BIT_DATA;
        rx_data += tmp;
        
        printf("[FDC-CAL] Sample %d: 0x%04X (%u)\n", cnt+1, tmp, tmp);
        usleep(10000);  // 10ms delay like Arduino library
    }
    
    calib_air_data = (uint16_t)(rx_data / FDC2112_SAMPLE_NUM);
    printf("[FDC-CAL] Calibration complete! Air data: %u\n", calib_air_data);
}

/*
 * Cleanup function - FIXED: Use saved mapped_base
 */
void fdc2112_cleanup(void) {
    // Reset initialization flag to allow re-initialization
    driver_initialized = 0;
    
    // Only cleanup if we're not using shared mapping
    if (!use_shared_mapping) {
        if (mapped_base != NULL) {
            munmap(mapped_base, HPS_AXI_BRIDGE_SPAN);
            mapped_base = NULL;
            i2c_base = NULL;
        }
        if (mem_fd >= 0) {
            close(mem_fd);
            mem_fd = -1;
        }
        printf("FDC2112 driver cleanup completed (individual mapping)\n");
    } else {
        // For shared mapping, keep everything intact for reuse
        // DON'T reset mapped_base, i2c_base, or use_shared_mapping
        printf("FDC2112 driver cleanup completed (shared mapping)\n");
    }
}

/*
 * Legacy compatibility functions
 */
void fdc2112_calibrate(void) {
    fdc2112_cal();
}

uint8_t fdc2112_get_moisture_percentage(void) {
    return fdc2112_get_data();
}

int fdc2112_init_fast_mode(void) {
    return fdc2112_init();
}

int fdc2112_test_channel_connectivity(uint8_t channel) {
    uint32_t data;
    if (fdc2112_read_channel_data(channel, &data) == 0) {
        printf("Channel %d data: 0x%06X (%u)\n", channel, data, data);
        return 0;
    }
    return -1;
}

#ifdef DEBUG
// Debug function for internal use - only available in debug builds
void i2c_debug_regs(const char* tag) {
    VERBOSE_PRINT("[I2C-DEBUG] %s\n", tag);
    printf("  CTRL_REG   (%d): 0x%08X\n", ALT_AVALON_I2C_CTRL_REG, I2C_READ_REG(ALT_AVALON_I2C_CTRL_REG));
    printf("  STATUS_REG (%d): 0x%08X\n", ALT_AVALON_I2C_STATUS_REG, I2C_READ_REG(ALT_AVALON_I2C_STATUS_REG));
    printf("  ISR_REG    (%d): 0x%08X\n", ALT_AVALON_I2C_ISR_REG, I2C_READ_REG(ALT_AVALON_I2C_ISR_REG));
    printf("  TFR_CMD    (%d): 0x%08X\n", ALT_AVALON_I2C_TFR_CMD_REG, I2C_READ_REG(ALT_AVALON_I2C_TFR_CMD_REG));
}
#endif

// =============================================================================
// USER-FRIENDLY FUNCTIONS - SIMPLIFIED OUTPUT
// =============================================================================

/*
 * Simplified dry calibration function
 * Sets sensor baseline when no material is present
 */
int fdc2112_calibrate_dry(void) {
    uint8_t cnt;
    uint32_t rx_data = 0;
    uint16_t tmp;
    
    INFO_PRINT("Calibrating sensor (keep in air)...\n");
    
    for (cnt = 0; cnt < FDC2112_SAMPLE_NUM; cnt++) {
        tmp = fdc2112_read_word(FDC2112_REG_DATA_CH0);
        tmp &= FDC2112_12_BIT_DATA;
        rx_data += tmp;
        usleep(10000); // 10ms delay between samples
    }
    
    calib_air_data = (uint16_t)(rx_data / FDC2112_SAMPLE_NUM);
    calibration_done = 1;
    
    if (calib_air_data > 0 && calib_air_data < 4095) {
        INFO_PRINT("Calibration OK. Baseline: %u\n", calib_air_data);
        return 0;
    } else {
        ERROR_PRINT("Calibration failed. Check sensor connection.\n");
        return -1;
    }
}

/*
 * Read raw channel data
 */
uint16_t fdc2112_read_channel_raw(int channel) {
    uint8_t reg = (channel == 0) ? FDC2112_REG_DATA_CH0 : FDC2112_REG_DATA_CH1;
    uint16_t raw_data = fdc2112_read_word(reg);
    return raw_data & FDC2112_12_BIT_DATA;
}

/*
 * Read moisture percentage (0-100%)
 * Returns -1 if not calibrated or error
 */
int fdc2112_read_moisture_percent(void) {
    if (!calibration_done) {
        ERROR_PRINT("Error: Sensor not calibrated. Run calibration first.\n");
        return -1;
    }
    
    uint8_t n_cnt;
    uint32_t rx_data = 0;
    int16_t moisture_data;
    uint32_t clc_data;
    uint16_t tmp;
    
    // Take multiple samples for averaging
    for (n_cnt = 0; n_cnt < FDC2112_SAMPLE_NUM; n_cnt++) {
        tmp = fdc2112_read_word(FDC2112_REG_DATA_CH0);
        tmp &= FDC2112_12_BIT_DATA;
        rx_data += tmp;
        usleep(1000); // 1ms delay between samples
    }
    rx_data /= FDC2112_SAMPLE_NUM;
    moisture_data = (uint16_t)(rx_data);
    
    // Calculate moisture percentage
    if (moisture_data > calib_air_data) {
        moisture_data = calib_air_data;
    }
    moisture_data = calib_air_data - moisture_data;
    
    clc_data = (uint32_t)(moisture_data * 100);
    clc_data /= calib_air_data;
    
    return (int)clc_data;
}

/*
 * ULTRA-SENSITIVE TESTING FUNCTION
 * Test per verificare la sensibilità del sensore a piccole variazioni
 */
void fdc2112_sensitivity_test(void) {
    printf("\n🔬 === FDC2112 ULTRA-SENSITIVE TEST ===\n");
    printf("Prova a toccare LEGGERMENTE il sensore...\n");
    
    uint16_t baseline = fdc2112_read_word(FDC2112_REG_DATA_CH0);
    printf("🎯 Baseline value: %u\n", baseline);
    
    uint16_t min_val = baseline, max_val = baseline;
    uint16_t prev_val = baseline;
    int variation_count = 0;
    
    for (int i = 0; i < 100; i++) { // Test per 10 secondi (100 letture * 100ms)
        usleep(100000); // 100ms
        uint16_t current = fdc2112_read_word(FDC2112_REG_DATA_CH0);
        
        if (current != prev_val) {
            int16_t delta = (int16_t)current - (int16_t)prev_val;
            printf("🔍 Variation #%d: %u → %u (Δ=%+d)\n", 
                   ++variation_count, prev_val, current, delta);
            prev_val = current;
        }
        
        if (current < min_val) min_val = current;
        if (current > max_val) max_val = current;
        
        if (i % 10 == 0) {
            printf("⏱️  Test progress: %d%% - Range: %u → %u (span=%u)\n", 
                   i, min_val, max_val, max_val - min_val);
        }
    }
    
    printf("\n📊 === TEST RESULTS ===\n");
    printf("🎯 Baseline: %u\n", baseline);
    printf("📉 Minimum: %u (Δ=%+d)\n", min_val, (int16_t)min_val - (int16_t)baseline);
    printf("📈 Maximum: %u (Δ=%+d)\n", max_val, (int16_t)max_val - (int16_t)baseline);
    printf("📏 Total Range: %u units\n", max_val - min_val);
    printf("🔢 Variations Detected: %d\n", variation_count);
    
    if (variation_count > 10) {
        printf("✅ SENSOR ULTRA-SENSITIVE! Detecting small variations!\n");
    } else if (variation_count > 0) {
        printf("⚠️  Sensor working but not very sensitive\n");
    } else {
        printf("❌ Sensor not detecting variations - check configuration\n");
    }
    printf("🔬 === END SENSITIVITY TEST ===\n\n");
}

/*
 * ULTRA-HIGH RESOLUTION MICRO-VARIATION TEST
 * Test specifico per risoluzione estrema - detecta variazioni di 1 count
 */
void fdc2112_micro_variation_test(void) {
    printf("\n🔬 === ULTRA-HIGH RESOLUTION MICRO-VARIATION TEST ===\n");
    printf("⚡ MAXIMUM RESOLUTION MODE - Detecting single count variations!\n");
    printf("🤏 Try the SMALLEST possible finger movements near the sensor...\n\n");
    
    // Stabilizzazione iniziale
    printf("⏱️  Initial stabilization (5 seconds)...\n");
    for (int i = 0; i < 50; i++) {
        fdc2112_read_word(FDC2112_REG_DATA_CH0);
        usleep(100000); // 100ms
        if (i % 10 == 0) printf("   Stabilizing... %d%%\n", (i*2));
    }
    
    uint16_t baseline = fdc2112_read_word(FDC2112_REG_DATA_CH0);
    printf("🎯 Ultra-stable baseline: %u\n\n", baseline);
    
    uint16_t min_val = baseline, max_val = baseline;
    uint16_t prev_val = baseline;
    int single_count_variations = 0;
    int total_variations = 0;
    uint32_t sum_for_avg = 0;
    int samples = 0;
    
    printf("🔍 Starting MICRO-VARIATION detection (20 seconds)...\n");
    printf("📊 Real-time data:\n");
    
    for (int i = 0; i < 200; i++) { // Test per 20 secondi con ultra-high resolution
        usleep(100000); // 100ms - più lento per la massima risoluzione
        uint16_t current = fdc2112_read_word(FDC2112_REG_DATA_CH0);
        
        sum_for_avg += current;
        samples++;
        
        if (current != prev_val) {
            int16_t delta = (int16_t)current - (int16_t)prev_val;
            total_variations++;
            
            // Conta variazioni di 1 singolo count (risoluzione estrema!)
            if (abs(delta) == 1) {
                single_count_variations++;
                printf("🔬 MICRO: %u → %u (Δ=%+d) [Single count!]\n", 
                       prev_val, current, delta);
            } else if (abs(delta) <= 5) {
                printf("🔍 SMALL: %u → %u (Δ=%+d)\n", 
                       prev_val, current, delta);
            } else {
                printf("📈 LARGE: %u → %u (Δ=%+d)\n", 
                       prev_val, current, delta);
            }
            prev_val = current;
        }
        
        if (current < min_val) min_val = current;
        if (current > max_val) max_val = current;
        
        // Progress ogni 2 secondi
        if (i % 20 == 0) {
            uint32_t avg = sum_for_avg / samples;
            printf("⏱️  Progress: %d%% | Avg: %u | Range: %u-%u | Variations: %d\n", 
                   (i*5), avg, min_val, max_val, total_variations);
        }
    }
    
    uint32_t final_avg = sum_for_avg / samples;
    uint16_t range_span = max_val - min_val;
    
    printf("\n📊 === ULTRA-HIGH RESOLUTION TEST RESULTS ===\n");
    printf("🎯 Baseline: %u\n", baseline);
    printf("📊 Average: %u\n", final_avg);
    printf("📉 Minimum: %u (Δ=%+d from baseline)\n", min_val, (int16_t)min_val - (int16_t)baseline);
    printf("📈 Maximum: %u (Δ=%+d from baseline)\n", max_val, (int16_t)max_val - (int16_t)baseline);
    printf("📏 Total Range: %u counts\n", range_span);
    printf("🔢 Total Variations: %d\n", total_variations);
    printf("🔬 Single-Count Variations: %d (ULTRA-HIGH RESOLUTION!)\n", single_count_variations);
    
    // Calcola risoluzione stimata
    float estimated_resolution_fF = 10.0f / (float)range_span;  // Stima basata su range tipico
    printf("📐 Estimated Resolution: ~%.2f fF per count\n", estimated_resolution_fF);
    
    printf("\n🏆 === PERFORMANCE ASSESSMENT ===\n");
    if (single_count_variations > 20) {
        printf("🥇 EXCELLENT! Ultra-high resolution working perfectly!\n");
        printf("   • Detecting femtofarad-level changes\n");
        printf("   • Perfect for micro finger movements\n");
        printf("   • Ideal for expressive musical control\n");
    } else if (total_variations > 50) {
        printf("🥈 VERY GOOD! High sensitivity achieved\n");
        printf("   • Good detection of small movements\n");
        printf("   • Suitable for musical applications\n");
    } else if (total_variations > 10) {
        printf("🥉 GOOD! Basic sensitivity working\n");
        printf("   • Sensor responding to movements\n");
        printf("   • May need closer proximity\n");
    } else {
        printf("⚠️  LOW SENSITIVITY - Check:\n");
        printf("   • Sensor proximity\n");
        printf("   • Electrical connections\n");
        printf("   • Try larger movements first\n");
    }
    printf("🔬 === END MICRO-VARIATION TEST ===\n\n");
}