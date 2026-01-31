/*
 * MDC Display Thread Implementation
 * Handles SSD1306 OLED display updates
 * Provides thread-safe display management with conditional updates
 */

#include "MDC_lib.h"
#include "libs/ssd1306_driver.h"
#include "libs/ssd1306_graphics.h"
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>

// External variables from MDC_lib.c
extern pthread_mutex_t state_mutex;
extern pthread_cond_t display_update_cond;
extern volatile int display_update_requested;
extern volatile int keep_running;

// External functions from MDC_lib.c
extern void mdc_update_display(mdc_system_state_t* state);
extern void* mdc_get_shared_axi_base(void);

// Safe display initialization function - WORKING VERSION
void try_initialize_display_safely(int* success) {
    *success = 0;
    
    printf("📺 Using SHARED memory mapping (optimized approach)...\n");
    
    // DIRECT APPROACH: Use shared memory only (consistent with other components)
    printf("📺 Step 1: Shared memory setup...\n");
    if (ssd1306_init_shared(mdc_get_shared_axi_base()) != SSD1306_SUCCESS) {
        printf("❌ Display shared memory failed\n");
        return;
    }
    
    printf("📺 Step 2: Hardware initialization (shared mode)...\n");
    if (ssd1306_begin(SSD1306_SWITCHCAPVCC, SSD1306_I2C_ADDRESS) != 0) {
        printf("❌ Display hardware failed\n");
        return;
    }
    
    printf("📺 Step 3: Graphics initialization...\n");
    gfx_init(ssd1306_getBuffer(), SSD1306_WIDTH, SSD1306_HEIGHT);
    
    *success = 1;
    printf("✅ All display initialization completed (SHARED MODE)\n");
}

// ===== DISPLAY THREAD FUNCTION =====
void* mdc_display_thread_func(void* arg) {
    mdc_system_state_t* state = (mdc_system_state_t*)arg;
    
    printf("📺 MDC Display thread started (PASSIVE MODE)\n");
    
    // CRITICAL: Wait for ALL system components to be completely initialized
    printf("📺 Waiting for complete system initialization...\n");
    
    // FIXED: Deterministic wait instead of polling
    // Il problema era qui: aspettava in modo non deterministico
    usleep(1000000); // 1 secondo fisso per stabilizzazione sistema
    
    // Wait until system is fully initialized before attempting display
    int wait_cycles = 0;
    while (keep_running && !state->system_initialized && wait_cycles < 50) {
        usleep(100000); // Check every 100ms, max 5 seconds
        wait_cycles++;
    }
    
    if (!keep_running) {
        printf("📺 Display thread terminating - system shutdown during wait\n");
        return NULL;
    }
    
    if (!state->system_initialized) {
        printf("⚠️ System initialization timeout - proceeding with display init anyway\n");
    }
    
    // EXTENDED SAFETY: Fixed longer wait for I2C_1 controller stabilization
    printf("📺 System ready - waiting 5 seconds for I2C_1 controller stabilization...\n");
    sleep(5); // Aumentato da 3 a 5 secondi per stabilità
    
    // Try display initialization with full error protection
    printf("📺 Attempting safe display initialization...\n");
    
    int display_working = 0;
    
    // This should be completely safe now that all other I2C operations are done
    try_initialize_display_safely(&display_working);
    
    if (display_working) {
        printf("✅ Display initialized successfully - now listening for updates\n");
        
        // Update state to reflect successful initialization
        pthread_mutex_lock(&state_mutex);
        state->display_available = 1;
        pthread_mutex_unlock(&state_mutex);
        
    } else {
        printf("⚠️ Display initialization failed - continuing without display\n");
        
        // Update state to reflect failed initialization
        pthread_mutex_lock(&state_mutex);
        state->display_available = 0;
        pthread_mutex_unlock(&state_mutex);
    }
    
    while (keep_running) {
        pthread_mutex_lock(&state_mutex);
        
        // Wait for display update request with timeout
        struct timespec timeout;
        clock_gettime(CLOCK_REALTIME, &timeout);
        timeout.tv_nsec += 100000000; // 100ms timeout
        if (timeout.tv_nsec >= 1000000000) {
            timeout.tv_sec += 1;
            timeout.tv_nsec -= 1000000000;
        }
        
        while (!display_update_requested && keep_running) {
            if (pthread_cond_timedwait(&display_update_cond, &state_mutex, &timeout) != 0) {
                break; // Timeout
            }
        }
        
        if (display_update_requested && keep_running) {
            // Make local copy of state for thread safety
            mdc_system_state_t local_state = *state;
            display_update_requested = 0;
            
            pthread_mutex_unlock(&state_mutex);
            
            // Only update display if it's working
            if (display_working) {
                printf("📺 Display update: showing mode and waveform\n");
                mdc_update_display(&local_state);
            }
        } else {
            pthread_mutex_unlock(&state_mutex);
        }
        
        // Check shutdown every millisecond for fast response
        if (!keep_running) {
            printf("🔄 Display thread received shutdown signal\n");
            break;
        }
        
        usleep(1000); // 1ms delay
    }
    
    printf("📺 MDC Display thread terminated\n");
    return NULL;
}