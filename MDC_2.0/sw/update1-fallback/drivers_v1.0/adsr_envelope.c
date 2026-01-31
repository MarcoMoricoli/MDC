/*
 * ADSR Envelope Generator Implementation for MDC Audio Synthesis
 * Version: 2025.09.18
 * 
 * Implements Attack, Decay, Sustain, Release envelope control
 * with smooth exponential curves and polyphonic support
 */

#include "adsr_envelope.h"
#include <math.h>
#include <string.h>
#include <stdio.h>

// Internal utility functions
static float adsr_apply_curve(float progress, float curve_factor);
static float adsr_ms_to_samples(float time_ms);

// ===== INITIALIZATION FUNCTIONS =====

/*
 * Initialize ADSR envelope system
 */
void adsr_init(adsr_envelope_t* adsr) {
    if (!adsr) return;
    
    memset(adsr, 0, sizeof(adsr_envelope_t));
    
    // Set default parameters
    adsr_set_default_params(adsr);
    
    // Enable ADSR system
    adsr->enabled = true;
    adsr->master_level = 1.0f;
    
    printf("🎛️ ADSR envelope system initialized\n");
}

/*
 * Set default ADSR parameters (piano-like envelope)
 */
void adsr_set_default_params(adsr_envelope_t* adsr) {
    if (!adsr) return;
    
    // Default piano-like envelope
    adsr->params.attack_samples = (uint32_t)adsr_ms_to_samples(10.0f);     // 10ms attack
    adsr->params.decay_samples = (uint32_t)adsr_ms_to_samples(300.0f);     // 300ms decay
    adsr->params.sustain_level = 0.7f;                                     // 70% sustain level
    adsr->params.release_samples = (uint32_t)adsr_ms_to_samples(1000.0f);  // 1000ms release
    
    // Default exponential curves
    adsr->params.attack_curve = 2.0f;   // Exponential attack
    adsr->params.decay_curve = 3.0f;    // Exponential decay
    adsr->params.release_curve = 2.0f;  // Exponential release
    
    printf("🎹 ADSR default parameters set (piano-like)\n");
}

// ===== PARAMETER CONTROL FUNCTIONS =====

/*
 * Set attack time in milliseconds
 */
void adsr_set_attack_time_ms(adsr_envelope_t* adsr, float attack_ms) {
    if (!adsr) return;
    
    // Clamp to valid range
    if (attack_ms < ADSR_MIN_TIME_MS) attack_ms = ADSR_MIN_TIME_MS;
    if (attack_ms > ADSR_MAX_TIME_MS) attack_ms = ADSR_MAX_TIME_MS;
    
    adsr->params.attack_samples = (uint32_t)adsr_ms_to_samples(attack_ms);
    printf("🎛️ ADSR attack time set to %.1f ms (%u samples)\n", attack_ms, adsr->params.attack_samples);
}

/*
 * Set decay time in milliseconds
 */
void adsr_set_decay_time_ms(adsr_envelope_t* adsr, float decay_ms) {
    if (!adsr) return;
    
    // Clamp to valid range
    if (decay_ms < ADSR_MIN_TIME_MS) decay_ms = ADSR_MIN_TIME_MS;
    if (decay_ms > ADSR_MAX_TIME_MS) decay_ms = ADSR_MAX_TIME_MS;
    
    adsr->params.decay_samples = (uint32_t)adsr_ms_to_samples(decay_ms);
    printf("🎛️ ADSR decay time set to %.1f ms (%u samples)\n", decay_ms, adsr->params.decay_samples);
}

/*
 * Set sustain level (0.0 to 1.0)
 */
void adsr_set_sustain_level(adsr_envelope_t* adsr, float sustain_level) {
    if (!adsr) return;
    
    // Clamp to valid range
    if (sustain_level < ADSR_MIN_LEVEL) sustain_level = ADSR_MIN_LEVEL;
    if (sustain_level > ADSR_MAX_LEVEL) sustain_level = ADSR_MAX_LEVEL;
    
    adsr->params.sustain_level = sustain_level;
    printf("🎛️ ADSR sustain level set to %.2f\n", sustain_level);
}

/*
 * Set release time in milliseconds
 */
void adsr_set_release_time_ms(adsr_envelope_t* adsr, float release_ms) {
    if (!adsr) return;
    
    // Clamp to valid range
    if (release_ms < ADSR_MIN_TIME_MS) release_ms = ADSR_MIN_TIME_MS;
    if (release_ms > ADSR_MAX_TIME_MS) release_ms = ADSR_MAX_TIME_MS;
    
    adsr->params.release_samples = (uint32_t)adsr_ms_to_samples(release_ms);
    printf("🎛️ ADSR release time set to %.1f ms (%u samples)\n", release_ms, adsr->params.release_samples);
}

/*
 * Set envelope curve shapes
 */
void adsr_set_envelope_curves(adsr_envelope_t* adsr, float attack_curve, float decay_curve, float release_curve) {
    if (!adsr) return;
    
    // Clamp curve values (1.0 = linear, >1.0 = exponential)
    if (attack_curve < 0.1f) attack_curve = 0.1f;
    if (attack_curve > 10.0f) attack_curve = 10.0f;
    if (decay_curve < 0.1f) decay_curve = 0.1f;
    if (decay_curve > 10.0f) decay_curve = 10.0f;
    if (release_curve < 0.1f) release_curve = 0.1f;
    if (release_curve > 10.0f) release_curve = 10.0f;
    
    adsr->params.attack_curve = attack_curve;
    adsr->params.decay_curve = decay_curve;
    adsr->params.release_curve = release_curve;
    
    printf("🎛️ ADSR curves set: Attack=%.1f, Decay=%.1f, Release=%.1f\n", 
           attack_curve, decay_curve, release_curve);
}

// ===== NOTE CONTROL FUNCTIONS =====

/*
 * Trigger note on (start envelope)
 */
void adsr_note_on(adsr_envelope_t* adsr, int note_index) {
    if (!adsr || note_index < 0 || note_index >= 12) return;
    
    adsr_state_t* state = &adsr->note_states[note_index];
    
    // Mark note as pressed
    state->note_on = true;
    state->envelope_active = true;
    
    // Start attack phase
    state->phase = ADSR_PHASE_ATTACK;
    state->phase_counter = 0;
    
    // If attack time is very short, start from current level for smooth retriggering
    if (adsr->params.attack_samples == 0) {
        state->current_level = 1.0f;
        state->phase = ADSR_PHASE_DECAY;
    }
    
    // Debug (occasionally)
    static int debug_note_on_counter = 0;
    if (++debug_note_on_counter >= 48) { // Log every 48th note on to avoid spam
        printf("🎵 ADSR Note %d ON (phase=%d, level=%.3f)\n", 
               note_index, state->phase, state->current_level);
        debug_note_on_counter = 0;
    }
}

/*
 * Trigger note off (start release phase)
 */
void adsr_note_off(adsr_envelope_t* adsr, int note_index) {
    if (!adsr || note_index < 0 || note_index >= 12) return;
    
    adsr_state_t* state = &adsr->note_states[note_index];
    
    // Mark note as released
    state->note_on = false;
    
    // Enter release phase only if envelope is still active
    if (state->envelope_active && state->current_level > ADSR_EPSILON) {
        state->phase = ADSR_PHASE_RELEASE;
        state->phase_counter = 0;
    } else {
        // Envelope already finished, go to idle
        state->phase = ADSR_PHASE_IDLE;
        state->envelope_active = false;
        state->current_level = 0.0f;
    }
    
    // Debug (occasionally)
    static int debug_note_off_counter = 0;
    if (++debug_note_off_counter >= 48) { // Log every 48th note off to avoid spam
        printf("🎵 ADSR Note %d OFF (phase=%d, level=%.3f)\n", 
               note_index, state->phase, state->current_level);
        debug_note_off_counter = 0;
    }
}

/*
 * Turn off all notes (panic/all notes off)
 */
void adsr_all_notes_off(adsr_envelope_t* adsr) {
    if (!adsr) return;
    
    for (int i = 0; i < 12; i++) {
        adsr_note_off(adsr, i);
    }
    
    printf("🎛️ ADSR all notes off (panic)\n");
}

// ===== ENVELOPE PROCESSING FUNCTIONS =====

/*
 * Process one sample for a specific note
 * Returns envelope level (0.0 to 1.0)
 */
float adsr_process_sample(adsr_envelope_t* adsr, int note_index) {
    if (!adsr || !adsr->enabled || note_index < 0 || note_index >= 12) {
        return 1.0f; // Pass-through if ADSR disabled
    }
    
    adsr_state_t* state = &adsr->note_states[note_index];
    
    // If envelope is not active, return 0
    if (!state->envelope_active) {
        return 0.0f;
    }
    
    float progress, target_level, curve_factor;
    
    switch (state->phase) {
        case ADSR_PHASE_ATTACK:
            if (adsr->params.attack_samples == 0) {
                // Instant attack
                state->current_level = 1.0f;
                state->phase = ADSR_PHASE_DECAY;
                state->phase_counter = 0;
            } else {
                // Calculate attack progress
                progress = (float)state->phase_counter / (float)adsr->params.attack_samples;
                if (progress >= 1.0f) {
                    // Attack phase complete
                    state->current_level = 1.0f;
                    state->phase = ADSR_PHASE_DECAY;
                    state->phase_counter = 0;
                } else {
                    // Apply attack curve
                    curve_factor = adsr_apply_curve(progress, adsr->params.attack_curve);
                    state->current_level = curve_factor;
                }
            }
            state->phase_counter++;
            break;
            
        case ADSR_PHASE_DECAY:
            if (adsr->params.decay_samples == 0) {
                // Instant decay
                state->current_level = adsr->params.sustain_level;
                state->phase = ADSR_PHASE_SUSTAIN;
                state->phase_counter = 0;
            } else {
                // Calculate decay progress
                progress = (float)state->phase_counter / (float)adsr->params.decay_samples;
                if (progress >= 1.0f) {
                    // Decay phase complete
                    state->current_level = adsr->params.sustain_level;
                    state->phase = ADSR_PHASE_SUSTAIN;
                    state->phase_counter = 0;
                } else {
                    // Apply decay curve (from 1.0 to sustain_level)
                    curve_factor = adsr_apply_curve(progress, adsr->params.decay_curve);
                    state->current_level = 1.0f - curve_factor * (1.0f - adsr->params.sustain_level);
                }
            }
            state->phase_counter++;
            break;
            
        case ADSR_PHASE_SUSTAIN:
            // Hold sustain level while note is on
            state->current_level = adsr->params.sustain_level;
            // No phase counter increment in sustain
            break;
            
        case ADSR_PHASE_RELEASE:
            if (adsr->params.release_samples == 0) {
                // Instant release
                state->current_level = 0.0f;
                state->phase = ADSR_PHASE_IDLE;
                state->envelope_active = false;
            } else {
                // Calculate release progress
                progress = (float)state->phase_counter / (float)adsr->params.release_samples;
                if (progress >= 1.0f || state->current_level <= ADSR_EPSILON) {
                    // Release phase complete
                    state->current_level = 0.0f;
                    state->phase = ADSR_PHASE_IDLE;
                    state->envelope_active = false;
                } else {
                    // Apply release curve (from current level to 0.0)
                    curve_factor = adsr_apply_curve(progress, adsr->params.release_curve);
                    float release_start_level = adsr->params.sustain_level; // Assume release starts from sustain
                    state->current_level = release_start_level * (1.0f - curve_factor);
                }
            }
            state->phase_counter++;
            break;
            
        case ADSR_PHASE_IDLE:
        default:
            state->current_level = 0.0f;
            state->envelope_active = false;
            break;
    }
    
    // Apply master level multiplier
    return state->current_level * adsr->master_level;
}

/*
 * Process all notes and return envelope levels array
 */
void adsr_process_all_notes(adsr_envelope_t* adsr, float* envelope_levels) {
    if (!adsr || !envelope_levels) return;
    
    for (int i = 0; i < 12; i++) {
        envelope_levels[i] = adsr_process_sample(adsr, i);
    }
}

// ===== UTILITY FUNCTIONS =====

/*
 * Check if a note's envelope is active
 */
bool adsr_is_note_active(adsr_envelope_t* adsr, int note_index) {
    if (!adsr || note_index < 0 || note_index >= 12) return false;
    
    return adsr->note_states[note_index].envelope_active;
}

/*
 * Count number of active envelopes
 */
int adsr_count_active_notes(adsr_envelope_t* adsr) {
    if (!adsr) return 0;
    
    int count = 0;
    for (int i = 0; i < 12; i++) {
        if (adsr->note_states[i].envelope_active) {
            count++;
        }
    }
    return count;
}

/*
 * Reset all note envelopes to idle
 */
void adsr_reset_all_notes(adsr_envelope_t* adsr) {
    if (!adsr) return;
    
    for (int i = 0; i < 12; i++) {
        adsr_state_t* state = &adsr->note_states[i];
        state->phase = ADSR_PHASE_IDLE;
        state->current_level = 0.0f;
        state->phase_counter = 0;
        state->note_on = false;
        state->envelope_active = false;
    }
    
    printf("🎛️ ADSR all envelopes reset\n");
}

// ===== SINGLE ADSR CONFIGURATION =====

/*
 * Set default ADSR configuration - easily modifiable by programmer
 * Modify the #define constants in adsr_envelope.h to change parameters
 */
void adsr_set_default_config(adsr_envelope_t* adsr) {
    if (!adsr) return;
    
    // Set ADSR parameters using easily modifiable constants
    adsr_set_attack_time_ms(adsr, ADSR_DEFAULT_ATTACK_MS);
    adsr_set_decay_time_ms(adsr, ADSR_DEFAULT_DECAY_MS);
    adsr_set_sustain_level(adsr, ADSR_DEFAULT_SUSTAIN_LEVEL);
    adsr_set_release_time_ms(adsr, ADSR_DEFAULT_RELEASE_MS);
    adsr_set_envelope_curves(adsr, ADSR_DEFAULT_ATTACK_CURVE, ADSR_DEFAULT_DECAY_CURVE, ADSR_DEFAULT_RELEASE_CURVE);
    
    printf("�️ ADSR default configuration loaded (A:%.0fms, D:%.0fms, S:%.1f, R:%.0fms)\n", 
           ADSR_DEFAULT_ATTACK_MS, ADSR_DEFAULT_DECAY_MS, ADSR_DEFAULT_SUSTAIN_LEVEL, ADSR_DEFAULT_RELEASE_MS);
}

// ===== INTERNAL UTILITY FUNCTIONS =====

/*
 * Apply curve shaping to envelope progress
 * progress: 0.0 to 1.0 (linear progress)
 * curve_factor: curve shape (1.0 = linear, >1.0 = exponential)
 * Returns: shaped progress (0.0 to 1.0)
 */
static float adsr_apply_curve(float progress, float curve_factor) {
    if (curve_factor == 1.0f) {
        return progress; // Linear
    } else {
        // Exponential curve: y = progress^curve_factor
        return powf(progress, 1.0f / curve_factor);
    }
}

/*
 * Convert milliseconds to samples at current sample rate
 */
static float adsr_ms_to_samples(float time_ms) {
    return time_ms * ADSR_SAMPLE_RATE / 1000.0f;
}