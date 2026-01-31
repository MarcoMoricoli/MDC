/*
 * ADSR Envelope Generator for MDC Audio Synthesis
 * Version: 2025.09.18
 * 
 * Implements Attack, Decay, Sustain, Release envelope control
 * for mathematical synthesis (not PCM playback)
 * 
 * Features:
 * - Per-note envelope states (polyphonic)
 * - Configurable ADSR parameters
 * - Sample-accurate envelope calculation
 * - Smooth transitions between phases
 */

#ifndef ADSR_ENVELOPE_H
#define ADSR_ENVELOPE_H

#include <stdint.h>
#include <stdbool.h>

// ADSR envelope phases
typedef enum {
    ADSR_PHASE_IDLE = 0,    // No note playing
    ADSR_PHASE_ATTACK,      // Attack phase (level rising)
    ADSR_PHASE_DECAY,       // Decay phase (level falling to sustain)
    ADSR_PHASE_SUSTAIN,     // Sustain phase (level constant)
    ADSR_PHASE_RELEASE      // Release phase (level falling to zero)
} adsr_phase_t;

// ADSR parameters structure
typedef struct {
    // Time parameters (in samples at 48kHz)
    uint32_t attack_samples;    // Attack time in samples
    uint32_t decay_samples;     // Decay time in samples
    float sustain_level;        // Sustain level (0.0 to 1.0)
    uint32_t release_samples;   // Release time in samples
    
    // Envelope curve parameters
    float attack_curve;         // Attack curve shape (1.0 = linear, >1.0 = exponential)
    float decay_curve;          // Decay curve shape
    float release_curve;        // Release curve shape
} adsr_params_t;

// Per-note envelope state
typedef struct {
    adsr_phase_t phase;         // Current envelope phase
    float current_level;        // Current envelope level (0.0 to 1.0)
    uint32_t phase_counter;     // Sample counter within current phase
    bool note_on;              // Note is currently pressed
    bool envelope_active;       // Envelope is generating audio
} adsr_state_t;

// ADSR envelope manager (for all 12 musical keys)
typedef struct {
    adsr_params_t params;                    // Global ADSR parameters
    adsr_state_t note_states[12];           // Per-note envelope states
    bool enabled;                           // ADSR system enabled/disabled
    float master_level;                     // Master envelope level multiplier
} adsr_envelope_t;

// ===== ADSR INITIALIZATION =====
void adsr_init(adsr_envelope_t* adsr);
void adsr_set_default_params(adsr_envelope_t* adsr);

// ===== ADSR PARAMETER CONTROL =====
void adsr_set_attack_time_ms(adsr_envelope_t* adsr, float attack_ms);
void adsr_set_decay_time_ms(adsr_envelope_t* adsr, float decay_ms);
void adsr_set_sustain_level(adsr_envelope_t* adsr, float sustain_level);
void adsr_set_release_time_ms(adsr_envelope_t* adsr, float release_ms);
void adsr_set_envelope_curves(adsr_envelope_t* adsr, float attack_curve, float decay_curve, float release_curve);

// ===== NOTE CONTROL =====
void adsr_note_on(adsr_envelope_t* adsr, int note_index);
void adsr_note_off(adsr_envelope_t* adsr, int note_index);
void adsr_all_notes_off(adsr_envelope_t* adsr);

// ===== ENVELOPE PROCESSING =====
float adsr_process_sample(adsr_envelope_t* adsr, int note_index);
void adsr_process_all_notes(adsr_envelope_t* adsr, float* envelope_levels);

// ===== UTILITY FUNCTIONS =====
bool adsr_is_note_active(adsr_envelope_t* adsr, int note_index);
int adsr_count_active_notes(adsr_envelope_t* adsr);
void adsr_reset_all_notes(adsr_envelope_t* adsr);

// ===== SINGLE ADSR CONFIGURATION =====
void adsr_set_default_config(adsr_envelope_t* adsr);  // Set easily modifiable ADSR parameters

// Easy configuration constants (modify these values as needed)
#define ADSR_DEFAULT_ATTACK_MS      10.0f      // Attack time in milliseconds
#define ADSR_DEFAULT_DECAY_MS       400.0f     // Decay time in milliseconds  
#define ADSR_DEFAULT_SUSTAIN_LEVEL  0.7f       // Sustain level (0.0 to 1.0)
#define ADSR_DEFAULT_RELEASE_MS     300.0f     // Release time in milliseconds
#define ADSR_DEFAULT_ATTACK_CURVE   2.0f       // Attack curve shape (1.0=linear, >1.0=exponential)
#define ADSR_DEFAULT_DECAY_CURVE    2.5f       // Decay curve shape
#define ADSR_DEFAULT_RELEASE_CURVE  2.0f       // Release curve shape

// ===== CONFIGURATION CONSTANTS =====
#define ADSR_SAMPLE_RATE        48000.0f    // 48kHz sample rate
#define ADSR_MIN_TIME_MS        1.0f        // Minimum envelope time (1ms)
#define ADSR_MAX_TIME_MS        10000.0f    // Maximum envelope time (10 seconds)
#define ADSR_MIN_LEVEL          0.0f        // Minimum envelope level
#define ADSR_MAX_LEVEL          1.0f        // Maximum envelope level
#define ADSR_EPSILON            0.001f      // Small value for envelope completion

#endif // ADSR_ENVELOPE_H