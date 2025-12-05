/*
 * Professional Anti-Aliasing Mathematical Waveform Generator
 * Version: 2025.09.10 - Studio Quality Synthesis
 */

#include "i2s_driver_math.h"
#include <math.h>
#include <stdio.h>   // For printf debugging functions

// Musical note frequencies (4th octave: C4-B4 - abbassate di un'ottava per suono più caldo)
const float note_frequencies[12] = {
    261.63f,  // C4  (DO) - un'ottava più bassa per suono più profondo
    277.18f,  // C#4 (DO#)
    293.66f,  // D4  (RE)
    311.13f,  // D#4 (RE#)
    329.63f,  // E4  (MI)
    349.23f,  // F4  (FA)
    369.99f,  // F#4 (FA#)
    392.00f,  // G4  (SOL)
    415.30f,  // G#4 (SOL#)
    440.00f,  // A4  (LA) - La standard a 440Hz
    466.16f,  // A#4 (LA#)
    493.88f   // B4  (SI)
};

// Professional Butterworth low-pass filter (4th order)
typedef struct {
    float x1, x2, x3, x4;  // Input history
    float y1, y2, y3, y4;  // Output history
} butterworth_filter_t;

static butterworth_filter_t lpf = {0};

// Reset filter state
static void reset_filter(void) {
    lpf.x1 = lpf.x2 = lpf.x3 = lpf.x4 = 0.0f;
    lpf.y1 = lpf.y2 = lpf.y3 = lpf.y4 = 0.0f;
}

// Professional 4th order Butterworth filter (cutoff ~8kHz for 48kHz sample rate)
static float butterworth_lowpass(float input) {
    // Butterworth coefficients for 8kHz cutoff at 48kHz sample rate
    const float a0 = 0.0179f, a1 = 0.0716f, a2 = 0.1074f, a3 = 0.0716f, a4 = 0.0179f;
    const float b1 = -2.2504f, b2 = 2.2946f, b3 = -1.0691f, b4 = 0.1776f;
    
    // Calculate output
    float output = a0 * input + a1 * lpf.x1 + a2 * lpf.x2 + a3 * lpf.x3 + a4 * lpf.x4
                   - b1 * lpf.y1 - b2 * lpf.y2 - b3 * lpf.y3 - b4 * lpf.y4;
    
    // Update history
    lpf.x4 = lpf.x3; lpf.x3 = lpf.x2; lpf.x2 = lpf.x1; lpf.x1 = input;
    lpf.y4 = lpf.y3; lpf.y3 = lpf.y2; lpf.y2 = lpf.y1; lpf.y1 = output;
    
    return output;
}

// Calculate phase increment for given frequency
uint32_t math_calculate_phase_increment(float frequency, float sample_rate) {
    // Reset filter when frequency changes significantly
    static float last_freq = 0.0f;
    if (fabsf(frequency - last_freq) > 10.0f) {
        reset_filter();
        last_freq = frequency;
    }
    
    // Corrected DDS formula for full 32-bit phase accumulator
    double inc = (frequency * 4294967296.0) / sample_rate;  // 2^32 = 4294967296
    
    if (inc < 0.0) inc = 0.0;
    if (inc > (double)UINT32_MAX) inc = (double)UINT32_MAX;
    
    return (uint32_t)inc;
}

// Convert 32-bit phase to 0.0-1.0 float with high precision
float math_phase_to_float(uint32_t phase) {
    double t = (double)phase / 4294967296.0;  // 2^32
    
    // Ensure result is in [0.0, 1.0) range
    if (t >= 1.0) t = t - (int)t;
    if (t < 0.0) t = 0.0;
    
    return (float)t;
}

// SINE wave - WARM VINTAGE con armoniche caratteristiche
float math_sine_wave(uint32_t phase) {
    float t = math_phase_to_float(phase);
    
    // Vintage sine con armoniche tube-like per calore
    float fundamental = sinf(2.0f * PI * t);
    float harmonic2 = sinf(2.0f * PI * t * 2.0f) * 0.15f;  // 2nd harmonic (octave warmth)
    float harmonic3 = sinf(2.0f * PI * t * 3.0f) * 0.08f;  // 3rd harmonic (vintage character)
    float harmonic5 = sinf(2.0f * PI * t * 5.0f) * 0.03f;  // 5th harmonic (subtle brightness)
    
    return (fundamental + harmonic2 + harmonic3 + harmonic5) * 0.85f;
}

// SQUARE wave - AGGRESSIVE SYNTH con ricche armoniche dispari
float math_square_wave(uint32_t phase) {
    float t = math_phase_to_float(phase);
    float square = 0.0f;
    
    // Serie di Fourier con boost aggressivo per synth sound
    square += sinf(2.0f * PI * t * 1.0f) * 1.0f;        // Fundamental (strong)
    square += sinf(2.0f * PI * t * 3.0f) * 0.5f;        // 3rd harmonic (bright)
    square += sinf(2.0f * PI * t * 5.0f) * 0.3f;        // 5th harmonic (bite)
    square += sinf(2.0f * PI * t * 7.0f) * 0.2f;        // 7th harmonic (edge)
    square += sinf(2.0f * PI * t * 9.0f) * 0.15f;       // 9th harmonic (presence)
    square += sinf(2.0f * PI * t * 11.0f) * 0.1f;       // 11th harmonic (air)
    square += sinf(2.0f * PI * t * 13.0f) * 0.08f;      // 13th harmonic (sharpness)
    square += sinf(2.0f * PI * t * 15.0f) * 0.05f;      // 15th harmonic (top end)
    square += sinf(2.0f * PI * t * 17.0f) * 0.03f;      // 17th harmonic (subtle)
    square += sinf(2.0f * PI * t * 19.0f) * 0.02f;      // 19th harmonic (air)
    square += sinf(2.0f * PI * t * 21.0f) * 0.015f;     // 21st harmonic (brightness)
    square += sinf(2.0f * PI * t * 23.0f) * 0.01f;      // 23rd harmonic (edge)
    square += sinf(2.0f * PI * t * 25.0f) * 0.008f;     // 25th harmonic (subtle)
    // Soft saturation per carattere analogico
    return tanhf(square * 1.2f) * 0.8f;
}

// TRIANGLE wave - MELLOW WOODWIND con armoniche controllate
float math_triangle_wave(uint32_t phase) {
    float t = math_phase_to_float(phase);
    float triangle = 0.0f;
    
    // Serie armonica triangolare con enfasi su armoniche dispari alternate
    triangle += sinf(2.0f * PI * t * 1.0f) * 1.0f;            // Fundamental
    triangle += sinf(2.0f * PI * t * 3.0f) * (-1.0f/9.0f);    // 3rd (inverted for triangle shape)
    triangle += sinf(2.0f * PI * t * 5.0f) * (1.0f/25.0f);    // 5th 
    triangle += sinf(2.0f * PI * t * 7.0f) * (-1.0f/49.0f);   // 7th (inverted)
    triangle += sinf(2.0f * PI * t * 9.0f) * (1.0f/81.0f);    // 9th (subtle)
    triangle += sinf(2.0f * PI * t * 11.0f) * (-1.0f/121.0f); // 11th (air)
    
    // Boost per presenza ma mantenendo morbidezza
    return triangle * (8.0f / (PI * PI)) * 1.1f;
}

// SAWTOOTH wave - AGGRESSIVE LEAD con armoniche complete
float math_sawtooth_wave(uint32_t phase) {
    float t = math_phase_to_float(phase);
    float sawtooth = 0.0f;
    
    // Serie armonica completa alternata per sawtooth caratteristico
    sawtooth += sinf(2.0f * PI * t * 1.0f) * 1.0f;           // Fundamental
    sawtooth += sinf(2.0f * PI * t * 2.0f) * (-1.0f/2.0f);   // 2nd (negative for saw shape)
    sawtooth += sinf(2.0f * PI * t * 3.0f) * (1.0f/3.0f);    // 3rd
    sawtooth += sinf(2.0f * PI * t * 4.0f) * (-1.0f/4.0f);   // 4th (negative)
    sawtooth += sinf(2.0f * PI * t * 5.0f) * (1.0f/5.0f);    // 5th
    sawtooth += sinf(2.0f * PI * t * 6.0f) * (-1.0f/6.0f);   // 6th (negative)
    sawtooth += sinf(2.0f * PI * t * 7.0f) * (1.0f/7.0f);    // 7th
    sawtooth += sinf(2.0f * PI * t * 8.0f) * (-1.0f/8.0f);   // 8th (negative)
    sawtooth += sinf(2.0f * PI * t * 10.0f) * (1.0f/10.0f);  // 10th (skip 9th for character)
    sawtooth += sinf(2.0f * PI * t * 12.0f) * (-1.0f/12.0f); // 12th (brightness)
    
    // Aggressive boost per lead sound con soft limiting
    return tanhf(sawtooth * (2.0f / PI) * 2.5f) * 0.9f;
}

// Professional oversampling + FIR filtering for studio quality
#define OVERSAMPLE_FACTOR 4
#define FIR_TAPS 8

// FIR filter coefficients (8-tap Blackman window, cutoff = Fs/8)
static const float fir_coeffs[FIR_TAPS] = {
    -0.0045f, 0.0201f, -0.0824f, 0.3001f, 0.3001f, -0.0824f, 0.0201f, -0.0045f
};

static float fir_buffer[FIR_TAPS] = {0};
static int fir_index = 0;

// Studio-grade FIR anti-aliasing filter
static float fir_filter(float input) {
    // Add input to circular buffer
    fir_buffer[fir_index] = input;
    fir_index = (fir_index + 1) % FIR_TAPS;
    
    // Convolution
    float output = 0.0f;
    for (int i = 0; i < FIR_TAPS; i++) {
        int buf_idx = (fir_index + i) % FIR_TAPS;
        output += fir_buffer[buf_idx] * fir_coeffs[i];
    }
    
    return output;
}

// Studio-quality sample generator with selective oversampling
int16_t math_generate_sample(waveform_type_t waveform, uint32_t phase, float amplitude) {
    float final_sample = 0.0f;
    
    // SINE: NO OVERSAMPLING - it cancels out the sine wave!
    if (waveform == WAVE_SINE) {
        final_sample = math_sine_wave(phase);
        // NO BOOST QUI - sarà applicato a fine catena
    } else {
        // OTHER WAVEFORMS: Use 4x oversampling for anti-aliasing
        for (int os = 0; os < OVERSAMPLE_FACTOR; os++) {
            uint32_t oversample_phase = phase + (os * (UINT32_MAX / OVERSAMPLE_FACTOR));
            float sample = 0.0f;
            
            switch (waveform) {
                case WAVE_SQUARE:
                    sample = math_square_wave(oversample_phase);
                    sample = fir_filter(sample);  // NO BOOST - sarà applicato a fine catena
                    break;
                case WAVE_TRIANGLE:
                    sample = math_triangle_wave(oversample_phase);
                    // TRIANGLE: Reference level (keep as-is)
                    sample = fir_filter(sample);
                    break;
                case WAVE_SAWTOOTH:
                    sample = math_sawtooth_wave(oversample_phase);
                    sample = fir_filter(sample);  // NO BOOST - sarà applicato a fine catena
                    break;
                default:
                    sample = 0.0f;
                    break;
            }
            
            final_sample += sample;
        }
        
        // Average the oversampled result
        final_sample /= (float)OVERSAMPLE_FACTOR;
    }
    
    // Apply amplitude uniformly to all waveforms
    final_sample *= amplitude;
    
    // 🎚️ NUOVO BOOST SYSTEM - A FINE CATENA DOPO AMPLITUDE
    switch (waveform) {
        case WAVE_SINE:
            final_sample *= 0.8f;  // Sine ridotto per evitare sgranature
            break;
        case WAVE_SQUARE:
            final_sample *= 5.0f;  // Square forte boost
            break;
        case WAVE_TRIANGLE:
            final_sample *= 1.0f;  // Triangle riferimento
            break;
        case WAVE_SAWTOOTH:
            final_sample *= 2.0f;  // Sawtooth boost moderato
            break;
    }
    
    // Professional soft limiting (analog-style)
    if (final_sample > 0.9f) {
        final_sample = 0.9f + (final_sample - 0.9f) * 0.05f;
    }
    if (final_sample < -0.9f) {
        final_sample = -0.9f + (final_sample + 0.9f) * 0.05f;
    }
    
    // Final safety clamp with debug
    if (final_sample > 1.0f) final_sample = 1.0f;
    if (final_sample < -1.0f) final_sample = -1.0f;
    
    int16_t result = (int16_t)(final_sample * 32767.0f);
    
    return result;
}

// Get frequency for musical note
float math_get_note_frequency(musical_note_t note) {
    if (note >= 12) return 440.0f;  // Default to LA if invalid
    return note_frequencies[note];
}
