/*
 * FDC2112 Driver Header for Altera Avalon I2C Master
 * Based on MikroE Moisture Click library - adapted for DE10-Nano
 * Maintains compatibility with original Arduino/MikroE interface
 */

#ifndef FDC2112_DRIVER_H
#define FDC2112_DRIVER_H

#include <stdint.h>

// Note: Hardware definitions come from hps_0.h - no redefinition needed

// FDC2112 I2C Address (7-bit) - from MikroE library
#define FDC2112_I2C_ADDR 0x2A

// Altera Avalon I2C Master Register Offsets (from altera_avalon_i2c_regs.h)
#define ALT_AVALON_I2C_TFR_CMD_REG    0  // Transfer Command FIFO
#define ALT_AVALON_I2C_RX_DATA_REG    1  // Receive Data FIFO  
#define ALT_AVALON_I2C_CTRL_REG       2  // Control Register
#define ALT_AVALON_I2C_ISER_REG       3  // Interrupt Status Enable Register
#define ALT_AVALON_I2C_ISR_REG        4  // Interrupt Status Register
#define ALT_AVALON_I2C_STATUS_REG     5  // Status Register

// Transfer Command Register bits (from official Altera documentation)
#define ALT_AVALON_I2C_TFR_CMD_STA_MSK    (1 << 9)  // Generate START
#define ALT_AVALON_I2C_TFR_CMD_STO_MSK    (1 << 8)  // Generate STOP
#define ALT_AVALON_I2C_TFR_CMD_AD_OFST    1         // Address field offset
#define ALT_AVALON_I2C_TFR_CMD_RW_D_MSK   (1 << 0)  // Read/Write bit

// Control Register bits
#define ALT_AVALON_I2C_CTRL_EN_MSK        (1 << 0)  // Enable I2C Master
#define ALT_AVALON_I2C_CTRL_BUS_SPEED_MSK (1 << 1)  // Bus speed (0=100kHz, 1=400kHz)

// Interrupt Status Register bits
#define ALT_AVALON_I2C_ISR_TX_READY_MSK   (1 << 0)
#define ALT_AVALON_I2C_ISR_RX_READY_MSK   (1 << 1)
#define ALT_AVALON_I2C_ISR_NACK_DET_MSK   (1 << 2)
#define ALT_AVALON_I2C_ISR_ARBLOST_DET_MSK (1 << 3)

// Status Register bits
#define ALT_AVALON_I2C_STATUS_BUSY_MSK    (1 << 0)
#define ALT_AVALON_I2C_STATUS_AL_MSK      (1 << 1)  // Arbitration Lost
#define ALT_AVALON_I2C_STATUS_TIP_MSK     (1 << 2)  // Transfer in Progress

// FDC2112 Register Map (Texas Instruments FDC2112 datasheet)
#define FDC2112_REG_DATA_CH0         0x00  // 12-bit data, single register
#define FDC2112_REG_DATA_CH1         0x02  // 12-bit data, single register
#define FDC2112_REG_RCOUNT_CH0       0x08
#define FDC2112_REG_RCOUNT_CH1       0x09
#define FDC2112_REG_OFFSET_CH0       0x0C
#define FDC2112_REG_OFFSET_CH1       0x0D
#define FDC2112_REG_SETTLECOUNT_CH0  0x10
#define FDC2112_REG_SETTLECOUNT_CH1  0x11
#define FDC2112_REG_CLOCK_DIVIDERS_CH0 0x14
#define FDC2112_REG_CLOCK_DIVIDERS_CH1 0x15
#define FDC2112_REG_STATUS           0x18
#define FDC2112_REG_ERROR_CONFIG     0x19
#define FDC2112_REG_CONFIG           0x1A
#define FDC2112_REG_MUX_CONFIG       0x1B
#define FDC2112_REG_RESET_DEV        0x1C
#define FDC2112_REG_DRIVE_CURRENT_CH0 0x1E
#define FDC2112_REG_DRIVE_CURRENT_CH1 0x1F
#define FDC2112_REG_MANUFACTURER_ID  0x7E
#define FDC2112_REG_DEVICE_ID        0x7F

// MikroE Moisture Click constants - exactly as in original library
#define FDC2112_SAMPLE_NUM                   16
#define FDC2112_12_BIT_DATA                  0x0FFF

// Device IDs
#define FDC2112_FDC2112_ID                   0x3054
#define FDC2112_FDC2212_ID                   0x3055

// Reset device and gain settings
#define FDC2112_RESET_DEVICE                 0x8000
#define FDC2112_OUTPUT_GAIN_x1               0x0000
#define FDC2112_OUTPUT_GAIN_x4               0x0200
#define FDC2112_OUTPUT_GAIN_x8               0x0400
#define FDC2112_OUTPUT_GAIN_x16              0x0600

// Default offset
#define FDC2112_DEFAULT_OFFSET               0x00AA

// Device settings (from MikroE library)
#define FDC2112_SETTLE_CNT_CFG_DEFAULT       0x0064
#define FDC2112_RCNT_CFG_DEFAULT             0x010F
#define FDC2112_COMBINED_VAL_CH0_DIV         0x2001
#define FDC2112_DRIVE_CURR_CH0               0x7C00
#define FDC2112_ALL_ERR_ENABLED              0xFFFF
#define FDC2112_REG_CFG_DEFAULT_SETTINGS     0x0000
#define FDC2112_INPUT_DEGLITCH_FILT_BWDTH_33MHZ  0x0007

// Clock dividers
#define FDC2112_CLOCK_DIVIDERS_x1            0x0001
#define FDC2112_CLOCK_DIVIDERS_x2            0x0002
#define FDC2112_CLOCK_DIVIDERS_x3            0x0003
#define FDC2112_CLOCK_DIVIDERS_x4            0x0004
#define FDC2112_CLOCK_DIVIDERS_x5            0x0005
#define FDC2112_CLOCK_DIVIDERS_x6            0x0006
#define FDC2112_CLOCK_DIVIDERS_x7            0x0007
#define FDC2112_CLOCK_DIVIDERS_x8            0x0008
#define FDC2112_CLOCK_DIVIDERS_x9            0x0009
#define FDC2112_CLOCK_DIVIDERS_x10           0x000A
#define FDC2112_CLOCK_DIVIDERS_x11           0x000B
#define FDC2112_CLOCK_DIVIDERS_x12           0x000C
#define FDC2112_CLOCK_DIVIDERS_x13           0x000D
#define FDC2112_CLOCK_DIVIDERS_x14           0x000E
#define FDC2112_CLOCK_DIVIDERS_x15           0x000F
#define FDC2112_CLOCK_DIVIDERS_x4            0x0004
#define FDC2112_CLOCK_DIVIDERS_x5            0x0005
#define FDC2112_CLOCK_DIVIDERS_x6            0x0006
#define FDC2112_CLOCK_DIVIDERS_x7            0x0007
#define FDC2112_CLOCK_DIVIDERS_x8            0x0008
#define FDC2112_CLOCK_DIVIDERS_x9            0x0009
#define FDC2112_CLOCK_DIVIDERS_x10           0x000A
#define FDC2112_CLOCK_DIVIDERS_x11           0x000B
#define FDC2112_CLOCK_DIVIDERS_x12           0x000C
#define FDC2112_CLOCK_DIVIDERS_x13           0x000D
#define FDC2112_CLOCK_DIVIDERS_x14           0x000E
#define FDC2112_CLOCK_DIVIDERS_x15           0x000F

// Legacy expected values for backward compatibility
#define FDC2112_MANUFACTURER_ID_VALUE 0x5449  // "TI"
#define FDC2112_DEVICE_ID_VALUE       0x3055  // FDC2112/FDC2212

// Function prototypes - Core MikroE-compatible functions
int fdc2112_init(void);
int fdc2112_write_word(uint8_t reg, uint16_t data_in);
uint16_t fdc2112_read_word(uint8_t reg);
void fdc2112_soft_reset(void);
void fdc2112_default_cfg(void);
void fdc2112_ultra_high_resolution_cfg(void);  // NEW: Maximum resolution configuration
void fdc2112_conservative_cfg(void);  // NEW: Conservative configuration for musical control
void fdc2112_cfg(uint16_t gain, uint16_t offset, uint16_t clk_div);
void fdc2112_cal(void);
uint8_t fdc2112_get_data(void);
void fdc2112_scan_i2c(void);
void fdc2112_cleanup(void);

// Calibration data access
uint16_t fdc2112_get_calibrated_baseline(void);

// Simple calibration function
int fdc2112_calibrate_dry(void);

// User-friendly functions with simplified output
uint16_t fdc2112_read_channel_raw(int channel);
int fdc2112_read_moisture_percent(void);

// Shared memory management functions
void fdc2112_set_shared_mapping(void* shared_axi_base);

// I2C debug and initialization functions
// DEBUG FUNCTIONS REMOVED - use core functions only
int fdc2112_configure_sensor(void);
void fdc2112_set_timing(uint16_t scl_low, uint16_t scl_high, uint16_t sda_hold);

// MikroE compatible functions (based on Arduino library)
uint8_t fdc2112_get_moisture_data(void);
void fdc2112_calibrate_moisture(void);

// Legacy register access functions for backward compatibility
int fdc2112_read_register(uint8_t reg_addr, uint16_t* value);
int fdc2112_write_register(uint8_t reg_addr, uint16_t value);
int fdc2112_read_channel_data(uint8_t channel, uint32_t* data);
int fdc2112_read_status(uint16_t* status);

// Sensitivity testing function
void fdc2112_sensitivity_test(void);
void fdc2112_micro_variation_test(void);  // NEW: Ultra-high resolution test

// Legacy compatibility functions for main.c
void fdc2112_calibrate(void);
uint8_t fdc2112_get_moisture_percentage(void);
int fdc2112_init_fast_mode(void);
int fdc2112_test_channel_connectivity(uint8_t channel);

// Cleanup function
void fdc2112_cleanup(void);

// Debug function prototype (for internal/diagnostic use)
#ifdef __cplusplus
extern "C" {
#endif
#ifdef DEBUG
void i2c_debug_regs(const char* tag);
#endif
#ifdef __cplusplus
}
#endif

#endif // FDC2112_DRIVER_H
