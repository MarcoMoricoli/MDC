/*
 * MDC Audio Thread Implementation
 * Handles real-time audio synthesis and WAV playback
 * 48kHz hardware-synchronized audio generation
 */

#include "MDC_lib.h"
#include "libs/i2s_driver.h"
#include "libs/i2s_driver_math.h"
#include "libs/button_driver.h"
#include "libs/fdc2112_driver.h"
#include "libs/w25q64_driver.h"  // Added for PCM playback
#include "libs/wav_translator.h" // Added for PCM data handling
#include "libs/adsr_envelope.h"  // Added for ADSR envelope control
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <pthread.h>
#include <sched.h>
#include <time.h>
#include <unistd.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// External variables from MDC_lib.c
extern pthread_mutex_t fdc_mutex;
extern volatile uint16_t fdc_cached_value;
extern volatile int fdc_cache_valid;
extern const float note_frequencies[12];
extern volatile int keep_running;
extern volatile uint32_t cached_button_state;
extern volatile int input_state_changed;

// External functions from MDC_lib.c
extern uint32_t mdc_get_cached_button_state(void);
extern float mdc_generate_waveform(wave_type_t type, float phase);

// External I2S functions
extern int i2s_check_initial_status(void);
extern int i2s_wait_for_hardware_request(int keep_running_flag);
extern void i2s_send_enhanced_stereo_sample(int16_t left, int16_t right);
extern void i2s_check_sample_rate_accuracy(void);
extern void i2s_configure_for_adafruit_pcm5102a(void);

// === PCM PLAYBACK STATE ===
typedef struct {
    uint8_t *pcm_data;
    uint32_t pcm_size;
    float current_position_f;  // Float position for better sample rate conversion
    pcm_file_info_t file_info;
    int is_playing;
    int note_index;  // Which note/key triggered this playback
    int should_loop;  // Whether to loop the sample (for sustained sounds)
    float volume;     // Individual volume for this playback
    uint32_t last_trigger_time;  // Timestamp of last trigger (for debounce)
} pcm_playback_state_t;

static pcm_playback_state_t pcm_playback[NUM_MUSICAL_KEYS] = {0};  // One per key
static uint32_t last_button_state = 0;  // For edge detection

// ===== AUDIO THREAD FUNCTION =====
void* mdc_audio_thread_func(void* arg) {
    mdc_system_state_t* state = (mdc_system_state_t*)arg;
    
    // Set maximum real-time priority for audio thread
    struct sched_param param;
    param.sched_priority = 99;  // Maximum real-time priority
    if (pthread_setschedparam(pthread_self(), SCHED_FIFO, &param) == 0) {
        printf("🎵 Audio thread started (HARDWARE-SYNCHRONIZED 48kHz, REAL-TIME priority)\n");
    } else {
        printf("🎵 Audio thread started (HARDWARE-SYNCHRONIZED 48kHz, normal priority)\n");
    }
    
    // Timing mode: 0=hardware-sync, 1=timer-based fallback
    int timing_mode = 0;
    struct timespec next_sample;
    // CORRECTED: Precise 48kHz timing (no OS overhead compensation needed with SCHED_FIFO)
    const long SAMPLE_INTERVAL_NS = 1000000000L / 48000L;  // ~20.833µs for 48kHz
    
    printf("🔄 Audio thread now PURE AUDIO - no input processing!\n");
    
    // Initial I2S health check with timeout protection
    if (!i2s_check_initial_status()) {
        printf("⚠️ I2S hardware not ready - trying ONE reconfiguration attempt...\n");
        
        // Single reconfiguration attempt (NO LOOP!)
        i2s_configure_for_adafruit_pcm5102a();
        
        // Check only once more
        if (!i2s_check_initial_status()) {
            printf("⚠️ I2S failed after reconfiguration - FORCING TIMER mode\n");
        } else {
            printf("✅ I2S hardware ready after reconfiguration!\n");
        }
        
        // ALWAYS start in timer mode if initial check failed
        timing_mode = 1;
        clock_gettime(CLOCK_MONOTONIC, &next_sample);
    }
    
    while (keep_running) {
        if (timing_mode == 0) {
            // ===== HARDWARE-SYNCHRONIZED MODE (with fast timeout) =====
            int wait_result = i2s_wait_for_hardware_request(keep_running);
            
            if (wait_result == -1) {
                // Hardware timeout - switch to timer mode PERMANENTLY
                printf("🔄 PERMANENT switch to TIMER-BASED mode (hardware failed)\n");
                timing_mode = 1;
                clock_gettime(CLOCK_MONOTONIC, &next_sample);
                continue;
            } else if (wait_result == 0) {
                break; // Shutdown requested
            }
            
            // Generate exactly ONE sample when hardware requests it
        } else {
            // ===== TIMER-BASED MODE (guaranteed fallback) =====
            // Calculate next timestamp
            next_sample.tv_nsec += SAMPLE_INTERVAL_NS;
            if (next_sample.tv_nsec >= 1000000000L) {
                next_sample.tv_sec++;
                next_sample.tv_nsec -= 1000000000L;
            }
            
            // Wait until next sample time
            clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next_sample, NULL);
        }
        
        // ===== AUDIO GENERATION (both modes) =====
        if (state->current_mode == 0) {
            // SYNTHESIS Mode
            mdc_audio_synthesis_step(state);
        } else {
            // WAV Mode
            mdc_audio_wav_step(state);
        }
        
        // ===== OPTIONAL: Check for input changes (non-blocking) =====
        if (input_state_changed) {
            // Input state has been updated by input thread
            input_state_changed = 0; // Reset flag
            // Audio thread can now use cached_button_state and cached_switch_state
        }
        
        // ===== FREQUENT SHUTDOWN CHECK =====
        // Check every ~1000 samples for responsiveness to Ctrl+C
        static int shutdown_check_counter = 0;
        shutdown_check_counter++;
        if (shutdown_check_counter >= 1000) {
            shutdown_check_counter = 0;
            if (!keep_running) {
                printf("🔄 Audio thread received shutdown signal\n");
                break;
            }
        }
    }
    
    printf("🎵 Audio thread terminated\n");
    return NULL;
}

// ===== SEPARATED AUDIO FUNCTIONS =====
void mdc_audio_synthesis_step(mdc_system_state_t* state) {
    // HARDWARE-SYNCHRONIZED: Called only when hardware has requested data
    // No need to check i2s_hardware_data_requested() here - already verified by caller
    
    // Simplified synthesis for clean audio generation
    int16_t left_sample = 0, right_sample = 0;
    int32_t mix_accumulator = 0;
    uint32_t button_cache = mdc_get_cached_button_state(); // Use cached state from input thread
    
    static uint32_t phase_accumulators[NUM_MUSICAL_KEYS] = {0};
    static uint32_t phase_increments[NUM_MUSICAL_KEYS] = {0};
    static int increments_calculated = 0;
    static int debug_counter = 0;
    
    // DEBUG: Minimal logging to avoid audio jitter
    debug_counter++;
    static int last_button_cache = 0;
    static int sample_counter = 0;
    
    // Only log every 48000 samples (1 second) and only significant changes
    if (++sample_counter >= 48000) {
        if (button_cache != last_button_cache) {
            printf("🎹 Notes: ");
            for (int i = 0; i < NUM_MUSICAL_KEYS; i++) {
                if (button_cache & (1 << i)) printf("%d ", i);
            }
            printf("\n");
            last_button_cache = button_cache;
        }
        sample_counter = 0;
    }
    
    // Calculate phase increments once
    if (!increments_calculated) {
        for (int i = 0; i < NUM_MUSICAL_KEYS; i++) {
            float frequency = note_frequencies[i];
            // Use hardware sample rate (48kHz from PLL)
            phase_increments[i] = (uint32_t)((float)frequency * 4294967296.0f / 48000.0f);
        }
        increments_calculated = 1;
        printf("✅ Phase increments calculated for all notes\n");
    }
    
    // Generate audio for active notes (either pressed OR ADSR still active)
    for (int note = 0; note < NUM_MUSICAL_KEYS; note++) {
        bool note_pressed = (button_cache & (1 << note)) != 0;
        bool adsr_active = state->adsr_enabled && adsr_is_note_active(&state->adsr_envelope, note);
        
        // Generate audio if note is pressed OR if ADSR is still active (release phase)
        if (note_pressed || adsr_active) {
            // Apply pitch control if available (real-time musical bending)
            float modulation_factor = 1.0f;
            pthread_mutex_lock(&fdc_mutex);
            if (fdc_cache_valid && state->fdc2112_available) {
                // Use smoothed pitch value (centro 32768 = no pitch change)
                float delta_from_center = (float)fdc_cached_value - 32768.0f;
                
                // Map sensor delta to musical pitch range: ±2 semitoni
                // Con il tuo range (~500 counts), 250 counts = 1 semitono
                float semitones = delta_from_center / 250.0f;
                
                // Clamp to ±2 semitoni for musicality (like guitar bending)
                if (semitones > 2.0f) semitones = 2.0f;
                if (semitones < -2.0f) semitones = -2.0f;
                
                // Convert semitones to frequency ratio: f = f0 * 2^(semitones/12)
                modulation_factor = powf(2.0f, semitones / 12.0f);
                
                // Optional: Add small dead zone around center for stability
                if (fabsf(delta_from_center) < 10.0f) {
                    modulation_factor = 1.0f; // No pitch change for small movements
                }
            }
            pthread_mutex_unlock(&fdc_mutex);
            
            // Debug pitch control occasionally (every 24000 samples = ~0.5 secondi a 48kHz)
            static int pitch_debug_counter = 0;
            static float last_logged_factor = 1.0f;
            pitch_debug_counter++;
            if (pitch_debug_counter >= 24000 && fabsf(modulation_factor - last_logged_factor) > 0.01f) {
                if (modulation_factor != 1.0f) {
                    float cents = 1200.0f * log2f(modulation_factor); // Convert to cents (1 semitone = 100 cents)
                    printf("🎵 Pitch: %.1f cents (factor: %.3f)\n", cents, modulation_factor);
                }
                last_logged_factor = modulation_factor;
                pitch_debug_counter = 0;
            }
            
            // Generate waveform sample
            uint32_t modulated_increment = (uint32_t)((float)phase_increments[note] * modulation_factor);
            phase_accumulators[note] += modulated_increment;
            
            // Use mathematical synthesis
            float phase_float = (float)phase_accumulators[note] / 4294967296.0f * 2.0f * M_PI;
            float wave_sample = mdc_generate_waveform(state->current_wave, phase_float);
            
            // WAVEFORM-SPECIFIC CHARACTER BOOST
            switch (state->current_wave) {
                case MDC_WAVE_SINE:
                    wave_sample *= 1.2f;  // Warm boost for vintage character
                    break;
                case MDC_WAVE_SQUARE:
                    wave_sample *= 2.5f;  // Aggressive synth boost
                    break;
                case MDC_WAVE_TRIANGLE:
                    wave_sample *= 1.5f;  // Woodwind presence boost
                    break;
                case MDC_WAVE_SAWTOOTH:
                    wave_sample *= 3.0f;  // Lead sound aggressive boost
                    break;
                default:
                    wave_sample *= 1.0f;
            }
            
            // Apply ADSR envelope (only for synthesis mode, not PCM)
            float envelope_level = 1.0f;
            if (state->adsr_enabled) {
                envelope_level = adsr_process_sample(&state->adsr_envelope, note);
            }
            
            int16_t sample_16 = (int16_t)(wave_sample * envelope_level * 12000.0f); // Apply envelope to amplitude
            mix_accumulator += sample_16;
        }
    }
    
    // Apply soft limiting and send to I2S
    left_sample = right_sample = (mix_accumulator > 32767) ? 32767 : 
                                 (mix_accumulator < -32768) ? -32768 : mix_accumulator;
    
    // Send sample to I2S hardware (no debug spam)
    i2s_send_enhanced_stereo_sample(left_sample, right_sample);
    
    // Debug removed - audio runs clean without console spam
}

void mdc_audio_wav_step(mdc_system_state_t* state) {
    // HARDWARE-SYNCHRONIZED: Called only when hardware has requested data
    
    int16_t left_sample = 0, right_sample = 0;
    uint32_t button_cache = mdc_get_cached_button_state();
    
    // Get file count for current bank (1-4, convert from 0-3 switch state)
    int current_bank = state->current_wav_bank + 1;  // Convert 0-3 to 1-4
    int bank_file_count = w25q64_get_bank_file_count(current_bank);
    
    // Early exit if no PCM files available in current bank
    if (bank_file_count == 0) {
        static int last_empty_warning_bank = -1;
        if (last_empty_warning_bank != current_bank) {
            printf("⚠️ Bank %d is empty (no valid PCM files) - sending silence\n", current_bank);
            last_empty_warning_bank = current_bank;
        }
        i2s_send_enhanced_stereo_sample(0, 0);  // Send silence
        return;
    }
    
    // Check which keys are pressed and start PCM playback accordingly  
    for (int note = 0; note < NUM_MUSICAL_KEYS; note++) {
        int key_pressed = (button_cache & (1 << note)) != 0;
        int key_was_pressed = (last_button_state & (1 << note)) != 0;
        pcm_playback_state_t *playback = &pcm_playback[note];
        
        // Trigger only on rising edge (key press, not hold)
        if (key_pressed && !key_was_pressed && bank_file_count > 0) {
            // Smart mapping: cycle through available files in current bank
            int bank_file_index = note % bank_file_count;
            
            // If already playing, restart from beginning
            if (playback->is_playing) {
                printf("🔄 Restarting PCM: key %d\n", note);
                playback->current_position_f = 0.0f;  // Reset to beginning
            } else {
                // Get file info from current bank and load new sample
                pcm_file_info_t bank_file_info;
                if (w25q64_get_bank_file_info(current_bank, bank_file_index, &bank_file_info) == 0) {
                    // Load PCM using the full filename (with bank prefix)
                    if (w25q64_load_pcm_to_memory_by_name(bank_file_info.filename, &playback->pcm_data, 
                                             &playback->pcm_size, &playback->file_info) == 0) {
                    playback->current_position_f = 0.0f;
                    playback->is_playing = 1;
                    playback->note_index = note;
                    playback->volume = 0.8f;  // Good default volume
                    
                    // All WAV files should be one-shot (play once from start to finish)
                    playback->should_loop = 0;  // Never loop WAV files
                    
                    float duration = wav_get_duration(&playback->file_info);
                    printf("🎵 Started PCM: key %d → %s (%.2fs, %dHz, %dch, %dbit, one-shot)\n", 
                           note, playback->file_info.filename, duration,
                           playback->file_info.sample_rate, playback->file_info.channels,
                           playback->file_info.bits_per_sample);
                    }
                }
            }
        }
        // Note: We don't stop playback when key is released - files play to completion
    }
    
    // Update button state for next iteration
    last_button_state = button_cache;
    
    // Mix all active PCM playbacks with proper sample rate conversion
    int32_t mix_left = 0, mix_right = 0;
    int active_playbacks = 0;
    
    for (int note = 0; note < NUM_MUSICAL_KEYS; note++) {
        pcm_playback_state_t *playback = &pcm_playback[note];
        
        if (playback->is_playing && playback->pcm_data) {
            int16_t sample_left = 0, sample_right = 0;
            
            // Calculate exact sample position with floating point precision
            uint32_t max_samples = playback->pcm_size / (playback->file_info.channels * (playback->file_info.bits_per_sample / 8));
            uint32_t sample_index = (uint32_t)playback->current_position_f;
            
            if (sample_index < max_samples) {
                // Extract high-quality stereo sample
                if (wav_extract_stereo_sample(playback->pcm_data, playback->pcm_size, 
                                            playback->file_info.bits_per_sample, playback->file_info.channels,
                                            sample_index, &sample_left, &sample_right) == 0) {
                    
                    // Apply volume
                    sample_left = (int16_t)(sample_left * playback->volume);
                    sample_right = (int16_t)(sample_right * playback->volume);
                    
                    // Add to mix
                    mix_left += sample_left;
                    mix_right += sample_right;
                    active_playbacks++;
                }
                
                // Advance position with high-quality sample rate conversion
                float rate_ratio = (float)playback->file_info.sample_rate / 48000.0f;
                playback->current_position_f += rate_ratio;
                
            } else {
                // End of sample reached
                if (playback->should_loop) {
                    // Loop the sample
                    playback->current_position_f = 0.0f;
                    printf("🔄 Looping: %s\n", playback->file_info.filename);
                } else {
                    // One-shot sample finished
                    if (playback->pcm_data) {
                        free(playback->pcm_data);
                        playback->pcm_data = NULL;
                    }
                    playback->is_playing = 0;
                    playback->current_position_f = 0.0f;
                    
                    printf("✅ Finished: %s\n", playback->file_info.filename);
                }
            }
        }
    }
    
    // Professional mixing with soft limiting
    if (active_playbacks > 0) {
        // Prevent clipping with multiple sounds using soft compression
        float compression_ratio = 1.0f;
        if (active_playbacks > 1) {
            compression_ratio = 1.0f / sqrtf((float)active_playbacks);  // Gentle compression
        }
        
        mix_left = (int32_t)(mix_left * compression_ratio);
        mix_right = (int32_t)(mix_right * compression_ratio);
        
        // Hard limiting to prevent clipping
        left_sample = (mix_left > 32767) ? 32767 : (mix_left < -32768) ? -32768 : (int16_t)mix_left;
        right_sample = (mix_right > 32767) ? 32767 : (mix_right < -32768) ? -32768 : (int16_t)mix_right;
    }
    
    // Send to I2S hardware
    i2s_send_enhanced_stereo_sample(left_sample, right_sample);
}