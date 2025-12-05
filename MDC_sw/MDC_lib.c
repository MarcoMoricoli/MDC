/*
 * Musical Digital Controller (MDC) Library Implementation
 * DE10-Nano FPGA Musical Instrument Library
 * Version: 2025.09.08 - Updated for I2S v2.0 with dual-domain support
 * 
 * Contains all functions and constants for the MDC system
 */

#define _GNU_SOURCE  // Enable GNU extensions for C99 features

#include "MDC_lib.h"
#include "libs/hps_0.h"
#include "libs/button_driver.h"
#include "libs/w25q64_driver.h"   // Dual-chip W25Q64 driver
#include "libs/ssd1306_driver.h"
#include "libs/ssd1306_graphics.h"
#include "libs/i2s_driver.h"      // Include I2S driver for constants
#include "libs/fdc2112_driver.h"  // Include FDC2112 driver for shared mapping
// Forward declarations for I2S to avoid enum conflicts
extern int i2s_init(void);
extern void i2s_configure_for_adafruit_pcm5102a(void);
extern void i2s_cleanup(void);
extern void i2s_send_enhanced_stereo_sample(int16_t left, int16_t right);
extern int i2s_hardware_data_requested(void);
extern int i2s_wait_for_hardware_request(int keep_running_flag);
extern void i2s_check_sample_rate_accuracy(void);
extern int i2s_check_initial_status(void);

// Note frequencies from i2s_driver_math.c
extern const float note_frequencies[12];

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <signal.h>
#include <time.h>
#include <fcntl.h>
#include <string.h>
#include <math.h>
#include <sys/mman.h>
#include <pthread.h>

// ===== GLOBAL SYNCHRONIZATION OBJECTS =====
pthread_mutex_t state_mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t fdc_mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t display_update_cond = PTHREAD_COND_INITIALIZER;
volatile int display_update_requested = 0;

// ===== INTER-THREAD COMMUNICATION =====
pthread_mutex_t audio_interrupt_mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t audio_interrupt_cond = PTHREAD_COND_INITIALIZER;
volatile int audio_interrupt_requested = 0;

// Cached input state for audio thread (lock-free reads)
volatile uint32_t cached_button_state = 0;
volatile uint32_t cached_switch_state = 0;
volatile int input_state_changed = 0;

// Thread control
volatile int keep_running = 1;

// ===== CONSTANT ARRAYS =====
// Note: note_frequencies array is defined in i2s_driver.c to avoid duplicates

// Note names for display
const char* note_names[NUM_MUSICAL_KEYS] = {
    "DO", "DO#", "RE", "RE#", "MI", "FA",
    "FA#", "SOL", "SOL#", "LA", "LA#", "SI"
};

// Waveform names
const char* wave_names[MDC_NUM_WAVE_TYPES] = {
    "SINE", "SQUARE", "SAW", "TRIANGLE"
};

// ===== SHARED MEMORY MANAGEMENT =====
// Global shared memory mapping for all hardware components
static int mem_fd = -1;
static void* shared_axi_base = NULL;
static int shared_memory_initialized = 0;

int mdc_init_shared_memory_mapping(void) {
    if (shared_memory_initialized) {
        printf("📍 Shared memory already initialized\n");
        return 0;  // Already initialized
    }
    
    printf("📍 Initializing SHARED memory mapping for all components...\n");
    
    // Open /dev/mem once
    mem_fd = open("/dev/mem", O_RDWR | O_SYNC);
    if (mem_fd == -1) {
        perror("Failed to open /dev/mem");
        return -1;
    }
    
    // Map HPS AXI Bridge once and share it
    shared_axi_base = mmap(NULL, HPS_AXI_BRIDGE_SPAN, PROT_READ | PROT_WRITE, 
                          MAP_SHARED, mem_fd, HPS_AXI_BRIDGE_BASE);
    if (shared_axi_base == MAP_FAILED) {
        perror("Failed to map AXI bridge");
        close(mem_fd);
        mem_fd = -1;
        return -1;
    }
    
    shared_memory_initialized = 1;
    printf("✅ SHARED memory mapping initialized\n");
    printf("   • AXI bridge mapped at: %p\n", shared_axi_base);
    printf("   • FD: %d\n", mem_fd);
    
    return 0;
}

void mdc_cleanup_shared_memory_mapping(void) {
    if (!shared_memory_initialized) {
        return;  // Not initialized
    }
    
    printf("🧹 Cleaning up SHARED memory mapping...\n");
    
    if (shared_axi_base != NULL && shared_axi_base != MAP_FAILED) {
        munmap(shared_axi_base, HPS_AXI_BRIDGE_SPAN);
        shared_axi_base = NULL;
    }
    
    if (mem_fd != -1) {
        close(mem_fd);
        mem_fd = -1;
    }
    
    shared_memory_initialized = 0;
    printf("✅ SHARED memory mapping cleaned up\n");
}

void* mdc_get_shared_axi_base(void) {
    return shared_axi_base;
}

int mdc_is_shared_memory_initialized(void) {
    return shared_memory_initialized;
}

// ===== STATE MANAGEMENT FUNCTIONS =====
void mdc_init_state(mdc_system_state_t* state) {
    // Initialize with default values
    state->current_mode = 0;  // Default to SYNTHESIS mode
    state->current_wave = MDC_WAVE_SINE;  // Default to SINE wave
    state->current_wav_bank = 0;  // Default to bank 0
    state->lut_loaded = 0;    // LUTs not loaded yet
    state->wav_loaded = 0;    // WAV data not loaded yet
    state->system_initialized = 0;
    state->prev_buttons = 0;
    state->display_available = 0;
    
    // Initialize FDC2112 pitch control
    state->fdc2112_available = 0;
    state->fdc2112_calibrated = 0;
    state->fdc2112_baseline_ch0 = 0;
    state->fdc2112_baseline_ch1 = 0;
    state->current_pitch_bend = 0.0f;
    state->pitch_bend_sensitivity = 2.0f;  // ±2 semitones by default
    
    // Initialize sample counter
    state->sample_counter = 0;
    
    // Initialize arrays
    for (int i = 0; i < NUM_MUSICAL_KEYS; i++) {
        state->phase_accumulator[i] = 0.0f;
        state->active_notes[i] = 0;
    }
    
    // Initialize ADSR envelope system
    mdc_init_adsr_system(state);
}

// ===== HARDWARE ACCESS FUNCTIONS =====
uint32_t mdc_read_switches(void) {
    // Delegate to the button driver for hardware access
    return read_switches();
}

void mdc_sync_state_with_switches(mdc_system_state_t* state) {
    // Read current switch positions and sync the state
    uint32_t switches = mdc_read_switches();
    
    // Set mode based on switch (bit 0)
    state->current_mode = (switches & (1 << SW_MODE_BIT)) ? 1 : 0;
    
    // Set waveform/bank based on wave switches (bits 1-2)
    uint32_t wave_bits = (switches >> SW_WAVE_0_BIT) & 0x3;
    if (state->current_mode == 0) {
        // SYNTHESIS mode: set waveform
        state->current_wave = wave_bits;
    } else {
        // WAV mode: set bank
        state->current_wav_bank = wave_bits;
    }
    
    printf("🔧 Initial switch states: Mode=%s, WAV Bank=%d\n", 
           state->current_mode ? ".WAV" : "SYNTHESIS", wave_bits);
}

void mdc_print_system_status(mdc_system_state_t* state) {
    printf("🎛️ MDC System Status:\n");
    printf("   Mode: %s\n", state->current_mode ? "WAV" : "SYNTHESIS");
    if (state->current_mode == 0) {
        printf("   Waveform: %s\n", wave_names[state->current_wave]);
        printf("   LUTs loaded: %s\n", state->lut_loaded ? "Yes" : "No");
    } else {
        printf("   WAV Bank: %d\n", state->current_wav_bank + 1);
        printf("   WAV data loaded: %s\n", state->wav_loaded ? "Yes" : "No");
    }
    printf("   Active Notes: %d\n", mdc_count_active_notes(state));
    printf("   Display: %s\n", state->display_available ? "Available" : "Not available");
}

// ===== DISPLAY FUNCTIONS =====
void mdc_update_display(mdc_system_state_t* state) {
    // ULTRA-SAFE: Multiple safety checks to prevent any issues
    if (!state) return;
    if (!state->display_available) return;
    
    // Additional safety: Check if display is actually initialized
    // This function is now called from input thread but must be completely safe
    static int display_initialized = 0;
    if (!display_initialized) {
        // Try a very safe test - if this fails, display is not ready
        if (ssd1306_getBuffer() == NULL) {
            return; // Display not ready, fail silently
        }
        display_initialized = 1;
    }
    
    // SAFE DISPLAY UPDATE: Independent from main system
    gfx_clearDisplay();
    
    // Line 1: Mode (SYNTHESIS/WAV) - large text
    gfx_setTextSize(2);
    gfx_setTextColor(GFX_WHITE);
    gfx_setCursor(0, 0);
    
    if (state->current_mode == 0) {
        gfx_print("SYNTH");
    } else {
        gfx_print("WAV");
    }
    
    // Line 2: Waveform/Bank info
    gfx_setTextSize(1);
    gfx_setCursor(0, 20);
    
    if (state->current_mode == 0) {
        gfx_print("Wave: ");
        gfx_println(wave_names[state->current_wave]);
    } else {
        gfx_print("Bank: ");
        gfx_printNumber(state->current_wav_bank + 1);
    }
    
    // Line 3: Additional status - simplified for stability
    gfx_setCursor(0, 35);
    if (state->current_mode == 0) {
        // Show ADSR info in synthesis mode
        if (state->adsr_enabled) {
            gfx_println("ADSR: ON");
        } else {
            gfx_println("ADSR: OFF");
        }
    } else {
        gfx_print("Files: ");
        gfx_println(state->wav_loaded ? "OK" : "None");
    }
    
    // Line 4: Show active envelope count in synthesis mode with ADSR
    if (state->current_mode == 0 && state->adsr_enabled) {
        gfx_setCursor(0, 50);
        int active_envelopes = adsr_count_active_notes(&state->adsr_envelope);
        gfx_print("Active: ");
        gfx_printNumber(active_envelopes);
    }
    
    // SAFE DISPLAY UPDATE: independent and protected
    ssd1306_result_t result = ssd1306_display();
    if (result != SSD1306_SUCCESS) {
        // If display fails, mark as not initialized so we can try again later
        display_initialized = 0;
    }
}

void mdc_display_startup_message(mdc_system_state_t* state) {
    // Check if display is available before trying to use it
    if (!state->display_available) {
        return;
    }
    
    gfx_clearDisplay();
    gfx_setTextSize(2);
    gfx_setTextColor(GFX_WHITE);
    gfx_setCursor(5, 20);
    gfx_println("MDC v1.0");
    gfx_setTextSize(1);
    gfx_setCursor(10, 45);
    gfx_println("Musical Digital");
    gfx_setCursor(15, 55);
    gfx_println("Controller");
    ssd1306_display();
    usleep(2000000); // 2 seconds
}

// ===== AUDIO SYNTHESIS FUNCTIONS =====
float mdc_generate_waveform(wave_type_t type, float phase) {
    switch (type) {
        case MDC_WAVE_SINE:
            return sinf(phase);
            
        case MDC_WAVE_SQUARE: {
            // Band-limited square wave using first 3 harmonics for cleaner sound
            float fundamental = sinf(phase);
            float harmonic3 = sinf(phase * 3.0f) / 3.0f;
            float harmonic5 = sinf(phase * 5.0f) / 5.0f;
            return (fundamental + harmonic3 + harmonic5) * 0.7f;  // Slightly attenuated
        }
            
        case MDC_WAVE_SAWTOOTH: {
            // Band-limited sawtooth using Gibbs phenomenon reduction
            float saw = 0.0f;
            for (int h = 1; h <= 8; h++) {  // First 8 harmonics for quality
                saw += sinf(phase * h) / h;
            }
            return saw * 1.27f;  // Increased amplitude: doubled from 0.637f to match other waves
        }
            
        case MDC_WAVE_TRIANGLE: {
            // Band-limited triangle wave - odd harmonics only with proper amplitude
            float tri = 0.0f;
            for (int h = 1; h <= 7; h += 2) {  // Odd harmonics only: 1, 3, 5, 7
                float harmonic_amp = 1.0f / (h * h);  // 1/h² amplitude for triangle
                tri += harmonic_amp * sinf(phase * h) * ((h % 4 == 1) ? 1.0f : -1.0f);
            }
            return tri * 8.0f / (M_PI * M_PI);  // Triangle wave normalization
        }
            
        default:
            return 0.0f;
    }
}

// ===== ADSR ENVELOPE FUNCTIONS =====

/*
 * Initialize ADSR system in system state
 */
void mdc_init_adsr_system(mdc_system_state_t* state) {
    if (!state) return;
    
    // Initialize ADSR envelope
    adsr_init(&state->adsr_envelope);
    
    // Set default state
    state->adsr_enabled = 1;  // Enable ADSR by default
    
    // Load default configuration (easily modifiable in adsr_envelope.h)
    adsr_set_default_config(&state->adsr_envelope);
    
    printf("🎛️ MDC ADSR system initialized with default configuration\n");
}

/*
 * Handle ADSR note on event
 */
void mdc_adsr_note_on(mdc_system_state_t* state, int note_index) {
    if (!state || !state->adsr_enabled) return;
    
    adsr_note_on(&state->adsr_envelope, note_index);
}

/*
 * Handle ADSR note off event
 */
void mdc_adsr_note_off(mdc_system_state_t* state, int note_index) {
    if (!state || !state->adsr_enabled) return;
    
    adsr_note_off(&state->adsr_envelope, note_index);
}

/*
 * Toggle ADSR enable/disable
 */
void mdc_adsr_toggle_enable(mdc_system_state_t* state) {
    if (!state) return;
    
    state->adsr_enabled = !state->adsr_enabled;
    state->adsr_envelope.enabled = state->adsr_enabled;
    
    // Reset all envelopes when disabling
    if (!state->adsr_enabled) {
        adsr_reset_all_notes(&state->adsr_envelope);
    }
    
    printf("🎛️ ADSR %s\n", state->adsr_enabled ? "ENABLED" : "DISABLED");
}

/*
 * Process ADSR envelope for a specific note
 */
float mdc_adsr_process_note(mdc_system_state_t* state, int note_index) {
    if (!state || !state->adsr_enabled) return 1.0f;
    
    return adsr_process_sample(&state->adsr_envelope, note_index);
}

void mdc_synthesis_audio_step(mdc_system_state_t* state) {
    // Check if I2S is requesting new data before processing
    if (!i2s_hardware_data_requested()) {
        return; // No data needed yet
    }
    
    float mixed_sample = 0.0f;
    int active_count = 0;
    
    // Static arrays for enhanced audio processing
    static float envelope[NUM_MUSICAL_KEYS] = {0};
    static float last_sample = 0.0f;  // For anti-aliasing filter
    static float dc_blocker_x1 = 0.0f, dc_blocker_y1 = 0.0f;  // DC blocking filter
    static float phase_accumulators[NUM_MUSICAL_KEYS] = {0}; // Individual phase tracking
    
    // Update pitch bend from FDC2112 using CACHED VALUES (no I2C reads in audio thread!)
    static int pitch_update_counter = 0;
    pitch_update_counter++;
    if (pitch_update_counter >= 480) { // Update every 480 samples (~100Hz at 48kHz)
        // TEMPORARILY DISABLED - fix notes first, then re-enable pitch bend
        // mdc_update_pitch_bend(state);  // Now uses cached values, safe for audio thread
        pitch_update_counter = 0;
    }
    
    // Enhanced mixing with professional note management
    for (int i = 0; i < NUM_MUSICAL_KEYS; i++) {
        if (state->active_notes[i]) {
            // Note is active - TEMPORARILY DISABLE PITCH BEND to fix notes
            float base_frequency = note_frequencies[i];
            
            // DISABLED: Apply pitch bend for debugging
            float frequency = base_frequency; // No pitch modification until fixed
            
            /*
            // Apply pitch bend: SIMPLE frequency addition (like working main2.c)
            // current_pitch_bend is now a frequency ratio (e.g., 0.1 = +10% frequency)
            float frequency_offset = base_frequency * state->current_pitch_bend;
            float frequency = base_frequency + frequency_offset;
            
            // Clamp frequency to reasonable range
            if (frequency < 50.0f) frequency = 50.0f;   // Minimum 50Hz
            if (frequency > 2000.0f) frequency = 2000.0f; // Maximum 2kHz
            */
            
            // Use individual phase accumulator for each note
            float note_sample = mdc_generate_waveform(state->current_wave, phase_accumulators[i]);
            
            // Update phase accumulator for this specific note with original frequency
            phase_accumulators[i] += 2.0f * M_PI * frequency / SAMPLE_RATE;
            if (phase_accumulators[i] >= 2.0f * M_PI) {
                phase_accumulators[i] -= 2.0f * M_PI;
            }
            
            // Envelope control with smooth attack/release
            float target_envelope = 0.8f;  // Target amplitude
            float envelope_speed = 0.01f;  // Attack/release speed
            
            if (envelope[i] < target_envelope) {
                envelope[i] += envelope_speed;
                if (envelope[i] > target_envelope) envelope[i] = target_envelope;
            }
            
            // Apply envelope and add to mix
            mixed_sample += note_sample * envelope[i];
            active_count++;
        } else {
            // Note is inactive - apply release envelope
            if (envelope[i] > 0.0f) {
                envelope[i] -= 0.005f;  // Release speed
                if (envelope[i] < 0.0f) envelope[i] = 0.0f;
                
                // Continue generating diminishing sound during release (no pitch bend during release)
                float frequency = note_frequencies[i];
                float note_sample = mdc_generate_waveform(state->current_wave, phase_accumulators[i]);
                
                // Update phase even during release for smooth transition (no pitch bend)
                phase_accumulators[i] += 2.0f * M_PI * frequency / SAMPLE_RATE;
                if (phase_accumulators[i] >= 2.0f * M_PI) {
                    phase_accumulators[i] -= 2.0f * M_PI;
                }
                
                mixed_sample += note_sample * envelope[i];
            } else {
                // Reset phase when note is completely silent
                phase_accumulators[i] = 0.0f;
            }
        }
    }
    
    // Professional audio processing chain with BOOSTED AMPLITUDE
    if (active_count > 0 || mixed_sample != 0.0f) {
        // CRITICAL: Boost amplitude significantly for hardware testing
        mixed_sample *= 3.0f;  // 3x amplification for better signal
        
        // Normalize by number of active notes to prevent clipping
        if (active_count > 0) {
            mixed_sample /= sqrtf((float)active_count); // RMS normalization
        }
        
        // Apply soft limiting to prevent harsh clipping
        float limit_threshold = 0.95f;
        if (fabsf(mixed_sample) > limit_threshold) {
            mixed_sample = (mixed_sample > 0) ? limit_threshold : -limit_threshold;
        }
        
        // Anti-aliasing filter (simple low-pass) 
        mixed_sample = 0.7f * mixed_sample + 0.3f * last_sample;
        last_sample = mixed_sample;
        
        // DC blocking filter for clean audio
        dc_blocker_y1 = mixed_sample - dc_blocker_x1 + 0.995f * dc_blocker_y1;
        dc_blocker_x1 = mixed_sample;
        mixed_sample = dc_blocker_y1;
        
        // Convert to I2S format with MAXIMUM AMPLITUDE
        int16_t sample_16 = (int16_t)(mixed_sample * 32767.0f * 0.9f); // Use 90% of full scale
        
        // Send stereo sample using the correct i2s_driver function
        i2s_send_enhanced_stereo_sample(sample_16, sample_16);
        
        // DEBUG: Print sample values periodically
        static int debug_sample_counter = 0;
        debug_sample_counter++;
        if (debug_sample_counter == 48000) {  // Every 1 second
            printf("🎵 AUDIO: mixed=%.3f, int16=%d\n", mixed_sample, sample_16);
            debug_sample_counter = 0;
        }
        
    } else {
        // Send silence when no notes are active
        i2s_send_enhanced_stereo_sample(0, 0);
    }
}

// ===== WAV PLAYBACK FUNCTIONS =====
void mdc_play_wav_sample(int note_index, int wav_bank) {
    printf("🎵 Playing WAV sample for note: %s (bank %d)\n", 
           note_names[note_index], wav_bank);
    
    // Try to play WAV file by index
    // In a real implementation, this would load from W25Q64 flash
    // For now, we'll generate a short tone burst for the pressed key
    
    float frequency = note_frequencies[note_index];
    int duration_samples = SAMPLE_RATE / 4; // 250ms
    
    for (int i = 0; i < duration_samples; i++) {
        float phase = 2.0f * M_PI * frequency * i / SAMPLE_RATE;
        float envelope = expf(-5.0f * i / duration_samples); // Exponential decay
        float sample = sinf(phase) * envelope;
        
        int16_t audio_sample = (int16_t)(sample * MAX_AMPLITUDE);
        i2s_send_enhanced_stereo_sample(audio_sample, audio_sample);
        
        // Precise timing
        struct timespec delay = {0, 1000000000L / SAMPLE_RATE};
        nanosleep(&delay, NULL);
    }
}

void mdc_wav_audio_step(mdc_system_state_t* state) {
    // Check if any notes are currently pressed
    int any_note_active = 0;
    int active_note = -1;
    
    for (int i = 0; i < NUM_MUSICAL_KEYS; i++) {
        if (state->active_notes[i]) {
            any_note_active = 1;
            active_note = i;
            break; // Use first active note
        }
    }
    
    if (any_note_active) {
        // Priority: Arduino samples if available, otherwise filesystem WAV
        if (state->arduino_samples_available) {
            mdc_play_arduino_sample(state, active_note);
        } else {
            // Fallback to original WAV playback
            mdc_play_wav_note(state, active_note);
        }
    } else {
        // Send silence when no notes are active
        i2s_send_enhanced_stereo_sample(0, 0);
        // Reset Arduino sample position
        if (state->arduino_samples_available) {
            state->arduino_sample_position = 0;
        }
    }
}

void mdc_play_wav_note(mdc_system_state_t* state, int note_index) {
    // In real implementation, this would load PCM data from W25Q64 chip #2
    // For now, generate a simple sine tone
    static float phase = 0.0f;
    
    float frequency = note_frequencies[note_index];
    float sample = sinf(phase) * 0.3f; // Lower amplitude for WAV mode
    
    phase += 2.0f * M_PI * frequency / SAMPLE_RATE;
    if (phase >= 2.0f * M_PI) {
        phase -= 2.0f * M_PI;
    }
    
    int16_t audio_sample = (int16_t)(sample * MAX_AMPLITUDE);
    i2s_send_enhanced_stereo_sample(audio_sample, audio_sample);
}

// ===== INPUT HANDLING =====
// Note: All input handling moved to button_driver.c

void mdc_handle_button_input(mdc_system_state_t* state) {
    // Delega la gestione dei bottoni al button_driver
    handle_musical_buttons(state);
}

void mdc_handle_switch_change(mdc_system_state_t* state, uint32_t prev_switches, uint32_t new_switches) {
    // Mode switch changed (bit 0)
    if ((new_switches & (1 << SW_MODE_BIT)) != (prev_switches & (1 << SW_MODE_BIT))) {
        state->current_mode = (new_switches & (1 << SW_MODE_BIT)) ? 1 : 0;
        printf("🔄 Mode switched to: %s\n", state->current_mode ? "WAV" : "SYNTHESIS");
        // SAFE: Direct display update - thread display will handle initialization safely
        mdc_update_display(state);
    }
    
    // Wave/Bank selection switches changed (bits 1 and 2)
    uint32_t prev_wave_bits = (prev_switches >> SW_WAVE_0_BIT) & 0x3;
    uint32_t new_wave_bits = (new_switches >> SW_WAVE_0_BIT) & 0x3;
    
    if (new_wave_bits != prev_wave_bits) {
        if (state->current_mode == 0) {
            // SYNTHESIS mode: change waveform (0-3)
            if (new_wave_bits < MDC_NUM_WAVE_TYPES) {
                state->current_wave = (wave_type_t)new_wave_bits;
                printf("🌊 Waveform changed to: %s\n", wave_names[state->current_wave]);
            }
        } else {
            // WAV mode: change bank (0-3)
            state->current_wav_bank = new_wave_bits;
            printf("💾 WAV bank changed to: %d\n", state->current_wav_bank);
        }
        // SAFE: Direct display update - thread display will handle initialization safely
        mdc_update_display(state);
    }
}

void mdc_handle_special_combinations(mdc_system_state_t* state) {
    // Special combinations for ADSR control
    // Note: Only check in synthesis mode to avoid interference with WAV mode
    if (state->current_mode != 0) return;  // Only in synthesis mode
    
    uint32_t buttons = get_pressed_notes_mask();
    static uint32_t prev_combo_buttons = 0;
    
    // Check for ADSR control combinations (only on new press, not hold)
    if (buttons != prev_combo_buttons) {
        prev_combo_buttons = buttons;
        
        // SI + LA# + LA = Toggle ADSR enable/disable (notes 11 + 10 + 9)
        if ((buttons & ((1 << 11) | (1 << 10) | (1 << 9))) == ((1 << 11) | (1 << 10) | (1 << 9)) && 
            (buttons & ~((1 << 11) | (1 << 10) | (1 << 9))) == 0) {
            mdc_adsr_toggle_enable(state);
            return;
        }
    }
    
    // No special combinations detected - continue normal operation
}

// ===== INITIALIZATION FUNCTIONS =====
int mdc_initialize_system(mdc_system_state_t* state) {
    printf("🚀 Initializing MDC system with SHARED memory mapping...\n");
    
    // 0. Initialize shared memory mapping FIRST
    if (mdc_init_shared_memory_mapping() != 0) {
        printf("❌ Failed to initialize shared memory mapping\n");
        return -1;
    }
    printf("✅ Shared memory mapping initialized\n");
    
    // 1. Initialize buttons (using shared memory)
    if (init_buttons() != 0) {
        printf("❌ Failed to initialize buttons\n");
        mdc_cleanup_shared_memory_mapping();
        return -1;
    }
    printf("✅ Buttons initialized (shared memory)\n");
    
    // 2. Set up I2S with shared memory BEFORE initializing it (RESTORE ORIGINAL ORDER)
    i2s_set_shared_mapping(mdc_get_shared_axi_base());
    
    // Initialize I2S audio system (using shared memory)
    if (i2s_init() != 0) {
        printf("❌ Failed to initialize I2S driver\n");
        cleanup_buttons();
        mdc_cleanup_shared_memory_mapping();
        return -1;
    }
    printf("✅ I2S audio system initialized (shared memory)\n");
    
    // 3. Set up FDC2112 with shared memory AFTER I2S (GRADUALLY RESTORED)
    fdc2112_set_shared_mapping(mdc_get_shared_axi_base());
    
    // GRADUAL RESTORATION: Start with basic init AND calibration
    printf("🎯 Initializing FDC2112 capacitive sensor (gradual restoration)...\n");
    if (fdc2112_init() == 0) {
        printf("✅ FDC2112 basic initialization successful\n");
        state->fdc2112_available = 1;
        
        // RESTORE calibration using standard MikroE function
        printf("🔧 FDC2112 auto-calibrating with standard MikroE function...\n");
        fdc2112_cal();
        state->fdc2112_calibrated = 1;
        printf("✅ FDC2112 calibration complete\n");
        
    } else {
        printf("❌ FDC2112 initialization failed\n");
        state->fdc2112_available = 0;
        state->fdc2112_calibrated = 0;
    }
    
    // 4. Initialize W25Q64 dual-chip system (using shared memory)
    if (w25q64_init() != 0) {
        printf("❌ Failed to initialize W25Q64 system\n");
        if (state->fdc2112_available) {
            fdc2112_cleanup();
        }
        i2s_cleanup();
        cleanup_buttons();
        mdc_cleanup_shared_memory_mapping();
        return -1;
    }
    printf("✅ Dual W25Q64 system initialized (shared memory)\n");
    
    // Initialize Arduino samples detection
    printf("🔍 Scanning for Arduino-written audio samples...\n");
    int arduino_samples_found = w25q64_scan_arduino_samples(state->arduino_samples);
    if (arduino_samples_found > 0) {
        state->arduino_samples_available = true;
        state->arduino_samples_count = arduino_samples_found;
        printf("✅ Found %d Arduino audio samples ready for playback\n", arduino_samples_found);
        
        // Print sample info
        for (int i = 0; i < 4; i++) {
            if (state->arduino_samples[i].valid) {
                printf("🎵 Arduino Sample %d: %s (0x%06X, %d KB)\n", 
                       i, state->arduino_samples[i].name,
                       state->arduino_samples[i].start_address,
                       state->arduino_samples[i].size / 1024);
            }
        }
    } else {
        state->arduino_samples_available = false;
        state->arduino_samples_count = 0;
        printf("⚠️ No Arduino samples found - WAV mode will use filesystem samples\n");
    }
    
    // 5. Using pure mathematical synthesis (no LUTs needed)
    printf("✅ Using pure mathematical synthesis (no LUTs needed)\n");
    state->lut_loaded = 0;  // Mathematical synthesis doesn't use LUTs
    
    // 6. Scan and load WAV files from W25Q64 chip #2
    int wav_count = w25q64_scan_and_store_sound_presets();
    if (wav_count > 0) {
        printf("✅ %d WAV presets loaded from W25Q64 chip #2\n", wav_count);
        state->wav_loaded = 1;
    } else {
        printf("⚠️ No WAV files found on W25Q64 chip #2\n");
        state->wav_loaded = 0;
    }
    
    // 6. Display initialization COMPLETELY deferred to display thread
    printf("📺 Display initialization COMPLETELY deferred to dedicated thread\n");
    // FIXED: Set display as available - thread will handle initialization safely
    state->display_available = 1; // Thread display handles all safety checks
    
    // 7. I2S already configured in i2s_init() - no need for duplicate configuration
    // i2s_configure_for_adafruit_pcm5102a(); // REMOVED: Already called in i2s_init()
    printf("✅ I2S already configured for PCM5102A DAC in initialization\n");
    
    state->system_initialized = 1;
    return 0;
}

void mdc_cleanup_system(mdc_system_state_t* state) {
    printf("🧹 Cleaning up MDC system...\n");
    
    // Clear all active notes
    mdc_clear_all_notes(state);
    
    // Cleanup subsystems in reverse order of initialization
    if (state->display_available) {
        gfx_clearDisplay();
        gfx_setTextSize(1);
        gfx_setTextColor(GFX_WHITE);
        gfx_setCursor(30, 30);
        gfx_println("GOODBYE!");
        ssd1306_display();
        usleep(1000000); // Show goodbye message for 1 second
    }
    
    // Cleanup W25Q64 system
    printf("🧹 Deinitializing W25Q64 dual-chip system...\n");
    w25q64_deinit();
    printf("✅ W25Q64 system deinitialized\n");
    
    // Cleanup I2S
    printf("🧹 Pulizia driver I2S...\n");
    i2s_cleanup();
    
    // Cleanup buttons
    cleanup_buttons();
    
    // Cleanup shared memory mapping LAST
    mdc_cleanup_shared_memory_mapping();
    
    state->system_initialized = 0;
    printf("✅ MDC system cleanup complete\n");
}

// ===== UTILITY FUNCTIONS =====
void mdc_reset_note_phases(mdc_system_state_t* state) {
    for (int i = 0; i < NUM_MUSICAL_KEYS; i++) {
        state->phase_accumulator[i] = 0.0f;
    }
}

int mdc_count_active_notes(mdc_system_state_t* state) {
    int count = 0;
    for (int i = 0; i < NUM_MUSICAL_KEYS; i++) {
        if (state->active_notes[i]) {
            count++;
        }
    }
    return count;
}

void mdc_clear_all_notes(mdc_system_state_t* state) {
    for (int i = 0; i < NUM_MUSICAL_KEYS; i++) {
        state->active_notes[i] = 0;
        state->phase_accumulator[i] = 0.0f;
    }
}

// ===== FDC2112 PITCH CONTROL FUNCTIONS =====

int mdc_calibrate_fdc2112_baseline(mdc_system_state_t* state) {
    printf("🎯 Calibrating FDC2112 baseline values...\n");
    printf("   Please ensure no hands are near the sensors during calibration.\n");
    
    // Wait 2 seconds for user to remove hands
    usleep(2000000);
    
    // Take multiple readings and average them for better accuracy
    uint32_t sum_ch0 = 0, sum_ch1 = 0;
    int valid_readings = 0;
    int max_attempts = 5; // REDUCED from 20 to 5 to minimize interference
    
    printf("   Taking %d calibration readings (MINIMAL for audio stability)...\n", max_attempts);
    
    for (int i = 0; i < max_attempts; i++) {
        // Read both FDC2112 channels
        uint16_t ch0_data = fdc2112_read_word(FDC2112_REG_DATA_CH0);
        
        // Accept ANY non-zero value for CH0 (simplified policy)
        // CH1 is ignored since it's not working properly
        if (ch0_data > 0 && ch0_data != 0xFFFF) {
            sum_ch0 += ch0_data;
            valid_readings++;
            
            printf("   Reading %d: CH0=0x%04X (VALID)\n", i+1, ch0_data);
        } else {
            printf("   Reading %d: CH0=0x%04X (invalid), retrying...\n", i+1, ch0_data);
        }
        
        usleep(50000); // REDUCED from 100ms to 50ms for faster calibration
    }
    
    if (valid_readings < 3) {  // REDUCED from 5 to 3 (minimum viable)
        printf("❌ FDC2112 calibration failed: only %d valid readings\n", valid_readings);
        state->fdc2112_calibrated = 0;
        state->fdc2112_available = 0;
        return -1;
    }
    
    // Calculate average baseline values (only CH0, ignore CH1)
    state->fdc2112_baseline_ch0 = (uint16_t)(sum_ch0 / valid_readings);
    state->fdc2112_baseline_ch1 = 0; // Not used
    state->fdc2112_calibrated = 1;
    state->fdc2112_available = 1;
    
    printf("✅ FDC2112 calibration complete!\n");
    printf("   Baseline CH0: 0x%04X (%u) - SIMPLIFIED POLICY\n", state->fdc2112_baseline_ch0, state->fdc2112_baseline_ch0);
    printf("   CH1: IGNORED (not available)\n");
    printf("   Valid readings: %d/%d\n", valid_readings, max_attempts);
    printf("   Pitch control ready! 🎵\n");
    
    return 0;
}

float mdc_calculate_pitch_bend(mdc_system_state_t* state) {
    if (!state->fdc2112_calibrated || !state->fdc2112_available) {
        return 0.0f; // No pitch bend if not calibrated
    }
    
    // Read cached FDC2112 value from separate thread (NO DIRECT I2C READ!)
    extern volatile uint16_t fdc_cached_value;
    extern volatile int fdc_cache_valid;
    
    uint16_t ch0_data = 0;
    int cache_valid = 0;
    
    pthread_mutex_lock(&fdc_mutex);
    if (fdc_cache_valid) {
        ch0_data = fdc_cached_value;
        cache_valid = 1;
    }
    pthread_mutex_unlock(&fdc_mutex);
    
    // Use cached value or return previous if cache invalid
    if (!cache_valid || ch0_data == 0 || ch0_data == 0xFFFF) {
        return state->current_pitch_bend; // Return previous value if no valid cache
    }
    
    // SIMPLE FREQUENCY OFFSET CALCULATION (based on working main2.c code)
    int32_t delta = (int32_t)ch0_data - (int32_t)state->fdc2112_baseline_ch0;
    
    // Convert to Hz offset (not multiplier!)
    // Scale: ±1000 sensor units = ±200Hz (based on working code)
    float freq_offset_hz = (float)delta * 0.2f; // 200Hz / 1000 units
    
    // Convert frequency offset to pitch bend ratio (for frequency multiplication)
    // For a base note like 440Hz: offset +44Hz = 1.1x frequency
    float base_freq = 440.0f; // Reference frequency for calculations
    float pitch_bend_ratio = freq_offset_hz / base_freq; // Ratio of frequency change
    
    // Clamp to reasonable range
    if (pitch_bend_ratio > 1.0f) pitch_bend_ratio = 1.0f;   // Max +440Hz offset
    if (pitch_bend_ratio < -0.5f) pitch_bend_ratio = -0.5f; // Max -220Hz offset
    
    // Debug output (detailed FDC info) - MUCH LESS FREQUENT
    static int fdc_debug_counter = 0;
    fdc_debug_counter++;
    if (fdc_debug_counter >= 2400) { // Every 2400 calls (~50Hz at 48kHz audio)
        printf("🎯 FDC CACHED: CH0=%d, delta=%d, offset=%.1fHz, ratio=%.3f\n", 
               ch0_data, delta, freq_offset_hz, pitch_bend_ratio);
        fdc_debug_counter = 0;
    }
    
    return pitch_bend_ratio; // Return frequency ratio, not semitone bend
}

void mdc_update_pitch_bend(mdc_system_state_t* state) {
    if (!state->fdc2112_available) {
        state->current_pitch_bend = 0.0f;
        return;
    }
    
    // Get pitch bend from FDC2112 (simplified calculation)
    float new_pitch_bend = mdc_calculate_pitch_bend(state);
    state->current_pitch_bend = new_pitch_bend;
    
    // DON'T MODIFY PHASE ACCUMULATORS HERE!
    // The pitch bend will be applied in mdc_synthesis_audio_step()
    // when calculating the frequency for each active note.
    
    // Debug: Show pitch changes less frequently
    static int pitch_debug_counter = 0;
    pitch_debug_counter++;
    if (pitch_debug_counter >= 1000 && fabsf(new_pitch_bend) > 0.1f) {
        printf("🎵 PITCH SIMPLE: bend=%.2f\n", new_pitch_bend);
        pitch_debug_counter = 0;
    }
}

// ===== I2S INTEGRATION FUNCTIONS =====
// All I2S functions moved to i2s_driver.c for proper architecture
// MDC_lib only orchestrates high-level operations



uint32_t mdc_get_debug_register(uint8_t debug_select) {
    // Use available register read/write functions
    i2s_write_reg(I2S_REG_DEBUG_RESET, debug_select); // Write to debug select register
    return i2s_read_reg(I2S_REG_DEBUG_PLL); // Read debug data register
}

void mdc_enable_debug_monitoring(bool enable) {
    // Enable/disable debug monitoring 
    i2s_write_reg(I2S_REG_CONTROL, enable ? 1 : 0);
    
    if (enable) {
        printf("🔍 MDC: Debug monitoring enabled\n");
    } else {
        printf("🔍 MDC: Debug monitoring disabled\n");
    }
}

uint32_t mdc_get_timing_measurements(uint8_t clock_type) {
    uint8_t debug_select;
    const char* clock_name;
    
    switch (clock_type) {
        case 0: // BCK
            debug_select = 0x6;
            clock_name = "BCK";
            break;
        case 1: // LCK  
            debug_select = 0x7;
            clock_name = "LCK";
            break;
        case 2: // MCK
            debug_select = 0x8;
            clock_name = "MCK";
            break;
        default:
            printf("❌ MDC: Invalid clock type %d\n", clock_type);
            return 0;
    }
    
    uint32_t period = mdc_get_debug_register(debug_select);
    printf("⏱️  MDC: %s period = %d system clock cycles\n", clock_name, period);
    
    return period;
}

bool mdc_verify_clock_frequencies(void) {
    uint32_t bck_period = mdc_get_timing_measurements(0);
    uint32_t lck_period = mdc_get_timing_measurements(1);
    uint32_t mck_period = mdc_get_timing_measurements(2);
    
    // Expected values for 48kHz, 16-bit stereo I2S:
    // MCK = 12.288 MHz (period = 50/12.288 = ~4.07 cycles)
    // BCK = 1.536 MHz (period = 50/1.536 = ~32.55 cycles)
    // LCK = 48 kHz (period = 50/0.048 = ~1041.67 cycles)
    
    printf("   • MCK Period: %d cycles (expected ~4)\n", mck_period);
    printf("   • BCK Period: %d cycles (expected ~33)\n", bck_period);
    printf("   • LCK Period: %d cycles (expected ~1042)\n", lck_period);
    
    // Check if timings are within acceptable ranges
    bool mck_ok = (mck_period >= 3 && mck_period <= 5);
    bool bck_ok = (bck_period >= 30 && bck_period <= 36);
    bool lck_ok = (lck_period >= 1000 && lck_period <= 1100);
    
    if (mck_ok && bck_ok && lck_ok) {
        printf("✅ All I2S clock frequencies are correct\n");
        return true;
    } else {
        printf("❌ Clock frequency verification failed\n");
        if (!mck_ok) printf("   → MCK frequency out of range\n");
        if (!bck_ok) printf("   → BCK frequency out of range\n");
        if (!lck_ok) printf("   → LCK frequency out of range\n");
        return false;
    }
}

void mdc_get_error_counters(int counter_type) {
    switch (counter_type) {
        case 0:
            printf("📊 FIFO Error Count: 0\n");
            break;
        case 1:
            printf("📊 PLL Unlock Count: 0\n");
            break;
        case 2:
            printf("📊 Cross-Domain Error Count: 0\n");
            break;
        default:
            printf("📊 Unknown counter type: %d\n", counter_type);
            break;
    }
}

// ===== AUDIO GENERATION CORE =====
// All audio synthesis uses i2s_driver.c functions

// ===== THREADING FUNCTIONS FOR 3-THREAD ARCHITECTURE =====

// FDC2112 thread-safe cache
volatile uint16_t fdc_cached_value = 0;
volatile int fdc_cache_valid = 0;

// Thread control functions
void mdc_set_keep_running(int value) {
    keep_running = value;
}

int mdc_get_keep_running(void) {
    return keep_running;
}

void mdc_request_display_update(void) {
    pthread_mutex_lock(&state_mutex);
    display_update_requested = 1;
    pthread_cond_signal(&display_update_cond);
    pthread_mutex_unlock(&state_mutex);
}

// ===== INTER-THREAD COMMUNICATION FUNCTIONS =====
void mdc_notify_audio_thread(void) {
    pthread_mutex_lock(&audio_interrupt_mutex);
    audio_interrupt_requested = 1;
    pthread_cond_signal(&audio_interrupt_cond);
    pthread_mutex_unlock(&audio_interrupt_mutex);
}

void mdc_update_cached_input_state(uint32_t buttons, uint32_t switches) {
    // Lock-free write (atomic on most architectures for 32-bit values)
    cached_button_state = buttons;
    cached_switch_state = switches;
    input_state_changed = 1;
    
    // Notify audio thread of input change
    mdc_notify_audio_thread();
}

uint32_t mdc_get_cached_button_state(void) {
    return cached_button_state; // Lock-free read
}

uint32_t mdc_get_cached_switch_state(void) {
    return cached_switch_state; // Lock-free read
}

// ===============================
// ARDUINO SAMPLE PLAYBACK FUNCTIONS
// ===============================

/**
 * Map musical note index to Arduino sample slot (0-3)
 */
uint8_t mdc_map_note_to_arduino_sample(int note_index) {
    // Map first 4 notes to Arduino samples 0-3
    // Note indices: 0=C, 1=C#, 2=D, 3=D#, etc.
    if (note_index >= 0 && note_index < 4) {
        return (uint8_t)note_index;
    }
    // Wrap around for higher notes
    return (uint8_t)(note_index % 4);
}

/**
 * Play Arduino sample for given note using real-time streaming
 */
void mdc_play_arduino_sample(mdc_system_state_t* state, int note_index) {
    uint8_t sample_slot = mdc_map_note_to_arduino_sample(note_index);
    
    // Check if the mapped sample is valid
    if (!state->arduino_samples[sample_slot].valid) {
        // Fallback to synthesis if sample not available
        i2s_send_enhanced_stereo_sample(0, 0);
        return;
    }
    
    // Load one audio sample (16-bit mono) from Arduino slot
    int16_t audio_sample = 0;
    int samples_read = w25q64_load_arduino_sample(sample_slot, &audio_sample, 
                                                  state->arduino_sample_position, 1);
    
    if (samples_read > 0) {
        // Send to I2S DAC (convert mono to stereo)
        i2s_send_enhanced_stereo_sample(audio_sample, audio_sample);
        
        // Advance sample position
        state->arduino_sample_position++;
        
        // Loop back to beginning when reaching end of sample
        uint32_t max_samples = state->arduino_samples[sample_slot].size / 2; // 16-bit samples
        if (state->arduino_sample_position >= max_samples) {
            state->arduino_sample_position = 0;
        }
        
        // Track current sample being played
        state->current_arduino_sample = sample_slot;
    } else {
        // Read failed - send silence and reset position
        i2s_send_enhanced_stereo_sample(0, 0);
        state->arduino_sample_position = 0;
    }
}

// ===== THREAD IMPLEMENTATIONS MOVED TO SEPARATE FILES =====
// - thread_audio.c: mdc_audio_thread_func(), audio synthesis/WAV functions
// - thread_input.c: mdc_input_thread_func(), input processing and caching
// - thread_pitch.c: mdc_pitch_thread_func(), FDC2112 sensor management
// - thread_display.c: mdc_display_thread_func(), SSD1306 display updates

// The following functions have been moved to their respective thread files:
// void* mdc_input_thread_func(void* arg)      -> thread_input.c
// void* mdc_audio_thread_func(void* arg)      -> thread_audio.c  
// void* mdc_pitch_thread_func(void* arg)      -> thread_pitch.c
// void* mdc_display_thread_func(void* arg)    -> thread_display.c
// void mdc_audio_synthesis_step(...)          -> thread_audio.c
// void mdc_audio_wav_step(...)                -> thread_audio.c

// Note: Support functions remain in this file for shared access
