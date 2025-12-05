/*
 * test_arduino_samples.c - Test program for W25Q64 Arduino sample reading
 * Tests the Arduino sample reading functionality without full MDC system
 * Verifies that the 4 samples written by Arduino can be detected and read
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <time.h>
#include "libs/w25q64_driver.h"

// Test configuration
#define TEST_BUFFER_SIZE    1024    // Samples to read for testing
#define AUDIO_SAMPLE_RATE   48000   // Expected sample rate

static volatile int keep_running = 1;

// Signal handler for clean exit
void signal_handler(int sig) {
    printf("\n🛑 Received signal %d, shutting down...\n", sig);
    keep_running = 0;
}

void print_sample_info(const arduino_sample_t *sample, int index) {
    printf("📋 Sample %d:\n", index);
    printf("   Name: %s\n", sample->name);
    printf("   Address: 0x%06X\n", sample->start_address);
    printf("   Size: %d KB (%d bytes)\n", sample->size / 1024, sample->size);
    printf("   Sample Rate: %d Hz\n", sample->sample_rate);
    printf("   Bits/Sample: %d\n", sample->bits_per_sample);
    printf("   Channels: %d (%s)\n", sample->channels, 
           sample->channels == 1 ? "Mono" : "Stereo");
    printf("   Valid: %s\n", sample->valid ? "✅ Yes" : "❌ No");
    printf("\n");
}

void test_sample_data_quality(const arduino_sample_t *sample, int index) {
    if (!sample->valid) {
        printf("⚠️ Sample %d is not valid, skipping data test\n", index);
        return;
    }
    
    printf("🔬 Testing data quality for sample %d...\n", index);
    
    int16_t test_buffer[TEST_BUFFER_SIZE];
    int samples_read = w25q64_load_arduino_sample(index, test_buffer, 0, TEST_BUFFER_SIZE);
    
    if (samples_read <= 0) {
        printf("❌ Failed to read sample %d data\n", index);
        return;
    }
    
    printf("✅ Successfully read %d samples from slot %d\n", samples_read, index);
    
    // Analyze audio data statistics
    int16_t min_val = test_buffer[0];
    int16_t max_val = test_buffer[0];
    int32_t sum = 0;
    int zero_count = 0;
    
    for (int i = 0; i < samples_read; i++) {
        int16_t sample = test_buffer[i];
        if (sample < min_val) min_val = sample;
        if (sample > max_val) max_val = sample;
        sum += sample;
        if (sample == 0) zero_count++;
    }
    
    int32_t avg = sum / samples_read;
    int16_t range = max_val - min_val;
    float zero_percent = (float)zero_count * 100.0f / samples_read;
    
    printf("📊 Audio Statistics:\n");
    printf("   Min: %d, Max: %d, Range: %d\n", min_val, max_val, range);
    printf("   Average: %d\n", avg);
    printf("   Zero samples: %d (%.1f%%)\n", zero_count, zero_percent);
    
    // Quality assessment
    if (range < 100) {
        printf("⚠️ Low dynamic range - might be silence or very quiet\n");
    } else if (range > 32000) {
        printf("✅ Good dynamic range - likely contains audio\n");
    } else {
        printf("📈 Moderate dynamic range - contains some audio content\n");
    }
    
    if (zero_percent > 80.0f) {
        printf("⚠️ High percentage of zeros - might be mostly silence\n");
    }
    
    printf("\n");
}

void test_streaming_simulation(const arduino_sample_t *sample, int index) {
    if (!sample->valid) {
        return;
    }
    
    printf("🎵 Simulating streaming playback for sample %d...\n", index);
    
    const int chunk_size = 256;  // Small chunks for streaming simulation
    const int total_chunks = 5;  // Test first 5 chunks
    int16_t chunk_buffer[256];
    
    for (int chunk = 0; chunk < total_chunks; chunk++) {
        uint32_t offset = chunk * chunk_size;
        int samples_read = w25q64_load_arduino_sample(index, chunk_buffer, offset, chunk_size);
        
        if (samples_read <= 0) {
            printf("❌ Failed to read chunk %d\n", chunk);
            break;
        }
        
        // Simulate processing time
        usleep(5000); // 5ms delay to simulate real-time processing
        
        printf("📦 Chunk %d: %d samples loaded (offset: %d)\n", 
               chunk, samples_read, offset);
    }
    
    printf("✅ Streaming simulation completed for sample %d\n\n", index);
}

int main() {
    printf("🧪 W25Q64 Arduino Sample Test Program\n");
    printf("=====================================\n\n");
    
    // Install signal handlers
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    
    // Initialize W25Q64 driver
    printf("🔧 Initializing W25Q64 driver...\n");
    if (w25q64_init() != 0) {
        printf("❌ Failed to initialize W25Q64 driver\n");
        return -1;
    }
    printf("✅ W25Q64 driver initialized successfully\n\n");
    
    // Scan for Arduino samples
    arduino_sample_t arduino_samples[4];
    printf("🔍 Scanning for Arduino samples...\n");
    int valid_samples = w25q64_scan_arduino_samples(arduino_samples);
    
    if (valid_samples == 0) {
        printf("❌ No valid Arduino samples found!\n");
        printf("💡 Make sure Arduino has written samples to the W25Q64 chips\n");
        w25q64_deinit();
        return -1;
    }
    
    printf("✅ Found %d valid Arduino samples\n\n", valid_samples);
    
    // Display detailed information for each sample
    printf("📋 Sample Information:\n");
    printf("======================\n");
    for (int i = 0; i < 4; i++) {
        print_sample_info(&arduino_samples[i], i);
    }
    
    // Test data quality for each valid sample
    printf("🔬 Data Quality Tests:\n");
    printf("======================\n");
    for (int i = 0; i < 4; i++) {
        if (arduino_samples[i].valid) {
            test_sample_data_quality(&arduino_samples[i], i);
        }
    }
    
    // Test streaming simulation for first valid sample
    printf("🎵 Streaming Simulation:\n");
    printf("========================\n");
    for (int i = 0; i < 4; i++) {
        if (arduino_samples[i].valid) {
            test_streaming_simulation(&arduino_samples[i], i);
            break; // Test only first valid sample to keep output manageable
        }
    }
    
    // Memory usage info
    printf("💾 Memory Layout Verification:\n");
    printf("==============================\n");
    for (int i = 0; i < 4; i++) {
        uint32_t expected_addr = 0x000000 + (i * 0x10000);
        uint32_t actual_addr = w25q64_get_arduino_slot_address(i);
        
        printf("Slot %d: Expected 0x%06X, Actual 0x%06X %s\n", 
               i, expected_addr, actual_addr,
               (expected_addr == actual_addr) ? "✅" : "❌");
    }
    printf("\n");
    
    // Performance test for first valid sample
    printf("⚡ Performance Test:\n");
    printf("===================\n");
    if (valid_samples > 0) {
        // Find first valid sample
        int test_slot = -1;
        for (int i = 0; i < 4; i++) {
            if (arduino_samples[i].valid) {
                test_slot = i;
                break;
            }
        }
        
        if (test_slot >= 0) {
            printf("🏃 Testing read performance on slot %d...\n", test_slot);
            
            const int perf_samples = 4800; // 0.1 second at 48kHz
            int16_t *perf_buffer = malloc(perf_samples * sizeof(int16_t));
            
            if (perf_buffer) {
                // Time the read operation
                clock_t start = clock();
                int samples_read = w25q64_load_arduino_sample(test_slot, perf_buffer, 0, perf_samples);
                clock_t end = clock();
                
                if (samples_read > 0) {
                    double time_taken = ((double)(end - start)) / CLOCKS_PER_SEC;
                    double samples_per_sec = samples_read / time_taken;
                    double realtime_ratio = samples_per_sec / AUDIO_SAMPLE_RATE;
                    
                    printf("📈 Performance Results:\n");
                    printf("   Samples read: %d\n", samples_read);
                    printf("   Time taken: %.3f ms\n", time_taken * 1000);
                    printf("   Read rate: %.0f samples/sec\n", samples_per_sec);
                    printf("   Real-time ratio: %.1fx\n", realtime_ratio);
                    
                    if (realtime_ratio >= 1.0) {
                        printf("✅ Performance is adequate for real-time playback\n");
                    } else {
                        printf("⚠️ Performance may be insufficient for real-time playback\n");
                    }
                } else {
                    printf("❌ Performance test failed - could not read samples\n");
                }
                
                free(perf_buffer);
            } else {
                printf("❌ Could not allocate memory for performance test\n");
            }
        }
    }
    printf("\n");
    
    // Final summary
    printf("📊 Test Summary:\n");
    printf("================\n");
    printf("Valid samples found: %d/4\n", valid_samples);
    printf("Arduino compatibility: %s\n", 
           valid_samples > 0 ? "✅ Compatible" : "❌ No samples detected");
    printf("System status: %s\n", 
           valid_samples > 0 ? "✅ Ready for audio playback" : "❌ Needs Arduino sample upload");
    
    // Cleanup
    printf("\n🧹 Cleaning up...\n");
    w25q64_deinit();
    printf("✅ Test completed successfully\n");
    
    return 0;
}