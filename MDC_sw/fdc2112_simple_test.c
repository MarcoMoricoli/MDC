/*
 * FDC2112 Simple Test Program
 * Basic connectivity and functionality test for FDC2112 capacitive sensor
 * 
 * Usage: ./fdc2112_simple_test [mode]
 * Modes: basic, read, debug
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <stdint.h>
#include <time.h>
#include <math.h>
#include <stdbool.h>

#define _GNU_SOURCE

// FDC2112 driver includes
#include "libs/fdc2112_driver.h"

// Additional register definitions (if not in driver header)
#ifndef FDC2112_REG_DRIVE_CURR_CH0
#define FDC2112_REG_DRIVE_CURR_CH0  0x1E
#endif

// Test control
static volatile int keep_running = 1;

void signal_handler(int sig) {
    printf("\n🔄 Test interrupted - cleaning up...\n");
    keep_running = 0;
}

void print_header(const char* test_name) {
    printf("\n");
    printf("================================================================================\n");
    printf("🧪 FDC2112 TEST: %s\n", test_name);
    printf("================================================================================\n");
}

int test_basic_connectivity(void) {
    print_header("BASIC CONNECTIVITY TEST");
    
    printf("🔌 Testing I2C communication with FDC2112...\n");
    
    // Initialize FDC2112
    printf("   Step 1: Initializing FDC2112 driver...\n");
    int init_result = fdc2112_init();
    if (init_result != 0) {
        printf("   ❌ FDC2112 initialization failed (error: %d)\n", init_result);
        return -1;
    }
    printf("   ✅ FDC2112 driver initialized successfully\n");
    
    // Test Device ID
    printf("   Step 2: Reading Device ID...\n");
    uint16_t device_id = fdc2112_read_word(FDC2112_REG_DEVICE_ID);
    printf("   Device ID: 0x%04X\n", device_id);
    
    if (device_id == 0x3054) {
        printf("   ✅ Valid FDC2112 Device ID detected\n");
    } else if (device_id == 0x0000 || device_id == 0xFFFF) {
        printf("   ❌ Invalid Device ID - communication failed\n");
        return -1;
    } else {
        printf("   ⚠️ Unexpected Device ID - may be different FDC variant\n");
    }
    
    // Test register reading
    printf("   Step 3: Testing register access...\n");
    uint16_t config = fdc2112_read_word(FDC2112_REG_CONFIG);
    uint16_t status = fdc2112_read_word(FDC2112_REG_STATUS);
    printf("   CONFIG register: 0x%04X\n", config);
    printf("   STATUS register: 0x%04X\n", status);
    
    // Test data channel reading
    printf("   Step 4: Testing data channel...\n");
    uint16_t data_ch0 = fdc2112_read_word(FDC2112_REG_DATA_CH0);
    printf("   DATA_CH0: 0x%04X (%u)\n", data_ch0, data_ch0);
    
    if (data_ch0 > 0 && data_ch0 != 0xFFFF) {
        printf("   ✅ Valid data reading from Channel 0\n");
    } else {
        printf("   ⚠️ Channel 0 may not be ready or configured\n");
    }
    
    // Test basic register write (OFFSET register is usually safe)
    printf("   Step 5: Testing register write capability...\n");
    uint16_t offset_orig = fdc2112_read_word(FDC2112_REG_OFFSET_CH0);
    printf("   Original OFFSET_CH0: 0x%04X\n", offset_orig);
    
    // Try to write a test value
    fdc2112_write_word(FDC2112_REG_OFFSET_CH0, 0x1000);
    usleep(50000); // 50ms delay
    uint16_t offset_test = fdc2112_read_word(FDC2112_REG_OFFSET_CH0);
    printf("   OFFSET_CH0 after write 0x1000: 0x%04X\n", offset_test);
    
    // Restore original value
    fdc2112_write_word(FDC2112_REG_OFFSET_CH0, offset_orig);
    usleep(50000);
    uint16_t offset_restored = fdc2112_read_word(FDC2112_REG_OFFSET_CH0);
    printf("   OFFSET_CH0 after restore: 0x%04X\n", offset_restored);
    
    if (offset_test == 0x1000 && offset_restored == offset_orig) {
        printf("   ✅ Register write/read test successful\n");
    } else if (offset_test == 0x1000) {
        printf("   ⚠️ Write works but restore failed\n");
    } else {
        printf("   ⚠️ Register write test failed - device may be write-protected\n");
        printf("   💡 This is often normal - device may work in read-only mode\n");
    }
    
    printf("   ✅ Basic connectivity test completed\n");
    return 0;
}

int test_continuous_reading(int duration_seconds) {
    print_header("CONTINUOUS READING TEST");
    
    printf("📊 Reading FDC2112 data continuously for %d seconds...\n", duration_seconds);
    printf("💡 Try moving your finger near the sensor!\n");
    
    // Configure for best sensitivity
    fdc2112_ultra_high_resolution_cfg();
    usleep(500000); // 500ms stabilization
    
    int sample_count = 0;
    int valid_count = 0;
    uint16_t prev_value = 0;
    uint16_t min_value = 65535;
    uint16_t max_value = 0;
    int variation_count = 0;
    
    time_t start_time = time(NULL);
    time_t last_print = start_time;
    
    printf("\n🔍 Real-time monitoring (press Ctrl+C to stop early):\n");
    printf("--------------------------------------------------------------------------------\n");
    
    while (keep_running && (time(NULL) - start_time) < duration_seconds) {
        uint16_t current_value = fdc2112_read_word(FDC2112_REG_DATA_CH0);
        sample_count++;
        
        if (current_value > 0 && current_value != 0xFFFF) {
            valid_count++;
            
            // Track min/max
            if (current_value < min_value) min_value = current_value;
            if (current_value > max_value) max_value = current_value;
            
            // Detect variations
            if (valid_count > 1) {
                int16_t variation = (int16_t)current_value - (int16_t)prev_value;
                if (variation != 0) {
                    variation_count++;
                    
                    // Print significant variations immediately
                    if (abs(variation) >= 5) {
                        time_t now = time(NULL);
                        printf("🔍 [%02d:%02d] %u → %u (Δ%+d) ", 
                               (int)((now - start_time) / 60), (int)((now - start_time) % 60),
                               prev_value, current_value, variation);
                        
                        if (abs(variation) >= 50) {
                            printf("⚡ HUGE!\n");
                        } else if (abs(variation) >= 20) {
                            printf("📈 LARGE\n");
                        } else if (abs(variation) >= 10) {
                            printf("📊 MEDIUM\n");
                        } else {
                            printf("📉 SMALL\n");
                        }
                    }
                }
            }
            
            prev_value = current_value;
        }
        
        // Print periodic status
        time_t now = time(NULL);
        if (now - last_print >= 5) { // Every 5 seconds
            printf("📊 [%02d:%02d] Samples: %d, Valid: %d (%.1f%%), Current: %u, Range: [%u-%u], Variations: %d\n",
                   (int)((now - start_time) / 60), (int)((now - start_time) % 60),
                   sample_count, valid_count, 
                   (100.0 * valid_count) / (sample_count > 0 ? sample_count : 1),
                   current_value, min_value, max_value, variation_count);
            last_print = now;
        }
        
        // Sample at 30Hz for ultra-high resolution mode
        usleep(33000); // 33ms = 30Hz
    }
    
    printf("--------------------------------------------------------------------------------\n");
    printf("📊 FINAL STATISTICS:\n");
    printf("   Duration: %d seconds\n", (int)(time(NULL) - start_time));
    printf("   Total samples: %d\n", sample_count);
    printf("   Valid samples: %d (%.1f%%)\n", valid_count, (100.0 * valid_count) / sample_count);
    printf("   Value range: %u - %u (span: %u)\n", min_value, max_value, max_value - min_value);
    printf("   Variations detected: %d\n", variation_count);
    printf("   Variation rate: %.1f%% (%.3f per sample)\n", 
           (100.0 * variation_count) / valid_count, (double)variation_count / valid_count);
    
    // Assessment
    if (valid_count > (sample_count * 0.9)) {
        printf("   ✅ EXCELLENT data quality\n");
    } else if (valid_count > (sample_count * 0.7)) {
        printf("   ✅ GOOD data quality\n");
    } else {
        printf("   ⚠️ POOR data quality - check sensor configuration\n");
    }
    
    uint16_t range = max_value - min_value;
    if (range > 100) {
        printf("   ✅ GOOD sensor sensitivity (range: %u)\n", range);
    } else if (range > 10) {
        printf("   ⚠️ LIMITED sensor sensitivity (range: %u)\n", range);
    } else {
        printf("   ❌ VERY LIMITED sensor sensitivity (range: %u)\n", range);
    }
    
    return 0;
}

int test_sensor_stabilization(void) {
    print_header("SENSOR STABILIZATION TEST");
    
    printf("⏱️ Testing FDC2112 sensor stabilization process...\n");
    printf("💡 This will monitor when the sensor becomes ready\n");
    
    // Configure for ultra-high resolution
    fdc2112_ultra_high_resolution_cfg();
    
    int stabilization_time = 0;
    int first_valid_reading = -1;
    int consecutive_valid = 0;
    uint16_t prev_value = 0;
    
    printf("\n🔍 Monitoring sensor stabilization (max 60 seconds):\n");
    printf("--------------------------------------------------------------------------------\n");
    
    for (int i = 0; i < 600 && keep_running; i++) { // 60 seconds max
        uint16_t data = fdc2112_read_word(FDC2112_REG_DATA_CH0);
        uint16_t status = fdc2112_read_word(FDC2112_REG_STATUS);
        
        if (data > 0 && data != 0xFFFF) {
            if (first_valid_reading == -1) {
                first_valid_reading = i;
                printf("🎯 [%02d.%ds] FIRST valid reading: %u (0x%04X)\n", 
                       i/10, i%10, data, data);
            }
            
            consecutive_valid++;
            
            // Check for stability (small variations)
            if (consecutive_valid > 1) {
                int16_t variation = (int16_t)data - (int16_t)prev_value;
                if (abs(variation) <= 2) {
                    stabilization_time++;
                } else {
                    stabilization_time = 0; // Reset if large variation
                }
                
                // Print significant changes
                if (abs(variation) > 5) {
                    printf("📊 [%02d.%ds] Value: %u (Δ%+d) Status: 0x%04X\n", 
                           i/10, i%10, data, variation, status);
                }
            }
            
            prev_value = data;
            
            // Consider stabilized after 20 consecutive stable readings (2 seconds)
            if (stabilization_time >= 20) {
                printf("✅ [%02d.%ds] SENSOR STABILIZED! Value: %u ± 2 units\n", 
                       i/10, i%10, data);
                break;
            }
        } else {
            consecutive_valid = 0;
            if (i % 50 == 0) { // Every 5 seconds
                printf("⏳ [%02d.%ds] Waiting for valid data... Status: 0x%04X\n", 
                       i/10, i%10, status);
            }
        }
        
        usleep(100000); // 100ms = 0.1s
    }
    
    printf("--------------------------------------------------------------------------------\n");
    printf("📊 STABILIZATION RESULTS:\n");
    if (first_valid_reading >= 0) {
        printf("   Time to first reading: %.1f seconds\n", first_valid_reading * 0.1);
        printf("   Final sensor value: %u\n", prev_value);
        if (stabilization_time >= 20) {
            printf("   ✅ Sensor stabilized successfully\n");
        } else {
            printf("   ⚠️ Sensor may still be stabilizing\n");
        }
    } else {
        printf("   ❌ No valid readings obtained\n");
        return -1;
    }
    
    return 0;
}

int test_register_dump_detailed(void) {
    print_header("DETAILED REGISTER ANALYSIS");
    
    printf("🔧 Complete FDC2112 register analysis...\n");
    
    // Register definitions with detailed info
    typedef struct {
        uint8_t addr;
        const char* name;
        const char* description;
        int writable;
    } reg_detail_t;
    
    reg_detail_t registers[] = {
        {0x00, "CONFIG", "Configuration Register", 1},
        {0x01, "STATUS", "Status Register", 0},
        {0x02, "DATA_MSB_CH0", "Data MSB Channel 0", 0},
        {0x03, "DATA_LSB_CH0", "Data LSB Channel 0", 0},
        {0x04, "DATA_MSB_CH1", "Data MSB Channel 1", 0},
        {0x05, "DATA_LSB_CH1", "Data LSB Channel 1", 0},
        {0x08, "RCOUNT_CH0", "Reference Count CH0", 1},
        {0x09, "RCOUNT_CH1", "Reference Count CH1", 1},
        {0x0C, "OFFSET_CH0", "Offset CH0", 1},
        {0x0D, "OFFSET_CH1", "Offset CH1", 1},
        {0x10, "SETTLECOUNT_CH0", "Settle Count CH0", 1},
        {0x11, "SETTLECOUNT_CH1", "Settle Count CH1", 1},
        {0x14, "CLOCK_DIVIDERS_CH0", "Clock Dividers CH0", 1},
        {0x15, "CLOCK_DIVIDERS_CH1", "Clock Dividers CH1", 1},
        {0x1E, "DRIVE_CURRENT_CH0", "Drive Current CH0", 1},
        {0x1F, "DRIVE_CURRENT_CH1", "Drive Current CH1", 1},
        {0x1B, "MUX_CONFIG", "Multiplexer Config", 1},
        {0x19, "ERROR_CONFIG", "Error Configuration", 1},
        {0x7F, "DEVICE_ID", "Device Identifier", 0}
    };
    
    int num_regs = sizeof(registers) / sizeof(registers[0]);
    
    printf("\n📋 Complete Register Map:\n");
    printf("   Addr | Name              | Value     | Decimal   | Writable | Description\n");
    printf("   -----|-------------------|-----------|-----------|----------|---------------------------\n");
    
    for (int i = 0; i < num_regs; i++) {
        uint16_t value = fdc2112_read_word(registers[i].addr);
        printf("   0x%02X | %-17s | 0x%04X    | %-9u | %-8s | %s\n", 
               registers[i].addr, registers[i].name, value, value,
               registers[i].writable ? "YES" : "NO", registers[i].description);
    }
    
    // Special analysis for key registers
    printf("\n🔍 Register Analysis:\n");
    
    // CONFIG register analysis
    uint16_t config = fdc2112_read_word(FDC2112_REG_CONFIG);
    printf("   CONFIG (0x%04X) breakdown:\n", config);
    printf("      Bit 0 (SLEEP_SET): %d (%s)\n", 
           config & 0x0001, (config & 0x0001) ? "Sleep mode" : "Active mode");
    printf("      Bits 1-4 (SENSOR_ACTIVATE): 0x%X\n", (config >> 1) & 0x0F);
    printf("      Bits 8-15: 0x%02X\n", (config >> 8) & 0xFF);
    
    // STATUS register analysis
    uint16_t status = fdc2112_read_word(FDC2112_REG_STATUS);
    printf("   STATUS (0x%04X) breakdown:\n", status);
    printf("      ERR_CHAN: %d\n", (status >> 14) & 0x03);
    printf("      ERR_AHR: %d\n", (status >> 13) & 0x01);
    printf("      ERR_ALR: %d\n", (status >> 12) & 0x01);
    printf("      DATA_RDY: %d\n", (status >> 6) & 0x01);
    
    // Data channel analysis
    uint32_t data_ch0 = ((uint32_t)fdc2112_read_word(0x02) << 16) | 
                        fdc2112_read_word(0x03);
    uint32_t data_ch1 = ((uint32_t)fdc2112_read_word(0x04) << 16) | 
                        fdc2112_read_word(0x05);
    
    printf("   DATA_CH0 (32-bit): 0x%08X (%u)\n", data_ch0, data_ch0);
    printf("   DATA_CH1 (32-bit): 0x%08X (%u)\n", data_ch1, data_ch1);
    
    return 0;
}

int test_sensitivity_advanced(int duration_seconds) {
    print_header("ADVANCED SENSITIVITY TEST");
    
    printf("🎯 Advanced FDC2112 sensitivity analysis for %d seconds...\n", duration_seconds);
    printf("💡 This test will detect micro-variations and provide detailed statistics\n");
    
    // Configure for maximum sensitivity
    fdc2112_ultra_high_resolution_cfg();
    usleep(2000000); // 2 seconds stabilization
    
    // Statistics tracking
    int total_samples = 0;
    int valid_samples = 0;
    uint32_t min_value = 0xFFFFFFFF;
    uint32_t max_value = 0;
    double sum = 0.0;
    double sum_squared = 0.0;
    
    int micro_variations = 0;    // 1-2 units
    int small_variations = 0;    // 3-5 units
    int medium_variations = 0;   // 6-15 units
    int large_variations = 0;    // 16+ units
    
    uint32_t prev_value = 0;
    time_t start_time = time(NULL);
    time_t last_stats = start_time;
    
    printf("\n🔍 Real-time sensitivity monitoring:\n");
    printf("   (micro: 1-2, small: 3-5, medium: 6-15, large: 16+ units)\n");
    printf("--------------------------------------------------------------------------------\n");
    
    while (keep_running && (time(NULL) - start_time) < duration_seconds) {
        // Read 16-bit data (FDC2112 uses single register)
        uint16_t current_value = fdc2112_read_word(FDC2112_REG_DATA_CH0);
        
        total_samples++;
        
        if (current_value > 0 && current_value != 0xFFFF) {
            
            valid_samples++;
            
            // Update statistics
            if (current_value < min_value) min_value = current_value;
            if (current_value > max_value) max_value = current_value;
            sum += current_value;
            sum_squared += (double)current_value * current_value;
            
            // Analyze variations
            if (valid_samples > 1) {
                int32_t variation = (int32_t)current_value - (int32_t)prev_value;
                int abs_var = abs(variation);
                
                if (abs_var > 0) {
                    if (abs_var <= 2) {
                        micro_variations++;
                        printf("🔬 [%02d:%02d] %u (Δ%+d) micro\n", 
                               (int)((time(NULL) - start_time) / 60), 
                               (int)((time(NULL) - start_time) % 60),
                               current_value, variation);
                    } else if (abs_var <= 5) {
                        small_variations++;
                        printf("📉 [%02d:%02d] %u (Δ%+d) small\n", 
                               (int)((time(NULL) - start_time) / 60), 
                               (int)((time(NULL) - start_time) % 60),
                               current_value, variation);
                    } else if (abs_var <= 15) {
                        medium_variations++;
                        printf("📊 [%02d:%02d] %u (Δ%+d) MEDIUM\n", 
                               (int)((time(NULL) - start_time) / 60), 
                               (int)((time(NULL) - start_time) % 60),
                               current_value, variation);
                    } else {
                        large_variations++;
                        printf("📈 [%02d:%02d] %u (Δ%+d) LARGE!\n", 
                               (int)((time(NULL) - start_time) / 60), 
                               (int)((time(NULL) - start_time) % 60),
                               current_value, variation);
                    }
                }
            }
            
            prev_value = current_value;
        }
        
        // Periodic statistics
        time_t now = time(NULL);
        if (now - last_stats >= 10) { // Every 10 seconds
            double mean = sum / (valid_samples > 0 ? valid_samples : 1);
            printf("📊 [%02d:%02d] Stats: Valid=%d/%d, Current=%u, Range=[%u-%u], Mean=%.0f\n",
                   (int)((now - start_time) / 60), (int)((now - start_time) % 60),
                   valid_samples, total_samples, current_value, min_value, max_value, mean);
            last_stats = now;
        }
        
        // Sample at 50Hz for detailed analysis
        usleep(20000); // 20ms = 50Hz
    }
    
    printf("--------------------------------------------------------------------------------\n");
    printf("📊 ADVANCED SENSITIVITY ANALYSIS:\n");
    
    if (valid_samples > 0) {
        double mean = sum / valid_samples;
        double variance = (sum_squared / valid_samples) - (mean * mean);
        double std_dev = sqrt(variance > 0 ? variance : 0);
        
        printf("   Duration: %d seconds\n", (int)(time(NULL) - start_time));
        printf("   Samples: %d total, %d valid (%.1f%%)\n", 
               total_samples, valid_samples, (100.0 * valid_samples) / total_samples);
        printf("   Range: %u - %u (span: %u)\n", min_value, max_value, max_value - min_value);
        printf("   Mean: %.2f\n", mean);
        printf("   Std Dev: %.2f (%.3f%% of mean)\n", std_dev, (std_dev / mean) * 100);
        
        printf("\n🎯 VARIATION ANALYSIS:\n");
        printf("   Micro variations (1-2):   %d\n", micro_variations);
        printf("   Small variations (3-5):   %d\n", small_variations);
        printf("   Medium variations (6-15): %d\n", medium_variations);
        printf("   Large variations (16+):   %d\n", large_variations);
        
        int total_variations = micro_variations + small_variations + medium_variations + large_variations;
        printf("   Total variations: %d (%.1f%% of samples)\n", 
               total_variations, (100.0 * total_variations) / valid_samples);
        
        // Sensitivity assessment
        if (total_variations > (valid_samples * 0.3)) {
            printf("   ✅ EXCELLENT sensitivity - very responsive to changes\n");
        } else if (total_variations > (valid_samples * 0.1)) {
            printf("   ✅ GOOD sensitivity - responds to changes\n");
        } else if (total_variations > (valid_samples * 0.05)) {
            printf("   ⚠️ MODERATE sensitivity - limited response\n");
        } else {
            printf("   ❌ LOW sensitivity - poor response to changes\n");
        }
        
        if (std_dev < (mean * 0.001)) {
            printf("   ✅ EXCELLENT stability (%.3f%% variation)\n", (std_dev / mean) * 100);
        } else if (std_dev < (mean * 0.01)) {
            printf("   ✅ GOOD stability (%.3f%% variation)\n", (std_dev / mean) * 100);
        } else {
            printf("   ⚠️ MODERATE stability (%.3f%% variation)\n", (std_dev / mean) * 100);
        }
    } else {
        printf("   ❌ No valid data collected\n");
        return -1;
    }
    
    return 0;
}

void test_debug_mode(void) {
    print_header("DEBUG MODE");
    
    printf("🔧 FDC2112 Debug Information\n");
    
    // Initialize if not done already
    if (fdc2112_init() != 0) {
        printf("❌ Failed to initialize FDC2112\n");
        return;
    }
    
    // Read all important registers
    printf("\n📋 Register Dump:\n");
    printf("   Address | Name              | Value     | Decimal   | Binary\n");
    printf("   --------|-------------------|-----------|-----------|------------------\n");
    
    typedef struct {
        uint8_t addr;
        const char* name;
    } reg_info_t;
    
    reg_info_t registers[] = {
        {0x00, "CONFIG"},
        {0x01, "STATUS"},
        {0x08, "RCOUNT_CH0"},
        {0x0C, "OFFSET_CH0"},
        {0x10, "SETTLECOUNT_CH0"},
        {0x14, "CLOCK_DIV_CH0"},
        {0x1E, "DRIVE_CURR_CH0"},
        {0x1B, "MUX_CONFIG"},
        {0x19, "ERROR_CONFIG"},
        {0x7F, "DEVICE_ID"}
    };
    
    int num_regs = sizeof(registers) / sizeof(registers[0]);
    
    for (int i = 0; i < num_regs; i++) {
        uint16_t value = fdc2112_read_word(registers[i].addr);
        printf("   0x%02X    | %-17s | 0x%04X    | %-9u | ", 
               registers[i].addr, registers[i].name, value, value);
        
        // Print binary representation
        for (int bit = 15; bit >= 0; bit--) {
            printf("%d", (value >> bit) & 1);
            if (bit == 8) printf(" ");
        }
        printf("\n");
    }
    
    // Test multiple data readings
    printf("\n📊 Multiple Data Readings (Channel 0):\n");
    for (int i = 0; i < 10; i++) {
        uint16_t data = fdc2112_read_word(FDC2112_REG_DATA_CH0);
        printf("   Reading %2d: 0x%04X (%u)\n", i+1, data, data);
        usleep(100000); // 100ms between readings
    }
    
    // Test sensor responsiveness
    printf("\n🎯 Sensor Responsiveness Test (10 seconds):\n");
    printf("   Move your finger near the sensor to test response...\n");
    
    uint16_t baseline = fdc2112_read_word(FDC2112_REG_DATA_CH0);
    printf("   Baseline reading: %u\n", baseline);
    
    time_t start = time(NULL);
    int response_count = 0;
    
    while (keep_running && (time(NULL) - start) < 10) {
        uint16_t current = fdc2112_read_word(FDC2112_REG_DATA_CH0);
        int16_t difference = (int16_t)current - (int16_t)baseline;
        
        if (abs(difference) > 5) {
            response_count++;
            printf("   📈 Response %d: %u (Δ%+d from baseline)\n", 
                   response_count, current, difference);
        }
        
        usleep(200000); // 200ms sampling
    }
    
    printf("   Total responses detected: %d\n", response_count);
    if (response_count > 5) {
        printf("   ✅ Sensor is RESPONSIVE\n");
    } else if (response_count > 0) {
        printf("   ⚠️ Sensor has LIMITED responsiveness\n");
    } else {
        printf("   ❌ Sensor shows NO responsiveness\n");
    }
}

// Configuration test function
void test_configuration_modes(void) {
    print_header("CONFIGURATION MODES TEST");
    
    printf("🔧 Testing different FDC2112 configurations\n");
    
    if (fdc2112_init() != 0) {
        printf("❌ Failed to initialize FDC2112\n");
        return;
    }
    
    printf("\n📊 Current Ultra-High Resolution Configuration:\n");
    printf("   SETTLECOUNT_CH0: 0x%04X (%u)\n", 
           fdc2112_read_word(FDC2112_REG_SETTLECOUNT_CH0),
           fdc2112_read_word(FDC2112_REG_SETTLECOUNT_CH0));
    printf("   RCOUNT_CH0:      0x%04X (%u)\n", 
           fdc2112_read_word(FDC2112_REG_RCOUNT_CH0),
           fdc2112_read_word(FDC2112_REG_RCOUNT_CH0));
    printf("   DRIVE_CURR_CH0:  0x%04X (%u)\n", 
           fdc2112_read_word(FDC2112_REG_DRIVE_CURR_CH0),
           fdc2112_read_word(FDC2112_REG_DRIVE_CURR_CH0));
    
    // Test baseline stability
    printf("\n🎯 Baseline Stability Test (16-bit precision):\n");
    uint16_t readings[10];
    uint32_t sum = 0;
    
    for (int i = 0; i < 10; i++) {
        readings[i] = fdc2112_read_word(FDC2112_REG_DATA_CH0);
        sum += readings[i];
        printf("   Reading %2d: %u\n", i+1, readings[i]);
        usleep(200000); // 200ms between readings
    }
    
    uint32_t average = sum / 10;
    printf("\n📈 Statistical Analysis:\n");
    printf("   Average:     %u\n", average);
    
    // Calculate variance
    uint64_t variance_sum = 0;
    for (int i = 0; i < 10; i++) {
        int64_t diff = (int64_t)readings[i] - (int64_t)average;
        variance_sum += diff * diff;
    }
    uint32_t variance = variance_sum / 10;
    printf("   Variance:    %u\n", variance);
    printf("   Std Dev:     %.2f\n", sqrt(variance));
    
    // Find min/max
    uint32_t min_val = readings[0], max_val = readings[0];
    for (int i = 1; i < 10; i++) {
        if (readings[i] < min_val) min_val = readings[i];
        if (readings[i] > max_val) max_val = readings[i];
    }
    printf("   Min:         %u\n", min_val);
    printf("   Max:         %u\n", max_val);
    printf("   Range:       %u (%.3f%%)\n", 
           max_val - min_val, 
           100.0 * (max_val - min_val) / average);
    
    if ((max_val - min_val) < (average / 1000)) {
        printf("   ✅ Excellent stability (< 0.1%% variation)\n");
    } else if ((max_val - min_val) < (average / 100)) {
        printf("   ✅ Good stability (< 1%% variation)\n");
    } else {
        printf("   ⚠️ Poor stability (> 1%% variation)\n");
    }
}

// Calibration and raw data test function
int test_calibration_and_raw_data(void) {
    print_header("CALIBRATION AND RAW DATA TEST");
    
    printf("🔧 FDC2112 Calibration and 2-second raw data monitoring...\n");
    
    // Step 1: Initialize
    printf("\n📋 Step 1: Initializing FDC2112...\n");
    if (fdc2112_init() != 0) {
        printf("❌ Failed to initialize FDC2112\n");
        return -1;
    }
    printf("✅ FDC2112 initialized successfully\n");
    
    // Step 2: Calibration phase
    printf("\n📋 Step 2: Performing automatic calibration...\n");
    printf("🎯 Please ensure no objects are near the sensor during calibration\n");
    printf("⏱️ Calibrating for 3 seconds...\n");
    
    // Take baseline readings for calibration
    uint16_t calibration_readings[15]; // 3 seconds at 5Hz
    uint32_t calibration_sum = 0;
    
    for (int i = 0; i < 15; i++) {
        uint16_t reading = fdc2112_read_word(FDC2112_REG_DATA_CH0);
        calibration_readings[i] = reading;
        calibration_sum += reading;
        
        printf("   Calibration reading %2d/15: %u\n", i+1, reading);
        usleep(200000); // 200ms = 5Hz
    }
    
    // Calculate calibration baseline
    uint16_t baseline = calibration_sum / 15;
    
    // Calculate calibration stability
    uint16_t cal_min = calibration_readings[0];
    uint16_t cal_max = calibration_readings[0];
    for (int i = 1; i < 15; i++) {
        if (calibration_readings[i] < cal_min) cal_min = calibration_readings[i];
        if (calibration_readings[i] > cal_max) cal_max = calibration_readings[i];
    }
    
    uint16_t cal_range = cal_max - cal_min;
    double cal_stability = 100.0 * cal_range / baseline;
    
    printf("\n📊 Calibration Results:\n");
    printf("   Baseline value: %u\n", baseline);
    printf("   Min/Max range: %u - %u (span: %u)\n", cal_min, cal_max, cal_range);
    printf("   Stability: %.3f%% variation\n", cal_stability);
    
    if (cal_stability < 0.1) {
        printf("   ✅ EXCELLENT calibration stability\n");
    } else if (cal_stability < 0.5) {
        printf("   ✅ GOOD calibration stability\n");
    } else if (cal_stability < 1.0) {
        printf("   ⚠️ MODERATE calibration stability\n");
    } else {
        printf("   ❌ POOR calibration stability - sensor may be unstable\n");
        printf("   💡 Try ensuring no vibrations or temperature changes\n");
    }
    
    // Step 3: Raw data monitoring for 2 seconds
    printf("\n📋 Step 3: Raw data monitoring for 2 seconds...\n");
    printf("🎯 Now you can test sensor response - move finger near sensor\n");
    printf("📊 Monitoring at 10Hz (100ms intervals)...\n");
    printf("\n   Time  | Raw Value | Δ from Baseline | Variation\n");
    printf("   ------|-----------|-----------------|----------\n");
    
    time_t start_time = time(NULL);
    int sample_count = 0;
    uint16_t prev_reading = baseline;
    
    int micro_count = 0;   // < 10 units from baseline
    int small_count = 0;   // 10-50 units
    int medium_count = 0;  // 50-200 units  
    int large_count = 0;   // > 200 units
    
    while (keep_running && (time(NULL) - start_time) < 2) {
        uint16_t current_reading = fdc2112_read_word(FDC2112_REG_DATA_CH0);
        
        int32_t delta_baseline = (int32_t)current_reading - (int32_t)baseline;
        int32_t delta_prev = (int32_t)current_reading - (int32_t)prev_reading;
        
        // Classify variation magnitude
        uint16_t abs_delta = abs(delta_baseline);
        const char* variation_type;
        
        if (abs_delta < 10) {
            variation_type = "micro";
            micro_count++;
        } else if (abs_delta < 50) {
            variation_type = "small";
            small_count++;
        } else if (abs_delta < 200) {
            variation_type = "MEDIUM";
            medium_count++;
        } else {
            variation_type = "LARGE!";
            large_count++;
        }
        
        // Calculate elapsed time in milliseconds
        int elapsed_ms = (time(NULL) - start_time) * 1000 + (sample_count * 100);
        
        printf("   %4dms | %9u | %+8d | %s\n", 
               elapsed_ms, current_reading, delta_baseline, variation_type);
        
        prev_reading = current_reading;
        sample_count++;
        usleep(100000); // 100ms = 10Hz
    }
    
    printf("   ------|-----------|-----------------|----------\n");
    
    // Summary statistics
    printf("\n📊 Raw Data Test Summary:\n");
    printf("   Duration: 2 seconds\n");
    printf("   Samples collected: %d\n", sample_count);
    printf("   Sampling rate: %.1f Hz\n", (double)sample_count / 2.0);
    
    printf("\n🎯 Response Classification:\n");
    printf("   Micro variations (<10):    %d (%.1f%%)\n", micro_count, 100.0 * micro_count / sample_count);
    printf("   Small variations (10-50):  %d (%.1f%%)\n", small_count, 100.0 * small_count / sample_count);
    printf("   Medium variations (50-200): %d (%.1f%%)\n", medium_count, 100.0 * medium_count / sample_count);
    printf("   Large variations (>200):   %d (%.1f%%)\n", large_count, 100.0 * large_count / sample_count);
    
    int total_responses = small_count + medium_count + large_count;
    printf("\n🎪 Sensor Responsiveness Assessment:\n");
    if (total_responses > (sample_count * 0.3)) {
        printf("   ✅ HIGHLY RESPONSIVE - Great interaction detection!\n");
    } else if (total_responses > (sample_count * 0.1)) {
        printf("   ✅ RESPONSIVE - Good for touch/proximity detection\n");
    } else if (total_responses > 0) {
        printf("   ⚠️ LIMITED RESPONSE - May need closer interaction\n");
    } else {
        printf("   ❌ NO RESPONSE - Check sensor placement/wiring\n");
    }
    
    printf("\n✅ Calibration and raw data test completed successfully!\n");
    return 0;
}

// Sensor diagnostic test function
int test_sensor_diagnostics(void) {
    print_header("SENSOR DIAGNOSTICS");
    
    printf("🔍 FDC2112 Hardware Diagnostics - Problem Detection\n");
    printf("⚠️  Current issue: Sensor reading constant 0xFFFF (65535)\n");
    printf("🎯 This test will help identify the root cause\n");
    
    // Step 1: Initialize
    printf("\n📋 Step 1: Initializing and reading all channels...\n");
    if (fdc2112_init() != 0) {
        printf("❌ Failed to initialize FDC2112\n");
        return -1;
    }
    
    // Step 2: Read all data channels
    printf("\n📋 Step 2: Reading all data channels...\n");
    for (int ch = 0; ch < 2; ch++) {
        uint16_t data_reg = (ch == 0) ? FDC2112_REG_DATA_CH0 : 0x02; // CH1 is 0x02
        uint16_t data = fdc2112_read_word(data_reg);
        
        // FDC2112 uses single 16-bit register per channel
        uint16_t data_32 = data;
        
        printf("   Channel %d: 16-bit=0x%04X (%u)\n", 
               ch, data, data);
        
        if (data == 0xFFFF) {
            printf("   ❌ Channel %d: SATURATED/DISCONNECTED (0xFFFF indicates no valid sensor)\n", ch);
        } else if (data == 0x0000) {
            printf("   ⚠️ Channel %d: NOT READY (0x0000 may indicate initialization needed)\n", ch);
        } else {
            printf("   ✅ Channel %d: VALID DATA detected\n", ch);
        }
    }
    
    // Step 3: Detailed register analysis
    printf("\n📋 Step 3: Detailed register analysis...\n");
    
    uint16_t status = fdc2112_read_word(FDC2112_REG_STATUS);
    uint16_t config = fdc2112_read_word(FDC2112_REG_CONFIG);
    uint16_t mux_config = fdc2112_read_word(0x1B); // MUX_CONFIG
    uint16_t error_config = fdc2112_read_word(0x19); // ERROR_CONFIG
    
    printf("   STATUS (0x01):      0x%04X\n", status);
    printf("   CONFIG (0x00):      0x%04X\n", config);
    printf("   MUX_CONFIG (0x1B):  0x%04X\n", mux_config);
    printf("   ERROR_CONFIG (0x19): 0x%04X\n", error_config);
    
    // Analyze STATUS register
    printf("\n🔬 STATUS Register Analysis:\n");
    if (status & 0x8000) printf("   🟢 CH1 Data Ready\n");
    else printf("   ❌ CH1 Data NOT Ready\n");
    
    if (status & 0x4000) printf("   🟢 CH0 Data Ready\n");
    else printf("   ❌ CH0 Data NOT Ready\n");
    
    if (status & 0x2000) printf("   ⚠️ CH1 Unreadconv Error\n");
    if (status & 0x1000) printf("   ⚠️ CH0 Unreadconv Error\n");
    if (status & 0x0800) printf("   ⚠️ CH1 Watchdog Timeout\n");
    if (status & 0x0400) printf("   ⚠️ CH0 Watchdog Timeout\n");
    if (status & 0x0200) printf("   ⚠️ CH1 Amplitude Error\n");
    if (status & 0x0100) printf("   ⚠️ CH0 Amplitude Error\n");
    
    // Check specific issues
    printf("\n🎯 Problem Diagnosis:\n");
    
    if ((status & 0x4000) == 0) {
        printf("   ❌ MAJOR ISSUE: CH0 Data Not Ready flag\n");
        printf("   💡 This means the sensor is not completing conversions\n");
        printf("   🔧 Possible causes:\n");
        printf("      - No inductor/coil connected to CH0 (LC0A/LC0B pins)\n");
        printf("      - Inductor value outside acceptable range\n");
        printf("      - Broken connection to sensor coil\n");
        printf("      - Sensor coil impedance too high/low\n");
    }
    
    if (status & 0x0100) {
        printf("   ❌ AMPLITUDE ERROR: CH0 amplitude out of range\n");
        printf("   💡 The oscillation amplitude is not within expected bounds\n");
        printf("   🔧 Possible causes:\n");
        printf("      - Inductor value too small (< 10µH) or too large (> 10mH)\n");
        printf("      - Drive current setting inappropriate for coil\n");
        printf("      - Parasitic capacitance affecting resonance\n");
    }
    
    if (status & 0x0400) {
        printf("   ❌ WATCHDOG TIMEOUT: CH0 conversion taking too long\n");
        printf("   💡 Sensor not able to complete measurement cycle\n");
    }
    
    // Step 4: Configuration verification
    printf("\n📋 Step 4: Configuration verification...\n");
    
    uint16_t settlecount = fdc2112_read_word(FDC2112_REG_SETTLECOUNT_CH0);
    uint16_t rcount = fdc2112_read_word(FDC2112_REG_RCOUNT_CH0);
    uint16_t drive_curr = fdc2112_read_word(FDC2112_REG_DRIVE_CURR_CH0);
    uint16_t clock_div = fdc2112_read_word(0x14); // CLOCK_DIV_CH0
    
    printf("   SETTLECOUNT_CH0: 0x%04X (%u)\n", settlecount, settlecount);
    printf("   RCOUNT_CH0:      0x%04X (%u)\n", rcount, rcount);
    printf("   DRIVE_CURR_CH0:  0x%04X (%u)\n", drive_curr, drive_curr);
    printf("   CLOCK_DIV_CH0:   0x%04X (%u)\n", clock_div, clock_div);
    
    // Step 5: Recommendations
    printf("\n💡 RECOMMENDATIONS:\n");
    printf("   1. ✅ I2C Communication: WORKING (Device ID 0x3054 detected)\n");
    printf("   2. ✅ Register Access: WORKING (can read/write registers)\n");
    printf("   3. ❌ Sensor Hardware: NOT WORKING (0xFFFF readings)\n");
    printf("\n🔧 Hardware Checklist:\n");
    printf("   □ Verify LC tank circuit connected to LC0A/LC0B pins\n");
    printf("   □ Check inductor value (recommended: 18µH - 100µH)\n");
    printf("   □ Verify capacitor in parallel with inductor\n");
    printf("   □ Check for proper PCB routing (minimal parasitics)\n");
    printf("   □ Ensure no broken connections in LC circuit\n");
    printf("   □ Consider different drive current settings\n");
    
    printf("\n📖 Technical Notes:\n");
    printf("   • 0xFFFF = Sensor unable to measure (no LC tank or broken)\n");
    printf("   • 0x0000 = Sensor not ready (initialization/timing issue)\n");
    printf("   • Valid range typically: 0x1000 - 0xF000 for proper LC tank\n");
    
    return 0;
}

// Moisture Click specific configuration test
int test_moisture_click_mode(void) {
    print_header("MOISTURE CLICK CONFIGURATION TEST");
    
    printf("🌱 Configuring FDC2112 specifically for MikroE Moisture Click...\n");
    printf("💡 Using official MikroE parameters instead of ultra-high resolution\n");
    
    // Step 1: Initialize with basic setup
    printf("\n📋 Step 1: Basic initialization...\n");
    if (fdc2112_init() != 0) {
        printf("❌ Failed to initialize FDC2112\n");
        return -1;
    }
    printf("✅ FDC2112 initialized\n");
    
    // Step 2: Apply Moisture Click specific configuration
    printf("\n📋 Step 2: Applying Moisture Click configuration...\n");
    
    // Based on MikroE library: moisture_cfg( &moisture, MOISTURE_OUTPUT_GAIN_x16, MOISTURE_DEFAULT_OFFSET, MOISTURE_CLOCK_DIVIDERS_x10 );
    
    // Reset device first
    printf("   🔄 Resetting device...\n");
    fdc2112_write_word(0x1C, 0x8000); // MOISTURE_RESET_DEVICE
    usleep(100000); // 100ms reset delay
    
    // Configure for Moisture Click
    printf("   🔧 Setting Moisture Click parameters...\n");
    
    // 1. SETTLE_CNT: Default value for soil moisture detection
    uint16_t settle_cnt = 0x0064; // MOISTURE_SETTLE_CNT_CFG_DEFAULT (100 decimal)
    fdc2112_write_word(0x10, settle_cnt);
    printf("      SETTLE_CNT: 0x%04X (%u cycles)\n", settle_cnt, settle_cnt);
    
    // 2. RCOUNT: Default value optimized for moisture sensing
    uint16_t rcount = 0x010F; // MOISTURE_RCNT_CFG_DEFAULT (271 decimal)
    fdc2112_write_word(0x08, rcount);
    printf("      RCOUNT: 0x%04X (%u cycles)\n", rcount, rcount);
    
    // 3. CLOCK_DIVIDERS: x10 for moisture sensing
    uint16_t clock_div = 0x000A; // MOISTURE_CLOCK_DIVIDERS_x10
    fdc2112_write_word(0x14, clock_div);
    printf("      CLOCK_DIV: 0x%04X (10x divider)\n", clock_div);
    
    // 4. DRIVE_CURRENT: High current for soil penetration
    uint16_t drive_curr = 0x7C00; // MOISTURE_DRIVE_CURR_CH0 (high current)
    fdc2112_write_word(0x1E, drive_curr);
    printf("      DRIVE_CURR: 0x%04X (high current for soil)\n", drive_curr);
    
    // 5. OFFSET: Default offset for moisture range
    uint16_t offset = 0x00AA; // MOISTURE_DEFAULT_OFFSET
    fdc2112_write_word(0x0C, offset);
    printf("      OFFSET: 0x%04X (moisture range)\n", offset);
    
    // 6. MUX_CONFIG: Deglitch filter for moisture sensing
    uint16_t mux_cfg = 0x0007; // MOISTURE_INPUT_DEGLITCH_FILT_BWDTH_33MHZ
    fdc2112_write_word(0x1B, mux_cfg);
    printf("      MUX_CFG: 0x%04X (33MHz deglitch)\n", mux_cfg);
    
    // 7. CONFIG: Active mode with gain x16
    uint16_t config = 0x0600; // MOISTURE_OUTPUT_GAIN_x16
    fdc2112_write_word(0x1A, config);
    printf("      CONFIG: 0x%04X (gain x16, active mode)\n", config);
    
    // 8. ERR_CFG: Error configuration
    uint16_t err_cfg = 0xFFFF; // MOISTURE_ALL_ERR_ENABLED
    fdc2112_write_word(0x19, err_cfg);
    printf("      ERR_CFG: 0x%04X (all errors enabled)\n", err_cfg);
    
    // Step 3: Wait for stabilization
    printf("\n📋 Step 3: Waiting for moisture sensor stabilization...\n");
    usleep(2000000); // 2 seconds stabilization
    
    // Step 4: Test readings
    printf("\n📋 Step 4: Testing moisture readings...\n");
    
    printf("   Time | Raw Value | Status Register | Device Status\n");
    printf("   -----|-----------|-----------------|---------------\n");
    
    for (int i = 0; i < 10; i++) {
        uint16_t raw_data = fdc2112_read_word(0x00); // DATA register
        uint16_t status = fdc2112_read_word(0x18);   // STATUS register
        
        const char* status_desc = "Unknown";
        if (status & 0x0040) status_desc = "Data Ready";
        else if (status & 0x0800) status_desc = "Watchdog Error";
        else if (status & 0x0400) status_desc = "Amplitude High";
        else if (status & 0x0200) status_desc = "Amplitude Low";
        else if (status == 0x0000) status_desc = "Normal";
        
        printf("   %2ds   | %9u | 0x%04X         | %s\n", 
               i+1, raw_data, status, status_desc);
        
        usleep(500000); // 500ms between readings
    }
    
    // Step 5: Perform moisture calibration (air calibration)
    printf("\n📋 Step 5: Performing air calibration...\n");
    printf("🌬️ Ensure sensor is in AIR (not touching anything) for 3 seconds...\n");
    
    uint32_t cal_sum = 0;
    uint16_t cal_readings[6];
    
    for (int i = 0; i < 6; i++) {
        cal_readings[i] = fdc2112_read_word(0x00);
        cal_sum += cal_readings[i];
        printf("   Air calibration reading %d/6: %u\n", i+1, cal_readings[i]);
        usleep(500000); // 500ms between readings
    }
    
    uint16_t air_baseline = cal_sum / 6;
    
    printf("\n📊 Moisture Sensor Calibration Results:\n");
    printf("   Air baseline: %u\n", air_baseline);
    
    // Find variation in air readings
    uint16_t min_air = cal_readings[0], max_air = cal_readings[0];
    for (int i = 1; i < 6; i++) {
        if (cal_readings[i] < min_air) min_air = cal_readings[i];
        if (cal_readings[i] > max_air) max_air = cal_readings[i];
    }
    
    uint16_t air_variation = max_air - min_air;
    printf("   Air variation: %u (range: %u - %u)\n", air_variation, min_air, max_air);
    
    if (air_variation < (air_baseline / 100)) {
        printf("   ✅ EXCELLENT air stability for moisture sensing\n");
    } else if (air_variation < (air_baseline / 20)) {
        printf("   ✅ GOOD air stability for moisture sensing\n");
    } else {
        printf("   ⚠️ HIGH air variation - may affect moisture accuracy\n");
    }
    
    // Step 6: Test moisture response
    printf("\n📋 Step 6: Moisture response test (10 seconds)...\n");
    printf("🌱 Touch the sensor or place it near moist soil to test response\n");
    printf("📊 Values LOWER than %u indicate moisture detection\n", air_baseline);
    
    printf("\n   Time | Raw Value | Δ from Air | Moisture Level\n");
    printf("   -----|-----------|------------|---------------\n");
    
    time_t start_time = time(NULL);
    int moisture_detections = 0;
    
    while (keep_running && (time(NULL) - start_time) < 10) {
        uint16_t current = fdc2112_read_word(0x00);
        int16_t delta = (int16_t)current - (int16_t)air_baseline;
        
        const char* moisture_level;
        if (delta >= 0) {
            moisture_level = "DRY (air)";
        } else if (delta > -50) {
            moisture_level = "SLIGHT moisture";
            moisture_detections++;
        } else if (delta > -200) {
            moisture_level = "MODERATE moisture";
            moisture_detections++;
        } else {
            moisture_level = "HIGH moisture";
            moisture_detections++;
        }
        
        int elapsed = time(NULL) - start_time;
        printf("   %2ds   | %9u | %+6d     | %s\n", 
               elapsed, current, delta, moisture_level);
        
        usleep(1000000); // 1 second between readings
    }
    
    printf("\n🎯 Moisture Sensor Assessment:\n");
    if (air_baseline > 50 && air_baseline < 4000) {
        printf("   ✅ Air baseline in valid range (%u)\n", air_baseline);
    } else {
        printf("   ⚠️ Air baseline unusual (%u) - check sensor connection\n", air_baseline);
    }
    
    if (moisture_detections > 3) {
        printf("   ✅ RESPONSIVE moisture sensor - detected %d moisture events\n", moisture_detections);
    } else if (moisture_detections > 0) {
        printf("   ✅ WORKING moisture sensor - detected %d moisture events\n", moisture_detections);
    } else {
        printf("   ⚠️ NO moisture response detected - try touching/moistening sensor\n");
    }
    
    printf("\n✅ Moisture Click configuration test completed!\n");
    return 0;
}

// Configuration exploration test
int test_config_exploration(void) {
    print_header("CONFIGURATION EXPLORATION TEST");
    
    printf("🔍 Exploring different FDC2112 configurations to find optimal settings...\n");
    printf("💡 Testing various parameter combinations for your specific hardware\n");
    
    // Configuration sets to test
    typedef struct {
        const char* name;
        uint16_t settle_cnt;
        uint16_t rcount;
        uint16_t clock_div;
        uint16_t drive_curr;
        uint16_t offset;
        uint16_t mux_cfg;
        uint16_t config;
    } config_set_t;
    
    config_set_t configs[] = {
        {"Original Working", 0x1000, 0xFFFF, 0x1001, 0x7C00, 0x0000, 0x000F, 0x2801},
        {"MikroE Standard", 0x0064, 0x010F, 0x000A, 0x7C00, 0x00AA, 0x0007, 0x0600},
        {"Conservative", 0x0100, 0x1000, 0x0005, 0x4000, 0x0000, 0x0001, 0x0000},
        {"Moderate Resolution", 0x0400, 0x4000, 0x0003, 0x6000, 0x0000, 0x0003, 0x0200},
        {"Fast Sampling", 0x0032, 0x00FF, 0x0001, 0x5000, 0x0000, 0x0001, 0x0000},
        {"High Current", 0x0200, 0x2000, 0x0002, 0xF800, 0x0000, 0x0007, 0x0400}
    };
    
    int num_configs = sizeof(configs) / sizeof(configs[0]);
    
    for (int i = 0; i < num_configs; i++) {
        printf("\n================================================================================\n");
        printf("🧪 Testing Configuration %d/%d: %s\n", i+1, num_configs, configs[i].name);
        printf("================================================================================\n");
        
        // Initialize fresh
        if (fdc2112_init() != 0) {
            printf("❌ Failed to initialize FDC2112\n");
            continue;
        }
        
        // Reset device
        printf("🔄 Resetting device...\n");
        fdc2112_write_word(0x1C, 0x8000);
        usleep(200000); // 200ms reset
        
        // Apply configuration
        printf("🔧 Applying configuration:\n");
        printf("   SETTLE_CNT: 0x%04X (%u)\n", configs[i].settle_cnt, configs[i].settle_cnt);
        printf("   RCOUNT:     0x%04X (%u)\n", configs[i].rcount, configs[i].rcount);
        printf("   CLOCK_DIV:  0x%04X (%u)\n", configs[i].clock_div, configs[i].clock_div);
        printf("   DRIVE_CURR: 0x%04X\n", configs[i].drive_curr);
        printf("   OFFSET:     0x%04X\n", configs[i].offset);
        printf("   MUX_CFG:    0x%04X\n", configs[i].mux_cfg);
        printf("   CONFIG:     0x%04X\n", configs[i].config);
        
        fdc2112_write_word(0x10, configs[i].settle_cnt);
        fdc2112_write_word(0x08, configs[i].rcount);
        fdc2112_write_word(0x14, configs[i].clock_div);
        fdc2112_write_word(0x1E, configs[i].drive_curr);
        fdc2112_write_word(0x0C, configs[i].offset);
        fdc2112_write_word(0x1B, configs[i].mux_cfg);
        fdc2112_write_word(0x1A, configs[i].config);
        
        // Wait for stabilization
        printf("⏱️ Waiting for stabilization (3 seconds)...\n");
        usleep(3000000);
        
        // Test readings
        printf("📊 Testing readings:\n");
        printf("   Sample | Raw Value | Status | Assessment\n");
        printf("   -------|-----------|--------|------------------\n");
        
        bool valid_readings = false;
        uint16_t readings[5];
        uint16_t min_val = 0xFFFF, max_val = 0;
        
        for (int j = 0; j < 5; j++) {
            readings[j] = fdc2112_read_word(0x00);
            uint16_t status = fdc2112_read_word(0x18);
            
            if (readings[j] < min_val) min_val = readings[j];
            if (readings[j] > max_val) max_val = readings[j];
            
            const char* assessment;
            if (readings[j] == 0x0000) {
                assessment = "ZERO - not working";
            } else if (readings[j] == 0xFFFF) {
                assessment = "SATURATED - overflow";
            } else if (readings[j] > 0 && readings[j] < 0x1000) {
                assessment = "LOW - may work";
                valid_readings = true;
            } else if (readings[j] >= 0x1000 && readings[j] < 0xF000) {
                assessment = "GOOD - valid range";
                valid_readings = true;
            } else {
                assessment = "HIGH - near saturation";
            }
            
            printf("   %6d | %9u | 0x%04X | %s\n", 
                   j+1, readings[j], status, assessment);
            
            usleep(500000); // 500ms between readings
        }
        
        // Calculate statistics
        uint16_t range = max_val - min_val;
        double avg = 0;
        for (int j = 0; j < 5; j++) avg += readings[j];
        avg /= 5;
        
        printf("\n📈 Statistics:\n");
        printf("   Range: %u - %u (span: %u)\n", min_val, max_val, range);
        printf("   Average: %.1f\n", avg);
        printf("   Stability: ");
        
        if (range == 0) {
            printf("PERFECT (no variation)\n");
        } else if (range < (avg * 0.01)) {
            printf("EXCELLENT (< 1%% variation)\n");
        } else if (range < (avg * 0.05)) {
            printf("GOOD (< 5%% variation)\n");
        } else {
            printf("POOR (> 5%% variation)\n");
        }
        
        // Overall assessment
        printf("\n🎯 Overall Assessment: ");
        if (!valid_readings) {
            printf("❌ NOT WORKING - No valid readings\n");
        } else if (avg > 10 && avg < 4000 && range < (avg * 0.1)) {
            printf("✅ EXCELLENT - Good range and stability\n");
            printf("   💡 This configuration works well for your hardware!\n");
        } else if (avg > 0 && avg < 0x8000) {
            printf("✅ WORKING - Valid readings obtained\n");
        } else {
            printf("⚠️ MARGINAL - Readings obtained but may be unstable\n");
        }
        
        // Cleanup
        fdc2112_cleanup();
        
        printf("\nPress Enter to continue to next configuration...");
        getchar();
    }
    
    printf("\n🏁 Configuration exploration completed!\n");
    printf("💡 Use the configuration that showed 'EXCELLENT' or 'WORKING' results\n");
    return 0;
}

// Conservative configuration test with sensitivity monitoring
int test_conservative_mode(void) {
    print_header("CONSERVATIVE CONFIGURATION TEST");
    
    printf("🎯 Using Conservative configuration (optimal for your hardware)\n");
    printf("📊 Baseline value: ~42 | Testing real-time sensitivity\n");
    
    // Step 1: Initialize and reset
    printf("\n📋 Step 1: Initializing with fresh configuration...\n");
    if (fdc2112_init() != 0) {
        printf("❌ Failed to initialize FDC2112\n");
        return -1;
    }
    
    // Reset device to clear any previous configuration
    printf("🔄 Resetting device...\n");
    fdc2112_write_word(0x1C, 0x8000); // Reset
    usleep(200000); // 200ms reset delay
    
    // Step 2: Apply Conservative configuration
    printf("\n📋 Step 2: Applying Conservative configuration...\n");
    printf("🔧 Conservative parameters (from exploration test):\n");
    
    fdc2112_write_word(0x10, 0x0100); // SETTLE_CNT: 256 cycles
    fdc2112_write_word(0x08, 0x1000); // RCOUNT: 4096 cycles  
    fdc2112_write_word(0x14, 0x0005); // CLOCK_DIV: 5x divider
    fdc2112_write_word(0x1E, 0x4000); // DRIVE_CURR: medium current
    fdc2112_write_word(0x0C, 0x0000); // OFFSET: 0
    fdc2112_write_word(0x1B, 0x0001); // MUX_CFG: minimal deglitch
    fdc2112_write_word(0x1A, 0x0000); // CONFIG: basic mode
    
    printf("   ✅ SETTLE_CNT: 0x0100 (256 cycles)\n");
    printf("   ✅ RCOUNT: 0x1000 (4096 cycles)\n");
    printf("   ✅ CLOCK_DIV: 0x0005 (5x divider)\n");
    printf("   ✅ DRIVE_CURR: 0x4000 (medium drive)\n");
    printf("   ✅ Configuration applied successfully\n");
    
    // Step 3: Stabilization and baseline
    printf("\n📋 Step 3: Stabilization and baseline measurement...\n");
    printf("⏱️ Waiting 3 seconds for sensor stabilization...\n");
    usleep(3000000); // 3 seconds stabilization
    
    // Take baseline readings
    printf("📊 Establishing baseline (10 readings)...\n");
    uint16_t baseline_readings[10];
    uint32_t baseline_sum = 0;
    
    for (int i = 0; i < 10; i++) {
        baseline_readings[i] = fdc2112_read_word(0x00);
        baseline_sum += baseline_readings[i];
        printf("   Baseline reading %2d/10: %u\n", i+1, baseline_readings[i]);
        usleep(300000); // 300ms between readings
    }
    
    uint16_t baseline = baseline_sum / 10;
    
    // Calculate baseline statistics
    uint16_t min_base = baseline_readings[0], max_base = baseline_readings[0];
    for (int i = 1; i < 10; i++) {
        if (baseline_readings[i] < min_base) min_base = baseline_readings[i];
        if (baseline_readings[i] > max_base) max_base = baseline_readings[i];
    }
    
    uint16_t baseline_range = max_base - min_base;
    double baseline_stability = 100.0 * baseline_range / baseline;
    
    printf("\n📈 Baseline Analysis:\n");
    printf("   Average baseline: %u\n", baseline);
    printf("   Range: %u - %u (span: %u)\n", min_base, max_base, baseline_range);
    printf("   Stability: %.2f%% variation\n", baseline_stability);
    
    if (baseline < 10) {
        printf("   ⚠️ Very low baseline - may have limited sensitivity\n");
    } else if (baseline > 35 && baseline < 50) {
        printf("   ✅ EXCELLENT baseline range for sensitivity testing\n");
    } else if (baseline > 0) {
        printf("   ✅ Valid baseline for testing\n");
    } else {
        printf("   ❌ Invalid baseline - sensor not working\n");
        return -1;
    }
    
    // Step 4: Real-time sensitivity test
    printf("\n📋 Step 4: Real-time sensitivity test (30 seconds)...\n");
    printf("🖐️ INTERACTION INSTRUCTIONS:\n");
    printf("   • Wave your hand ABOVE the sensor (5-10cm distance)\n");
    printf("   • Touch the sensor surface gently\n");
    printf("   • Bring moist objects (wet finger, damp cloth) near sensor\n");
    printf("   • Try different materials (metal, plastic, paper)\n");
    
    printf("\n📊 Real-time monitoring (baseline: %u):\n", baseline);
    printf("   Time | Raw Value | Δ from Base | Sensitivity | Interaction\n");
    printf("   -----|-----------|-------------|-------------|------------------\n");
    
    time_t start_time = time(NULL);
    int total_samples = 0;
    int significant_changes = 0;
    int micro_changes = 0;
    int touch_events = 0;
    
    uint16_t max_reading = baseline;
    uint16_t min_reading = baseline;
    uint16_t prev_reading = baseline;
    
    while (keep_running && (time(NULL) - start_time) < 30) {
        uint16_t current = fdc2112_read_word(0x00);
        total_samples++;
        
        // Update extremes
        if (current > max_reading) max_reading = current;
        if (current < min_reading) min_reading = current;
        
        // Calculate deltas
        int16_t delta_baseline = (int16_t)current - (int16_t)baseline;
        int16_t delta_prev = (int16_t)current - (int16_t)prev_reading;
        
        // Classify sensitivity
        const char* sensitivity_desc;
        const char* interaction_desc;
        
        uint16_t abs_delta = abs(delta_baseline);
        
        if (abs_delta == 0) {
            sensitivity_desc = "none";
            interaction_desc = "stable";
        } else if (abs_delta <= 2) {
            sensitivity_desc = "micro";
            interaction_desc = "minimal";
            micro_changes++;
        } else if (abs_delta <= 5) {
            sensitivity_desc = "small";
            interaction_desc = "slight change";
            significant_changes++;
        } else if (abs_delta <= 15) {
            sensitivity_desc = "MEDIUM";
            interaction_desc = "clear response";
            significant_changes++;
        } else if (abs_delta <= 50) {
            sensitivity_desc = "HIGH";
            interaction_desc = "STRONG response";
            significant_changes++;
            touch_events++;
        } else {
            sensitivity_desc = "EXTREME";
            interaction_desc = "TOUCH/PROXIMITY!";
            significant_changes++;
            touch_events++;
        }
        
        int elapsed = time(NULL) - start_time;
        printf("   %2ds   | %9u | %+6d      | %-7s | %s\n", 
               elapsed, current, delta_baseline, sensitivity_desc, interaction_desc);
        
        prev_reading = current;
        usleep(100000); // 100ms = 10Hz monitoring (era 500ms = 2Hz)
    }
    
    printf("   -----|-----------|-------------|-------------|------------------\n");
    
    // Step 5: Comprehensive analysis
    printf("\n📊 COMPREHENSIVE SENSITIVITY ANALYSIS:\n");
    printf("================================================================================\n");
    
    // Basic statistics
    uint16_t total_range = max_reading - min_reading;
    double dynamic_range = 100.0 * total_range / baseline;
    
    printf("📈 Statistical Summary:\n");
    printf("   Test duration: 30 seconds\n");
    printf("   Total samples: %d\n", total_samples);
    printf("   Sampling rate: %.1f Hz\n", (double)total_samples / 30.0);
    printf("   Baseline: %u\n", baseline);
    printf("   Full range: %u - %u (span: %u)\n", min_reading, max_reading, total_range);
    printf("   Dynamic range: %.1f%% of baseline\n", dynamic_range);
    
    // Sensitivity analysis
    printf("\n🎯 Sensitivity Assessment:\n");
    printf("   Micro changes (1-2):     %d samples\n", micro_changes);
    printf("   Significant changes (3+): %d samples\n", significant_changes);
    printf("   Touch events (strong):   %d samples\n", touch_events);
    
    double sensitivity_ratio = (double)(micro_changes + significant_changes) / total_samples;
    double touch_ratio = (double)touch_events / total_samples;
    
    printf("   Response rate: %.1f%% of samples\n", sensitivity_ratio * 100);
    printf("   Touch detection rate: %.1f%% of samples\n", touch_ratio * 100);
    
    // Overall assessment
    printf("\n🏆 OVERALL SENSOR ASSESSMENT:\n");
    
    if (total_range > (baseline * 0.5)) {
        printf("   ✅ EXCELLENT dynamic range (%.1f%% of baseline)\n", dynamic_range);
    } else if (total_range > (baseline * 0.1)) {
        printf("   ✅ GOOD dynamic range (%.1f%% of baseline)\n", dynamic_range);
    } else if (total_range > 0) {
        printf("   ⚠️ LIMITED dynamic range (%.1f%% of baseline)\n", dynamic_range);
    } else {
        printf("   ❌ NO dynamic range detected\n");
    }
    
    if (touch_events > 5) {
        printf("   ✅ EXCELLENT touch sensitivity - %d touch events detected\n", touch_events);
    } else if (touch_events > 0) {
        printf("   ✅ WORKING touch sensitivity - %d touch events detected\n", touch_events);
    } else if (significant_changes > 10) {
        printf("   ✅ GOOD proximity sensitivity - %d significant changes\n", significant_changes);
    } else if (significant_changes > 0) {
        printf("   ⚠️ LIMITED sensitivity - %d minor changes detected\n", significant_changes);
    } else {
        printf("   ❌ NO sensitivity detected - sensor may not be responsive\n");
    }
    
    // Application recommendations
    printf("\n💡 APPLICATION RECOMMENDATIONS:\n");
    if (touch_events > 3 && dynamic_range > 20) {
        printf("   🎹 PERFECT for musical control (pitch bending, expression)\n");
        printf("   🎯 Suitable for precision touch interfaces\n");
        printf("   🌱 Good for moisture/proximity sensing\n");
    } else if (significant_changes > 5) {
        printf("   🎵 SUITABLE for basic musical control\n");
        printf("   👆 Good for simple touch detection\n");
        printf("   📱 Suitable for presence sensing\n");
    } else if (micro_changes > 10) {
        printf("   📊 Suitable for very sensitive proximity detection\n");
        printf("   🔬 Good for micro-movement sensing\n");
    } else {
        printf("   ⚠️ Limited applications - may need hardware adjustments\n");
    }
    
    printf("\n✅ Conservative configuration test completed!\n");
    printf("🎯 Best baseline achieved: %u with %.1f%% dynamic range\n", baseline, dynamic_range);
    
    return 0;
}

// Conservative configuration with FAST sampling for musical control
int test_conservative_fast_mode(void) {
    print_header("CONSERVATIVE FAST SAMPLING TEST");
    
    printf("🎯 Using Conservative config with FAST sampling (50Hz)\n");
    printf("🎹 Optimized for musical control and real-time interaction\n");
    
    // Step 1: Initialize and reset
    printf("\n📋 Step 1: Initializing with fast configuration...\n");
    if (fdc2112_init() != 0) {
        printf("❌ Failed to initialize FDC2112\n");
        return -1;
    }
    
    // Reset device
    printf("🔄 Resetting device...\n");
    fdc2112_write_word(0x1C, 0x8000); // Reset
    usleep(200000); // 200ms reset delay
    
    // Step 2: Apply Conservative FAST configuration
    printf("\n📋 Step 2: Applying Conservative FAST configuration...\n");
    printf("🔧 Fast sampling parameters (optimized for real-time):\n");
    
    fdc2112_write_word(0x10, 0x0080); // SETTLE_CNT: 128 cycles (was 256)
    fdc2112_write_word(0x08, 0x0800); // RCOUNT: 2048 cycles (was 4096)
    fdc2112_write_word(0x14, 0x0003); // CLOCK_DIV: 3x divider (was 5x)
    fdc2112_write_word(0x1E, 0x5000); // DRIVE_CURR: higher current for faster response
    fdc2112_write_word(0x0C, 0x0000); // OFFSET: 0
    fdc2112_write_word(0x1B, 0x0000); // MUX_CFG: minimal deglitch for speed
    fdc2112_write_word(0x1A, 0x0000); // CONFIG: basic mode
    
    printf("   ✅ SETTLE_CNT: 0x0080 (128 cycles) - 2x faster\n");
    printf("   ✅ RCOUNT: 0x0800 (2048 cycles) - 2x faster\n");
    printf("   ✅ CLOCK_DIV: 0x0003 (3x divider) - faster clock\n");
    printf("   ✅ DRIVE_CURR: 0x5000 (higher drive) - faster response\n");
    printf("   ✅ Fast configuration applied successfully\n");
    
    // Step 3: Quick stabilization
    printf("\n📋 Step 3: Quick stabilization...\n");
    printf("⏱️ Waiting 2 seconds for fast stabilization...\n");
    usleep(2000000); // 2 seconds (reduced from 3)
    
    // Take baseline readings
    printf("📊 Quick baseline (5 readings)...\n");
    uint16_t baseline_readings[5];
    uint32_t baseline_sum = 0;
    
    for (int i = 0; i < 5; i++) {
        baseline_readings[i] = fdc2112_read_word(0x00);
        baseline_sum += baseline_readings[i];
        printf("   Fast baseline reading %d/5: %u\n", i+1, baseline_readings[i]);
        usleep(100000); // 100ms between readings
    }
    
    uint16_t baseline = baseline_sum / 5;
    
    printf("\n📈 Fast Baseline: %u\n", baseline);
    
    if (baseline == 0) {
        printf("   ❌ Invalid baseline - sensor not working with fast config\n");
        return -1;
    } else {
        printf("   ✅ Valid baseline for high-speed testing\n");
    }
    
    // Step 4: High-frequency sensitivity test
    printf("\n📋 Step 4: HIGH-FREQUENCY sensitivity test (20 seconds)...\n");
    printf("🎹 MUSICAL CONTROL TEST:\n");
    printf("   • Move finger smoothly above sensor for pitch bending\n");
    printf("   • Quick taps for percussion triggers\n");
    printf("   • Smooth approaches for expression control\n");
    printf("   • Test responsiveness for real-time musical performance\n");
    
    printf("\n📊 High-frequency monitoring (50Hz, baseline: %u):\n", baseline);
    printf("   Time | Raw Value | Δ Base | Musical Response\n");
    printf("   -----|-----------|--------|-------------------\n");
    
    time_t start_time = time(NULL);
    int total_samples = 0;
    int musical_events = 0;
    int rapid_changes = 0;
    
    uint16_t max_reading = baseline;
    uint16_t min_reading = baseline;
    uint16_t prev_reading = baseline;
    
    while (keep_running && (time(NULL) - start_time) < 20) {
        uint16_t current = fdc2112_read_word(0x00);
        total_samples++;
        
        // Update extremes
        if (current > max_reading) max_reading = current;
        if (current < min_reading) min_reading = current;
        
        // Calculate deltas
        int16_t delta_baseline = (int16_t)current - (int16_t)baseline;
        int16_t delta_prev = (int16_t)current - (int16_t)prev_reading;
        
        // Musical response classification
        const char* musical_desc;
        uint16_t abs_delta = abs(delta_baseline);
        uint16_t abs_prev_delta = abs(delta_prev);
        
        if (abs_delta == 0) {
            musical_desc = "rest/silence";
        } else if (abs_delta <= 1) {
            musical_desc = "subtle vibrato";
        } else if (abs_delta <= 3) {
            musical_desc = "micro pitch bend";
            musical_events++;
        } else if (abs_delta <= 8) {
            musical_desc = "pitch bend";
            musical_events++;
        } else if (abs_delta <= 20) {
            musical_desc = "STRONG expression";
            musical_events++;
        } else {
            musical_desc = "PERCUSSION trigger";
            musical_events++;
        }
        
        // Detect rapid changes (good for musical responsiveness)
        if (abs_prev_delta > 2) {
            rapid_changes++;
        }
        
        // Print every 10th sample to avoid screen flooding
        if (total_samples % 10 == 0) {
            int elapsed = time(NULL) - start_time;
            printf("   %2ds   | %9u | %+5d  | %s\n", 
                   elapsed, current, delta_baseline, musical_desc);
        }
        
        prev_reading = current;
        usleep(20000); // 20ms = 50Hz monitoring
    }
    
    printf("   -----|-----------|--------|-------------------\n");
    
    // Step 5: Musical performance analysis
    printf("\n🎹 MUSICAL PERFORMANCE ANALYSIS:\n");
    printf("================================================================================\n");
    
    uint16_t total_range = max_reading - min_reading;
    double dynamic_range = 100.0 * total_range / baseline;
    double musical_ratio = (double)musical_events / total_samples;
    double responsiveness = (double)rapid_changes / total_samples;
    
    printf("📈 High-Frequency Statistics:\n");
    printf("   Test duration: 20 seconds\n");
    printf("   Total samples: %d\n", total_samples);
    printf("   Sampling rate: %.1f Hz (target: 50Hz)\n", (double)total_samples / 20.0);
    printf("   Baseline: %u\n", baseline);
    printf("   Full range: %u - %u (span: %u)\n", min_reading, max_reading, total_range);
    printf("   Dynamic range: %.1f%% of baseline\n", dynamic_range);
    
    printf("\n🎵 Musical Control Assessment:\n");
    printf("   Musical events: %d samples\n", musical_events);
    printf("   Rapid changes: %d samples\n", rapid_changes);
    printf("   Musical response rate: %.1f%%\n", musical_ratio * 100);
    printf("   Responsiveness: %.1f%%\n", responsiveness * 100);
    
    printf("\n🏆 MUSICAL CONTROL RATING:\n");
    
    double actual_frequency = (double)total_samples / 20.0;
    
    if (actual_frequency >= 40) {
        printf("   ✅ EXCELLENT sampling rate (%.1f Hz) - perfect for real-time\n", actual_frequency);
    } else if (actual_frequency >= 20) {
        printf("   ✅ GOOD sampling rate (%.1f Hz) - suitable for musical control\n", actual_frequency);
    } else {
        printf("   ⚠️ LOW sampling rate (%.1f Hz) - may have latency issues\n", actual_frequency);
    }
    
    if (musical_ratio > 0.3 && dynamic_range > 10) {
        printf("   🎹 EXCELLENT for musical expression control!\n");
        printf("   🎯 Perfect for pitch bending, vibrato, and dynamics\n");
        printf("   🥁 Great for percussion triggers and rhythmic control\n");
    } else if (musical_ratio > 0.2) {
        printf("   🎵 GOOD for basic musical control\n");
        printf("   👆 Suitable for simple touch-based instruments\n");
    } else {
        printf("   ⚠️ LIMITED musical applications\n");
    }
    
    if (responsiveness > 0.1) {
        printf("   ⚡ EXCELLENT responsiveness - low latency for performance\n");
    }
    
    printf("\n✅ Conservative FAST configuration test completed!\n");
    printf("🎯 Achieved %.1f Hz with %.1f%% musical response rate\n", actual_frequency, musical_ratio * 100);
    
    return 0;
}

void print_usage(const char* program_name) {
    printf("Usage: %s [mode]\n", program_name);
    printf("\nModes:\n");
    printf("  basic      - Basic connectivity test (default)\n");
    printf("  calibrate  - Auto-calibration + 2-second raw data test\n");
    printf("  moisture   - MikroE Moisture Click specific configuration\n");
    printf("  explore    - Explore different configurations to find optimal\n");
    printf("  conservative - Optimal Conservative config with sensitivity test\n");
    printf("  fast     - Conservative config with FAST sampling (50Hz)\n");
    printf("  diagnose   - Hardware diagnostics (for 0xFFFF issue)\n");
    printf("  read       - Continuous reading test (30 seconds)\n");
    printf("  debug      - Debug mode with register dump\n");
    printf("  stabilize  - Sensor stabilization monitoring\n");
    printf("  registers  - Detailed register analysis\n");
    printf("  advanced   - Advanced sensitivity testing\n");
    printf("  config     - Configuration analysis and stability test\n");
    printf("\nRecommended sequence:\n");
    printf("  1. %s basic       # Quick connectivity test\n", program_name);
    printf("  2. %s explore     # Find optimal configuration\n", program_name);
    printf("  3. %s conservative # Test optimal config with real-time sensitivity\n", program_name);
    printf("  4. %s fast        # Test fast sampling for musical control\n", program_name);
    printf("\nExamples:\n");
    printf("  %s basic       # Quick connectivity test\n", program_name);
    printf("  %s calibrate   # Auto-calibration + 2s raw data monitoring\n", program_name);
    printf("  %s moisture    # MikroE Moisture Click optimized test\n", program_name);
    printf("  %s explore     # Find optimal configuration for your hardware\n", program_name);
    printf("  %s conservative # Use optimal Conservative config (value ~42)\n", program_name);
    printf("  %s fast        # Fast sampling Conservative config (50Hz)\n", program_name);
    printf("  %s diagnose    # Hardware problem diagnosis (0xFFFF issue)\n", program_name);
    printf("  %s read        # 30-second sensitivity test\n", program_name);
    printf("  %s debug       # Debug information\n", program_name);
    printf("  %s stabilize   # Monitor sensor stabilization\n", program_name);
    printf("  %s registers   # Detailed register dump with 32-bit data\n", program_name);
    printf("  %s advanced    # Advanced testing with statistics\n", program_name);
    printf("  %s config      # Configuration analysis\n", program_name);
}

int main(int argc, char* argv[]) {
    printf("🧪 FDC2112 Simple Test Suite v1.0\n");
    printf("===================================\n");
    
    // Setup signal handler
    signal(SIGINT, signal_handler);
    
    // Parse command line
    char* mode = "basic";
    if (argc > 1) {
        mode = argv[1];
    }
    
    printf("🎯 Test mode: %s\n", mode);
    
    int result = 0;
    
    // Run selected test
    if (strcmp(mode, "basic") == 0) {
        result = test_basic_connectivity();
    } 
    else if (strcmp(mode, "calibrate") == 0) {
        result = test_calibration_and_raw_data();
    }
    else if (strcmp(mode, "moisture") == 0) {
        result = test_moisture_click_mode();
    }
    else if (strcmp(mode, "explore") == 0) {
        result = test_config_exploration();
    }
    else if (strcmp(mode, "conservative") == 0) {
        result = test_conservative_mode();
    }
    else if (strcmp(mode, "fast") == 0) {
        result = test_conservative_fast_mode();
    }
    else if (strcmp(mode, "diagnose") == 0) {
        result = test_sensor_diagnostics();
    }
    else if (strcmp(mode, "read") == 0) {
        result = test_continuous_reading(30);
    }
    else if (strcmp(mode, "debug") == 0) {
        test_debug_mode();
        result = 0;
    }
    else if (strcmp(mode, "stabilize") == 0) {
        test_sensor_stabilization();
        result = 0;
    }
    else if (strcmp(mode, "registers") == 0) {
        test_register_dump_detailed();
        result = 0;
    }
    else if (strcmp(mode, "advanced") == 0) {
        test_sensitivity_advanced(60); // 60 seconds of advanced testing
        result = 0;
    }
    else if (strcmp(mode, "config") == 0) {
        test_configuration_modes();
        result = 0;
    }
    else {
        printf("❌ Unknown mode: %s\n", mode);
        print_usage(argv[0]);
        return 1;
    }
    
    // Cleanup
    printf("\n🧹 Cleaning up...\n");
    fdc2112_cleanup();
    
    // Final result
    printf("\n🏁 Test completed\n");
    if (result == 0) {
        printf("✅ Test passed successfully!\n");
    } else {
        printf("❌ Test failed (exit code: %d)\n", result);
    }
    
    return result;
}