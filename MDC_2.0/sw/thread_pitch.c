/*
 * MDC Pitch Control Thread Implementation
 * Handles FDC2112 capacitive sensor for pitch modulation
 * Provides cached sensor values for the audio thread
 */

#include "MDC_lib.h"
#include "libs/fdc2112_driver.h"
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <sched.h>
#include <unistd.h>

// External variables from MDC_lib.c
extern pthread_mutex_t fdc_mutex;
extern volatile uint16_t fdc_cached_value;
extern volatile int fdc_cache_valid;
extern volatile int keep_running;

// Static calibration variables
static uint16_t pitch_baseline = 0;
static int pitch_calibrated = 0;
static float pitch_smoothed = 32768.0f; // Smoothed value for gentle transitions

// ===== PITCH CONTROL THREAD FUNCTION =====
void* mdc_pitch_thread_func(void* arg) {
    mdc_system_state_t* state = (mdc_system_state_t*)arg;
    
    printf("🎯 MDC Pitch control thread started (FDC2112)\n");
    
    // Set LOW priority to avoid interfering with audio thread
    struct sched_param param;
    param.sched_priority = 10; // Much lower than audio (99)
    pthread_setschedparam(pthread_self(), SCHED_OTHER, &param);
    
    // Wait for system to stabilize
    usleep(500000); // 500ms
    
    // Auto-calibration: Use pre-calibrated baseline from MDC init
    if (state->fdc2112_available && state->fdc2112_calibrated) {
        printf("🔧 Using FDC2112 calibration from system initialization\n");
        pitch_calibrated = 1;
        pitch_baseline = fdc2112_get_calibrated_baseline();  // Get actual calibrated value
        printf("✅ Pitch control ready with pre-calibrated baseline: %u\n", pitch_baseline);
    } else if (state->fdc2112_available && !pitch_calibrated) {
        printf("🔧 Auto-calibrating pitch sensor (5 seconds)...\n");
        printf("🔧 Keep sensor in neutral position!\n");
        
        uint32_t sum = 0;
        int valid_samples = 0;
        
        // Collect samples for 5 seconds at 10Hz
        for (int i = 0; i < 50; i++) {
            uint16_t reading = fdc2112_read_word(FDC2112_REG_DATA_CH0);
            if (reading > 0 && reading != 0xFFFF) {
                sum += reading;
                valid_samples++;
            }
            usleep(100000); // 100ms between samples
        }
        
        if (valid_samples > 10) {
            pitch_baseline = sum / valid_samples;
            pitch_calibrated = 1;
            state->fdc2112_calibrated = 1;
            printf("✅ Pitch calibration complete! Baseline: %u (from %d samples)\n", 
                   pitch_baseline, valid_samples);
        } else {
            printf("❌ Pitch calibration failed! Not enough valid samples\n");
        }
    }
    
    while (keep_running) {
        if (state->fdc2112_available) {
            // Read FDC2112 sensor (isolated from audio thread)
            uint16_t sensor_reading = fdc2112_read_word(FDC2112_REG_DATA_CH0);
            
            // Update cached value thread-safely
            pthread_mutex_lock(&fdc_mutex);
            if (sensor_reading > 0 && sensor_reading != 0xFFFF) {
                // ULTRA-SENSITIVE DEBUG: Print OGNI variazione, anche di 1 unità!
                static uint16_t last_raw_value = 0;
                static int debug_counter = 0;
                
                // Mostra TUTTE le variazioni per testare sensibilità
                if (sensor_reading != last_raw_value) {
                    int16_t variation = (int16_t)sensor_reading - (int16_t)last_raw_value;
                    printf("🔍 FDC2112 ULTRA-SENSITIVE: %u → %u (Δ=%+d) [Baseline: %u]\n", 
                           last_raw_value, sensor_reading, variation, pitch_baseline);
                    last_raw_value = sensor_reading;
                }
                
                // Sempre mostra i primi 10 valori per debug completo
                debug_counter++;
                if (debug_counter <= 10) {
                    printf("🎯 FDC2112 Reading #%d: Raw=%u, Baseline=%u\n", 
                           debug_counter, sensor_reading, pitch_baseline);
                }
                
                // Calculate pitch relative to baseline (if calibrated)
                float target_pitch;
                if (pitch_calibrated) {
                    // Convert to signed difference from baseline
                    int16_t pitch_delta = (int16_t)sensor_reading - (int16_t)pitch_baseline;
                    
                    // Store as unsigned offset from center (32768)
                    // Positive delta = higher pitch, negative = lower pitch
                    target_pitch = (float)(32768 + pitch_delta);
                } else {
                    // Without calibration, use raw value
                    target_pitch = (float)sensor_reading;
                }
                
                // Apply low-pass filter for smooth transitions (alpha = 0.3 = responsive, 0.1 = gentle)
                float alpha = 0.25f; // More responsive for real-time pitch control
                pitch_smoothed = pitch_smoothed * (1.0f - alpha) + target_pitch * alpha;
                
                // Update cached value with smoothed result
                fdc_cached_value = (uint16_t)pitch_smoothed;
                
                fdc_cache_valid = 1;
                
                // Debug: print calibrated values less frequently (every 1000 reads = ~10 seconds at 100Hz)
                debug_counter++;
                if (debug_counter >= 1000) {
                    if (pitch_calibrated) {
                        int16_t delta = (int16_t)sensor_reading - (int16_t)pitch_baseline;
                        printf("🎯 FDC2112 - Raw: %u, Baseline: %u, Delta: %+d, Smoothed: %u\n", 
                               sensor_reading, pitch_baseline, delta, fdc_cached_value);
                    } else {
                        printf("🎯 FDC2112 raw value: %u (not calibrated)\n", sensor_reading);
                    }
                    debug_counter = 0;
                }
            }
            pthread_mutex_unlock(&fdc_mutex);
            
            // Update at 30Hz for ULTRA-HIGH RESOLUTION mode (slower but maximum precision)
            usleep(33000); // 33ms = 30Hz per dare tempo al sensore ultra-high resolution
        } else {
            // Sleep longer if FDC not available
            usleep(100000); // 100ms
        }
        
        // Check shutdown every 200ms for fast response (4 cycles at 20Hz)  
        static int shutdown_check_counter = 0;
        shutdown_check_counter++;
        if (shutdown_check_counter >= 4) { // 4 cycles = 200ms at 20Hz
            shutdown_check_counter = 0;
            if (!keep_running) {
                printf("🔄 Pitch thread received shutdown signal\n");
                break;
            }
        }
    }
    
    printf("🎯 MDC Pitch control thread terminated\n");
    return NULL;
}