/*
 * Musical Digital Controller (MDC) - Main Application
 * DE10-Nano FPGA Musical Instrument
 * 
 * Features:
 * - Multi-threaded architecture: Audio, Pitch Control, Display
 * - SYNTHESIS Mode: Real-time mathematical wave synthesis  
 * - WAV Mode: Sample playback from W25Q64 PCM memory
 * - FDC2112 capacitive sensor for pitch modulation
 * - 12 musical keys + 3 switches (mode + waveform selection)
 * - PCM5102A DAC audio output via I2S (48kHz)
 * - SSD1306 OLED display for visual feedback
 */

#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <unistd.h>
#include <time.h>
#include <stdint.h>
#include <math.h>
#include <pthread.h>
#include <sched.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// MDC System includes
#include "MDC_lib.h"
#include "libs/i2s_driver.h"
#include "libs/i2s_driver_math.h"
#include "libs/button_driver.h"
#include "libs/fdc2112_driver.h"
#include "libs/ssd1306_driver.h"

// ===== GLOBAL VARIABLES =====
static volatile int keep_running = 1;
static mdc_system_state_t mdc_state;

// Thread management
static pthread_t audio_thread;
static pthread_t input_thread;
static pthread_t pitch_thread;
static pthread_t display_thread;

// Thread control flags
static volatile int audio_thread_active = 0;
static volatile int input_thread_active = 0;
static volatile int pitch_thread_active = 0;
static volatile int display_thread_active = 0;

// ===== FUNCTION PROTOTYPES =====
void signal_handler(int sig);

// ===== SIGNAL HANDLER =====
void signal_handler(int sig) {
    static int signal_count = 0;
    signal_count++;
    
    if (signal_count == 1) {
        printf("\n\n🔄 Graceful shutdown initiated (Ctrl+C)...\n");
        
        // Signal all threads to stop
        mdc_set_keep_running(0);
        keep_running = 0;
        
        // Stop all threads
        audio_thread_active = 0;
        pitch_thread_active = 0;
        display_thread_active = 0;
        
        // Signal display thread to wake up and exit
        mdc_request_display_update();
    } else if (signal_count == 2) {
        printf("\n⚠️ Second signal received - forcing immediate exit\n");
        exit(1);
    } else {
        printf("\n💀 Third signal received - terminating immediately\n");
        _exit(1);
    }
}

// ===== MAIN FUNCTION =====
int main() {
    printf("🎵 Musical Digital Controller (MDC) v3.0\n");
    printf("🏗️ Multi-threaded Architecture: Audio + Pitch + Display\n\n");
    
    // Setup signal handlers
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    
    // ===== SYSTEM INITIALIZATION =====
    printf("🚀 Initializing MDC system...\n");
    
    // Initialize system state
    mdc_init_state(&mdc_state);
    
    // Initialize complete system using centralized function
    if (mdc_initialize_system(&mdc_state) != 0) {
        printf("❌ Failed to initialize MDC system\n");
        return 1;
    }
    
    // Sync state with current hardware switches
    mdc_sync_state_with_switches(&mdc_state);
    mdc_print_system_status(&mdc_state);
    
    // ===== THREAD CREATION =====
    printf("\n🚀 Starting application threads...\n");
    
    // 1. Start Audio Thread (highest priority - real-time 48kHz)
    audio_thread_active = 1;
    if (pthread_create(&audio_thread, NULL, mdc_audio_thread_func, &mdc_state) != 0) {
        printf("❌ Failed to create audio thread\n");
        mdc_cleanup_system(&mdc_state);
        return -1;
    }
    printf("✅ Audio thread started (48kHz real-time)\n");
    
    // 2. Start Input & Control Thread
    input_thread_active = 1;
    if (pthread_create(&input_thread, NULL, mdc_input_thread_func, &mdc_state) != 0) {
        printf("❌ Failed to create input & control thread\n");
        input_thread_active = 0;
    } else {
        printf("✅ Input & Control thread started (buttons, switches)\n");
    }

    // 3. Start Pitch Control Thread (if FDC2112 available)
    if (mdc_state.fdc2112_available) {
        pitch_thread_active = 1;
        if (pthread_create(&pitch_thread, NULL, mdc_pitch_thread_func, &mdc_state) != 0) {
            printf("❌ Failed to create pitch control thread\n");
            pitch_thread_active = 0;
        } else {
            printf("✅ Pitch control thread started (FDC2112)\n");
        }
    } else {
        printf("⚠️ Pitch control thread skipped (FDC2112 not available)\n");
    }
    
    // ===== SYSTEM STABILIZATION =====
    printf("\n⏳ Waiting for core system stabilization...\n");
    sleep(2); // Let core threads stabilize
    
    // 4. Start Display Thread LAST - COMPLETELY INDEPENDENT
    // Note: Display thread starts regardless of initial availability status
    // It will determine its own availability and set the flag accordingly
    display_thread_active = 1;
    if (pthread_create(&display_thread, NULL, mdc_display_thread_func, &mdc_state) != 0) {
        printf("❌ Failed to create display thread\n");
        display_thread_active = 0;
    } else {
        printf("✅ Display thread started (INDEPENDENT MODE)\n");
        // Initial display update will be triggered by the thread itself when ready
    }
    
    // ===== MAIN LOOP =====
    printf("\n🔄 Main thread ready - Press Ctrl+C to terminate\n");
    printf("🎹 System running with %d active threads\n", 
           1 + (input_thread_active ? 1 : 0) + (pitch_thread_active ? 1 : 0) + (display_thread_active ? 1 : 0));
    
    while (keep_running) {
        usleep(100000); // Sleep 100ms - main thread just waits
    }
    
    // ===== CLEANUP =====
    printf("\n🧹 Terminating threads and cleaning up...\n");
    
    // Simple timeout with fallback to pthread_join
    // First give threads a moment to see the shutdown signal
    usleep(500000); // 500ms for threads to see keep_running = 0
    
    // Wait for audio thread (most critical)
    if (audio_thread_active) {
        printf("⏳ Waiting for audio thread...\n");
        pthread_join(audio_thread, NULL);
        printf("✅ Audio thread terminated\n");
    }
    
    // Wait for input thread
    if (input_thread_active) {
        printf("⏳ Waiting for input & control thread...\n");
        pthread_join(input_thread, NULL);
        printf("✅ Input & Control thread terminated\n");
    }
    
    // Wait for pitch thread
    if (pitch_thread_active) {
        printf("⏳ Waiting for pitch control thread...\n");
        pthread_join(pitch_thread, NULL);
        printf("✅ Pitch control thread terminated\n");
    }
    
    // Wait for display thread
    if (display_thread_active) {
        printf("⏳ Waiting for display thread...\n");
        pthread_join(display_thread, NULL);
        printf("✅ Display thread terminated\n");
    }
    
    // Cleanup system
    if (mdc_state.system_initialized) {
        mdc_cleanup_system(&mdc_state);
    }
    
    printf("🎵 Musical Digital Controller terminated successfully\n");
    return 0;
}
