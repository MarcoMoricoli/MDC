/*
 * W25Q64 Flash Memory Driver Test Program
 * Tests basic hardware access functions
 * Author: MDC Development Team
 * Date: 2025.09.23
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <time.h>
#include "libs/w25q64_driver.h"

// Test data patterns
static const uint8_t test_pattern_aa[] = {0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA};
static const uint8_t test_pattern_55[] = {0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55};
static const uint8_t test_pattern_ff[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

void print_test_header(const char *test_name) {
    printf("\n");
    for (int i = 0; i < 60; i++) printf("=");
    printf("\n🧪 %s\n", test_name);
    for (int i = 0; i < 60; i++) printf("=");
    printf("\n");
}

void print_test_result(const char *test_name, int result) {
    if (result == 0) {
        printf("✅ %s: PASSED\n", test_name);
    } else {
        printf("❌ %s: FAILED\n", test_name);
    }
}

/*
 * Test 1: QSPI Controller Initialization
 */
int test_qspi_init(void) {
    printf("🔧 Testing QSPI controller initialization...\n");
    
    int result = w25q64_init();
    if (result != 0) {
        printf("❌ Failed to initialize QSPI controller\n");
        return -1;
    }
    
    // Now also call the hardware initialization directly
    int hw_result = w25q64_init_qspi_controller();
    if (hw_result != 0) {
        printf("❌ Failed to initialize QSPI hardware controller\n");
        return -1;
    }
    
    printf("✅ QSPI controller initialized successfully\n");
    return 0;
}

/*
 * Test 2: JEDEC ID Reading
 */
int test_jedec_id(void) {
    printf("🔍 Testing JEDEC ID reading...\n");
    
    uint32_t jedec_id;
    int result = w25q64_read_jedec_id(&jedec_id);
    
    if (result != 0) {
        printf("❌ Failed to read JEDEC ID\n");
        return -1;
    }
    
    printf("📊 JEDEC ID: 0x%06X\n", jedec_id);
    
    // Check for expected Winbond W25Q64 ID
    if ((jedec_id & 0xFFFFFF) == 0xEF4017) {
        printf("✅ Winbond W25Q64 detected (Manufacturer: 0x%02X, Type: 0x%02X, Capacity: 0x%02X)\n",
               (jedec_id >> 16) & 0xFF, (jedec_id >> 8) & 0xFF, jedec_id & 0xFF);
        return 0;
    } else {
        printf("⚠️ Unexpected device ID - Expected: 0xEF4017, Got: 0x%06X\n", jedec_id);
        return -1;
    }
}

/*
 * Test 3: Flash Erase Operation
 */
int test_flash_erase(void) {
    printf("🧹 Testing flash sector erase...\n");
    
    uint32_t test_address = 0x1000; // Second sector (4KB aligned)
    
    printf("📍 Erasing sector at address 0x%08X\n", test_address);
    
    int result = w25q64_erase_sector(test_address);
    if (result != 0) {
        printf("❌ Failed to erase sector\n");
        return -1;
    }
    
    printf("✅ Sector erase completed\n");
    
    // Verify erase (should read all 0xFF)
    uint8_t read_buffer[256];
    result = w25q64_read_flash_data(test_address, read_buffer, sizeof(read_buffer));
    if (result != 0) {
        printf("❌ Failed to read after erase\n");
        return -1;
    }
    
    // Check if all bytes are 0xFF (erased state)
    for (int i = 0; i < sizeof(read_buffer); i++) {
        if (read_buffer[i] != 0xFF) {
            printf("❌ Erase verification failed at offset %d: expected 0xFF, got 0x%02X\n", 
                   i, read_buffer[i]);
            return -1;
        }
    }
    
    printf("✅ Erase verification passed - all bytes are 0xFF\n");
    return 0;
}

/*
 * Test 4: Flash Write Operation
 */
int test_flash_write(void) {
    printf("✏️ Testing flash page write...\n");
    
    uint32_t test_address = 0x1000; // Same sector as erase test
    
    // Test writing pattern 0xAA
    printf("📝 Writing test pattern 0xAA to address 0x%08X\n", test_address);
    
    int result = w25q64_write_flash_page(test_address, test_pattern_aa, sizeof(test_pattern_aa));
    if (result != 0) {
        printf("❌ Failed to write test pattern\n");
        return -1;
    }
    
    printf("✅ Page write completed\n");
    return 0;
}

/*
 * Test 5: Flash Read Operation
 */
int test_flash_read(void) {
    printf("📖 Testing flash read operation...\n");
    
    uint32_t test_address = 0x1000;
    uint8_t read_buffer[8];
    
    printf("📍 Reading from address 0x%08X\n", test_address);
    
    int result = w25q64_read_flash_data(test_address, read_buffer, sizeof(read_buffer));
    if (result != 0) {
        printf("❌ Failed to read from flash\n");
        return -1;
    }
    
    printf("📊 Read data: ");
    for (int i = 0; i < sizeof(read_buffer); i++) {
        printf("0x%02X ", read_buffer[i]);
    }
    printf("\n");
    
    // Verify data matches what we wrote
    if (memcmp(read_buffer, test_pattern_aa, sizeof(test_pattern_aa)) == 0) {
        printf("✅ Read verification passed - data matches written pattern\n");
        return 0;
    } else {
        printf("❌ Read verification failed - data mismatch\n");
        return -1;
    }
}

/*
 * Test 6: Write/Read Pattern Test
 */
int test_write_read_patterns(void) {
    printf("🔄 Testing multiple write/read patterns...\n");
    
    uint32_t base_address = 0x2000; // Third sector
    
    // Erase the test sector first
    printf("🧹 Erasing test sector...\n");
    if (w25q64_erase_sector(base_address) != 0) {
        printf("❌ Failed to erase test sector\n");
        return -1;
    }
    
    // Test different patterns
    struct {
        const uint8_t *pattern;
        const char *name;
        uint32_t offset;
    } tests[] = {
        {test_pattern_aa, "0xAA pattern", 0x00},
        {test_pattern_55, "0x55 pattern", 0x10},
        {test_pattern_ff, "0xFF pattern", 0x20}
    };
    
    for (int i = 0; i < sizeof(tests)/sizeof(tests[0]); i++) {
        uint32_t addr = base_address + tests[i].offset;
        uint8_t read_buffer[8];
        
        printf("📝 Testing %s at 0x%08X\n", tests[i].name, addr);
        
        // Write pattern
        if (w25q64_write_flash_page(addr, tests[i].pattern, 8) != 0) {
            printf("❌ Failed to write %s\n", tests[i].name);
            return -1;
        }
        
        // Read back
        if (w25q64_read_flash_data(addr, read_buffer, 8) != 0) {
            printf("❌ Failed to read %s\n", tests[i].name);
            return -1;
        }
        
        // Verify
        if (memcmp(read_buffer, tests[i].pattern, 8) == 0) {
            printf("✅ %s verification passed\n", tests[i].name);
        } else {
            printf("❌ %s verification failed\n", tests[i].name);
            return -1;
        }
    }
    
    return 0;
}

/*
 * Test 7: Performance Benchmark
 */
int test_performance(void) {
    printf("⚡ Testing read/write performance...\n");
    
    uint32_t test_address = 0x3000;
    uint8_t test_data[256];
    uint8_t read_data[256];
    
    // Prepare test data
    for (int i = 0; i < 256; i++) {
        test_data[i] = i & 0xFF;
    }
    
    // Erase sector
    if (w25q64_erase_sector(test_address) != 0) {
        printf("❌ Failed to erase performance test sector\n");
        return -1;
    }
    
    // Write performance test
    struct timespec start, end;
    clock_gettime(CLOCK_MONOTONIC, &start);
    
    if (w25q64_write_flash_page(test_address, test_data, 256) != 0) {
        printf("❌ Failed to write performance test data\n");
        return -1;
    }
    
    clock_gettime(CLOCK_MONOTONIC, &end);
    double write_time = (end.tv_sec - start.tv_sec) + (end.tv_nsec - start.tv_nsec) / 1e9;
    
    // Read performance test
    clock_gettime(CLOCK_MONOTONIC, &start);
    
    if (w25q64_read_flash_data(test_address, read_data, 256) != 0) {
        printf("❌ Failed to read performance test data\n");
        return -1;
    }
    
    clock_gettime(CLOCK_MONOTONIC, &end);
    double read_time = (end.tv_sec - start.tv_sec) + (end.tv_nsec - start.tv_nsec) / 1e9;
    
    // Verify data integrity
    if (memcmp(test_data, read_data, 256) != 0) {
        printf("❌ Performance test data verification failed\n");
        return -1;
    }
    
    printf("📊 Performance Results:\n");
    printf("   Write: %.2f ms (%.2f KB/s)\n", write_time * 1000, 0.256 / write_time);
    printf("   Read:  %.2f ms (%.2f KB/s)\n", read_time * 1000, 0.256 / read_time);
    
    return 0;
}

/*
 * Main test function
 */
int main(int argc, char *argv[]) {
    printf("🚀 W25Q64 Flash Memory Driver Test Suite\n");
    printf("==========================================\n");
    
    int tests_passed = 0;
    int tests_total = 7;
    
    // Test 1: QSPI Initialization
    print_test_header("QSPI Controller Initialization");
    if (test_qspi_init() == 0) tests_passed++;
    
    // Test 2: JEDEC ID
    print_test_header("JEDEC ID Reading");
    if (test_jedec_id() == 0) tests_passed++;
    
    // Test 3: Flash Erase
    print_test_header("Flash Sector Erase");
    if (test_flash_erase() == 0) tests_passed++;
    
    // Test 4: Flash Write
    print_test_header("Flash Page Write");
    if (test_flash_write() == 0) tests_passed++;
    
    // Test 5: Flash Read
    print_test_header("Flash Read Operation");
    if (test_flash_read() == 0) tests_passed++;
    
    // Test 6: Pattern Tests
    print_test_header("Write/Read Pattern Testing");
    if (test_write_read_patterns() == 0) tests_passed++;
    
    // Test 7: Performance
    print_test_header("Performance Benchmark");
    if (test_performance() == 0) tests_passed++;
    
    // Cleanup
    w25q64_deinit();
    w25q64_cleanup();  // Add hardware cleanup
    
    // Summary
    printf("\n");
    for (int i = 0; i < 60; i++) printf("=");
    printf("\n📋 TEST SUMMARY\n");
    for (int i = 0; i < 60; i++) printf("=");
    printf("\n");
    printf("Tests passed: %d/%d\n", tests_passed, tests_total);
    
    if (tests_passed == tests_total) {
        printf("🎉 ALL TESTS PASSED! W25Q64 driver is working correctly.\n");
        return 0;
    } else {
        printf("❌ Some tests failed. Check hardware connections and driver implementation.\n");
        return 1;
    }
}