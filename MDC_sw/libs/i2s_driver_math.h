/*
 * Mathematical Waveform Generator for PCM5102A DAC
 * Version: 2025.09.10 - Pure mathematical synthesis (no LUTs)
 * 
 * Real-time mathematical generation of waveforms:
 * - Sine wave (pure trigonometric)
 * - Square wave (comparator-based)
 * - Triangle wave (linear ramps)
 * - Sawtooth wave (linear ramp)
 */

#ifndef I2S_DRIVER_MATH_H
#define I2S_DRIVER_MATH_H

#include <stdint.h>
#include <math.h>
#include "i2s_driver.h"  // Use existing types and definitions

// Mathematical synthesis parameters
#ifndef PI
#define PI 3.14159265358979323846
#endif

// Musical note frequencies (4th octave: C4-B4)
extern const float note_frequencies[12];

// Core mathematical synthesis functions
uint32_t math_calculate_phase_increment(float frequency, float sample_rate);
int16_t math_generate_sample(waveform_type_t waveform, uint32_t phase, float amplitude);
float math_get_note_frequency(musical_note_t note);

// Individual waveform generators
float math_sine_wave(uint32_t phase);
float math_square_wave(uint32_t phase);
float math_triangle_wave(uint32_t phase);
float math_sawtooth_wave(uint32_t phase);
float math_pulse_wave(uint32_t phase);  // New: Pulse wave with 25% duty cycle

// Utility functions
float math_phase_to_float(uint32_t phase);  // Convert phase to 0.0-1.0 range

#endif // I2S_DRIVER_MATH_H
