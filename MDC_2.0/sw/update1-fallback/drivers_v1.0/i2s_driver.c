/*
 * Simplified I2S Driver for PCM5102A DAC
 * Version: 2025.09.11 - Essential functions only
 * 
 * CORE FUNCTIONS ONLY:
 * - Initialization and cleanup
 * - Hardware data request checking
 * - Audio sample transmission
 * - PCM5102A configuration
 */

#define _GNU_SOURCE

#include "i2s_driver.h"
#include "hps_0.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <stdint.h>
#include <math.h>
#include <time.h>
#include <string.h>

// ===== GLOBAL VARIABLES =====
static void *virtual_base = MAP_FAILED;
static void *i2s_base = NULL;
static int fd = -1;
static int use_shared_mapping = 0;

// ===== CORE REGISTER ACCESS =====
uint32_t i2s_read_reg(uint32_t offset) {
    if (!i2s_base) {
        printf("⚠️ I2S base is NULL for read!\n");
        return 0xFFFFFFFF;
    }
    
    volatile uint32_t *reg = (volatile uint32_t*)((char*)i2s_base + offset);
    return *reg;
}

void i2s_write_reg(uint32_t offset, uint32_t value) {
    if (!i2s_base) {
        printf("⚠️ I2S base is NULL for write!\n");
        return;
    }
    
    volatile uint32_t *reg = (volatile uint32_t*)((char*)i2s_base + offset);
    *reg = value;
}

// ===== SHARED MEMORY SUPPORT =====
void i2s_set_shared_mapping(void* shared_axi_base) {
    if (shared_axi_base) {
        use_shared_mapping = 1;
        i2s_base = (void*)((char*)shared_axi_base + I2S_INTERFACE_0_BASE);
        printf("✅ I2S using SHARED memory mapping\n");
        printf("   • Shared AXI base: %p\n", shared_axi_base);
        printf("   • I2S base: %p (offset 0x%X)\n", i2s_base, I2S_INTERFACE_0_BASE);
    }
}

// ===== INITIALIZATION =====
int i2s_init(void) {
    if (use_shared_mapping) {
        printf("✅ I2S using SHARED memory mapping (already initialized)\n");
        return 0;
    }

    // Open memory device
    fd = open("/dev/mem", O_RDWR | O_SYNC);
    if (fd == -1) {
        printf("❌ Failed to open /dev/mem\n");
        return -1;
    }

    // Map HPS AXI bridge
    virtual_base = mmap(NULL, HPS_AXI_BRIDGE_SPAN, PROT_READ | PROT_WRITE, 
                       MAP_SHARED, fd, HPS_AXI_BRIDGE_BASE);
    if (virtual_base == MAP_FAILED) {
        printf("❌ Failed to map HPS AXI bridge\n");
        close(fd);
        return -1;
    }

    // Calculate I2S base address
    i2s_base = (void*)((char*)virtual_base + I2S_INTERFACE_0_BASE);
    
    printf("✅ I2S memory mapping initialized\n");
    printf("   • Virtual base: %p\n", virtual_base);
    printf("   • I2S base: %p\n", i2s_base);
    
    // Configure I2S for PCM5102A
    i2s_configure_for_adafruit_pcm5102a();
    
    return 0;
}

void i2s_cleanup(void) {
    printf("🧹 Pulizia driver I2S...\n");
    
    if (i2s_base) {
        // Reset I2S module
        i2s_write_reg(REG_CONFIG, 0x00000000);
        i2s_write_reg(REG_CONTROL, 0x00000000);
    }
    
    if (!use_shared_mapping) {
        if (virtual_base != MAP_FAILED) {
            munmap(virtual_base, HPS_AXI_BRIDGE_SPAN);
            virtual_base = MAP_FAILED;
        }
        
        if (fd != -1) {
            close(fd);
            fd = -1;
        }
    }
    
    i2s_base = NULL;
    printf("✓ I2S driver cleanup complete %s\n", use_shared_mapping ? "(shared mapping)" : "");
}

// ===== HARDWARE DATA REQUEST CHECK =====
int i2s_hardware_data_requested(void) {
    if (!i2s_base) {
        return 0;
    }
    
    uint32_t status = i2s_read_reg(REG_STATUS);
    
    // Check essential conditions only
    int data_request_active = (status & I2S_STATUS_DATA_REQUEST) != 0;
    int i2s_active = (status & I2S_STATUS_I2S_ACTIVE) != 0;
    
    // DEBUG: Print status periodically
    static int debug_counter = 0;
    debug_counter++;
    if (debug_counter >= 48000) {
        int audio_clk_valid = (status & I2S_STATUS_AUDIO_CLK_VALID) != 0;
        int cross_domain_ok = (status & I2S_STATUS_CROSS_DOMAIN_OK) != 0;
        printf("🔍 I2S STATUS: 0x%08X - data_req=%d, active=%d, clk_valid=%d, cross_domain=%d\n", 
               status, data_request_active, i2s_active, audio_clk_valid, cross_domain_ok);
        debug_counter = 0;
    }
    
    return data_request_active && i2s_active;
}

// ===== HARDWARE-SYNCHRONIZED BLOCKING WAIT =====
int i2s_wait_for_hardware_request(int keep_running_flag) {
    if (!i2s_base) {
        return 0;
    }
    
    int timeout_counter = 0;  // Non-static: reset each call
    int debug_counter = 0;    // Non-static: reset each call
    
    // STRICT TIMEOUT: Only try for 1 second maximum
    while (keep_running_flag && timeout_counter < 1000000) {
        uint32_t status = i2s_read_reg(REG_STATUS);
        
        int data_request_active = (status & I2S_STATUS_DATA_REQUEST) != 0;
        int i2s_active = (status & I2S_STATUS_I2S_ACTIVE) != 0;
        int audio_clk_valid = (status & I2S_STATUS_AUDIO_CLK_VALID) != 0;
        int cross_domain_ok = (status & I2S_STATUS_CROSS_DOMAIN_OK) != 0;
        
        // DEBUG: Print status every 100ms
        debug_counter++;
        if (debug_counter >= 100000) { // ~100ms at 1µs intervals
            printf("🔍 I2S WAIT STATUS: 0x%08X - data_req=%d, active=%d, clk_valid=%d, cross_domain=%d\n", 
                   status, data_request_active, i2s_active, audio_clk_valid, cross_domain_ok);
            debug_counter = 0;
        }
        
        // RELAXED CONDITIONS: Accept if I2S is active, even if cross-domain has issues
        if (data_request_active && i2s_active) {
            timeout_counter = 0;
            return 1; // Hardware is ready for data
        }
        
        // STRICT TIMEOUT: Don't wait forever
        timeout_counter++;
        if (timeout_counter >= 1000000) { // 1 second timeout
            printf("⚠️ I2S hardware timeout after 1s - switching to timer mode\n");
            return -1; // Signal to switch to timer mode
        }
        
        // Minimal CPU delay - hardware controls the timing
        usleep(1); // Only 1µs for responsiveness
    }
    
    return 0; // Shutdown requested
}

// ===== I2S HEALTH CHECK =====
int i2s_check_initial_status(void) {
    if (!i2s_base) {
        printf("❌ I2S base not initialized\n");
        return 0;
    }
    
    printf("🔍 I2S HARDWARE DIAGNOSTIC:\n");
    printf("   I2S Base Address: %p\n", i2s_base);
    printf("   Expected Offset: 0x%X\n", I2S_INTERFACE_0_BASE);
    
    uint32_t status = i2s_read_reg(REG_STATUS);
    uint32_t config = i2s_read_reg(REG_CONFIG);
    uint32_t control = i2s_read_reg(REG_CONTROL);
    uint32_t version = i2s_read_reg(REG_VERSION);
    
    int data_request_active = (status & I2S_STATUS_DATA_REQUEST) != 0;
    int i2s_active = (status & I2S_STATUS_I2S_ACTIVE) != 0;
    int audio_clk_valid = (status & I2S_STATUS_AUDIO_CLK_VALID) != 0;
    int cross_domain_ok = (status & I2S_STATUS_CROSS_DOMAIN_OK) != 0;
    
    printf("🔍 I2S REGISTER DUMP:\n");
    printf("   Version: 0x%08X (expected: 0x%08X)\n", version, I2S_HARDWARE_VERSION);
    printf("   Status: 0x%08X\n", status);
    printf("   Config: 0x%08X\n", config);
    printf("   Control: 0x%08X\n", control);
    printf("   Data Request: %s\n", data_request_active ? "YES" : "NO");
    printf("   I2S Active: %s\n", i2s_active ? "YES" : "NO");
    printf("   Audio Clock Valid: %s\n", audio_clk_valid ? "YES" : "NO");
    printf("   Cross Domain OK: %s\n", cross_domain_ok ? "YES" : "NO");
    
    // Check if hardware is present
    if (version == 0x00000000 || version == 0xFFFFFFFF) {
        printf("❌ I2S Hardware NOT DETECTED (version check failed)\n");
        return 0;
    }
    
    // Return 1 if I2S appears to be working
    return i2s_active;
}

// ===== SAMPLE RATE ACCURACY DIAGNOSTICS =====
void i2s_check_sample_rate_accuracy(void) {
    static int sample_count = 0;
    static struct timespec start_time = {0, 0};
    static int timing_initialized = 0;
    
    if (!timing_initialized) {
        clock_gettime(CLOCK_MONOTONIC, &start_time);
        timing_initialized = 1;
        sample_count = 0;
        return;
    }
    
    sample_count++;
    
    // Every second, calculate actual sample rate
    if (sample_count >= 48000) {
        struct timespec current_time;
        clock_gettime(CLOCK_MONOTONIC, &current_time);
        
        double elapsed = (current_time.tv_sec - start_time.tv_sec) + 
                        (current_time.tv_nsec - start_time.tv_nsec) / 1e9;
        
        double actual_rate = sample_count / elapsed;
        double error_percent = ((actual_rate - 48000.0) / 48000.0) * 100.0;
        
        // Removed frequent sample rate logging
        // printf("🎵 SAMPLE RATE CHECK: %.1f Hz (target: 48000 Hz, error: %.2f%%)\n", 
        //        actual_rate, error_percent);
        
        // Reset timing
        start_time = current_time;
        sample_count = 0;
    }
}

// ===== AUDIO OUTPUT =====
void i2s_send_enhanced_stereo_sample(int16_t left_sample, int16_t right_sample) {
    if (!i2s_base) {
        static int error_count = 0;
        if (error_count++ < 5) {
            printf("⚠️ I2S not initialized for audio output!\n");
        }
        return;
    }
    
    // Pack stereo sample (left in upper 16 bits, right in lower 16 bits)
    uint32_t stereo_sample = ((uint32_t)(left_sample & 0xFFFF) << 16) |
                             ((uint32_t)(right_sample & 0xFFFF));
    
    // DEBUG: Track audio data writes
    static int write_counter = 0;
    static int last_non_zero = 0;
    write_counter++;
    
    // Removed frequent audio data logging
    /*
    if (left_sample != 0 || right_sample != 0) {
        if (write_counter - last_non_zero > 48000) {
            printf("🔊 AUDIO DATA: L=%d, R=%d, packed=0x%08X\n", left_sample, right_sample, stereo_sample);
        }
        last_non_zero = write_counter;
    }
    */
    
    // Write to I2S audio data register
    volatile uint32_t *audio_reg = (volatile uint32_t*)((char*)i2s_base + REG_AUDIO_DATA);
    *audio_reg = stereo_sample;
    
    // Removed frequent I2S write logging
    /*
    if (write_counter % 48000 == 0) {
        uint32_t readback = *audio_reg;
        printf("📝 I2S WRITE: addr=%p, wrote=0x%08X, read=0x%08X\n", 
               audio_reg, stereo_sample, readback);
    }
    */
}

// ===== PCM5102A CONFIGURATION =====
void i2s_configure_for_adafruit_pcm5102a(void) {
    printf("🔧 Configuring I²S for Adafruit PCM5102A breakout...\n");
    
    if (!i2s_base) {
        printf("❌ I2S not initialized for configuration\n");
        return;
    }
    
    // Reset configuration first
    printf("🔧 Resetting I2S configuration...\n");
    i2s_write_reg(REG_CONFIG, 0x00000000);
    i2s_write_reg(REG_CONTROL, 0x00000000);
    usleep(10000); // 10ms delay for reset
    
    // Configure for PCM5102A (48kHz, 16-bit, I2S master with Audio PLL)
    // DUAL CLOCK DOMAIN: Use dedicated 12.288MHz Audio PLL for precision
    uint32_t config = I2S_CLOCK_RATIO |           // 16 - Clock ratio for Audio PLL
                     I2S_RESOLUTION_16 |         // 16-bit resolution  
                     I2S_SAMPLE_RATE_48K |       // 48kHz sample rate
                     I2S_MASTER_MODE |           // Master mode
                     I2S_ENABLE |                // Enable I2S
                     I2S_USE_AUDIO_PLL;          // Use Audio PLL for precision
    
    printf("🔍 Writing CONFIG: 0x%08X\n", config);
    i2s_write_reg(REG_CONFIG, config);
    
    // Verify configuration write
    uint32_t config_readback = i2s_read_reg(REG_CONFIG);
    printf("🔍 CONFIG readback: 0x%08X (expected: 0x%08X)\n", config_readback, config);
    
    if (config_readback != config) {
        printf("❌ CONFIG write FAILED! Hardware may not be responding\n");
        return;
    }
    
    // Wait for configuration to settle
    usleep(10000); // 10ms delay
    
    // Start I2S transmission
    uint32_t control = I2S_CTRL_START;
    printf("🔍 Writing CONTROL: 0x%08X\n", control);
    i2s_write_reg(REG_CONTROL, control);
    
    // Verify control write  
    uint32_t control_readback = i2s_read_reg(REG_CONTROL);
    printf("🔍 CONTROL readback: 0x%08X (expected: 0x%08X)\n", control_readback, control);
    
    // Wait for I2S to start
    usleep(10000); // 10ms delay
    
    // Check final status
    uint32_t status = i2s_read_reg(REG_STATUS);
    printf("🔍 Final STATUS: 0x%08X\n", status);
    
    printf("✅ PCM5102A configuration completed\n");
    printf("   • Config: 0x%08X, Control: 0x%08X, Status: 0x%08X\n", 
           config_readback, control_readback, status);
}
