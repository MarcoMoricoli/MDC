/*
 * Simplified I2S Driver for PCM5102A DAC on DE10-Nano
 * Version: 2025.09.09 - Cleaned up - Only essential functions
 * 
 * FUNCTIONS INCLUDED (used in main):
 * - Core initialization and cleanup
 * - Register access (read/write)
 * - PCM5102A configuration
 * - Hardware diagnostics and testing
 * - LUT-based waveform generation
 * - Audio test functions
 * - Status reporting
 * 
 * REMOVED FUNCTIONS (unused):
 * - Legacy audio generation (replaced by LUT)
 * - Advanced PLL configuration
 * - Interrupt handling
 * - Cross-domain synchronization
 * - Error handling utilities
 * - Debug monitoring
 * - Predefined configurations
 */

#ifndef I2S_DRIVER_H
#define I2S_DRIVER_H

#include <stdint.h>

// I²S Register offsets (CORRETTI per hardware v2.1 - Word Addressing)
#define REG_VERSION             0x00    // Version register (read-only) - Word 0
#define REG_CONFIG              0x10    // Configuration register - Word 4  
#define REG_STATUS              0x20    // Status register (read-only) - Word 8
#define REG_CONTROL             0x30    // Control register - Word 12
#define REG_AUDIO_DATA          0x40    // Audio data register (write-only) - Word 16
#define REG_ERROR               0x50    // Error status register - Word 20
#define REG_DEBUG_RESET         0x60    // Debug reset counter (read-only) - Word 24
#define REG_DEBUG_PLL           0x70    // PLL unlock counter (read-only) - Word 28
#define REG_DATA_REQUEST        0x80    // Hardware data request status - Word 32

// Hardware version identification (updated)
#define I2S_HARDWARE_VERSION    0x20250812  // Expected hardware version

// ===== SAMPLE RATE CALCULATION =====
// Audio PLL: 12.288 MHz (fixed)
// BCK = Audio PLL ÷ CLOCK_RATIO = 12.288MHz ÷ 4 = 3.072 MHz
// Sample Rate = BCK ÷ 64 = 3.072MHz ÷ 64 = 48 kHz ✅
// Note: 64 = 32 bits per sample × 2 channels (L+R)

// I²S Configuration bits (updated for Audio PLL and dual-domain support)
#define I2S_CLOCK_RATIO         4         // CORRECTED: Clock divider for 48kHz (12.288MHz ÷ 4 ÷ 64 = 48kHz)
#define I2S_RESOLUTION_16       (16 << 8) // 16-bit resolution
#define I2S_MASTER_MODE         (1 << 16) // Master mode enable
#define I2S_CHANNEL_NORMAL      (0 << 17) // Normal L/R channels
#define I2S_ENABLE              (1 << 18) // I²S interface enable
#define I2S_DE_EMPH_OFF         (0 << 19) // De-emphasis off
#define I2S_FILTER_NORMAL       (0 << 20) // Normal filter
#define I2S_MUTE_OFF            (0 << 21) // Mute off
#define I2S_FORMAT_I2S          (0 << 22) // I²S format (not left-justified)
#define I2S_USE_AUDIO_PLL       (1 << 23) // Use Audio PLL (Enhanced!)

// I2S Configuration register bits (synchronized with avalon-mm_i2s.v v2.0)
#define I2S_CONFIG_CLK_RATIO_MASK    0x000000FF  // Bits [7:0] - Clock ratio
#define I2S_CONFIG_SAMPLE_RES_MASK   0x00003F00  // Bits [13:8] - Sample resolution  
#define I2S_CONFIG_SAMPLE_RATE_MASK  0x0000C000  // Bits [15:14] - Sample rate
#define I2S_CONFIG_MASTER_MODE       0x00010000  // Bit 16 - Master mode
#define I2S_CONFIG_CHANNEL_SWAP      0x00020000  // Bit 17 - L/R swap
#define I2S_CONFIG_ENABLE            0x00040000  // Bit 18 - I2S enable
#define I2S_CONFIG_DE_EMPHASIS       0x00080000  // Bit 19 - De-emphasis
#define I2S_CONFIG_FILTER_SEL        0x00100000  // Bit 20 - Filter select
#define I2S_CONFIG_MUTE              0x00200000  // Bit 21 - Mute
#define I2S_CONFIG_FORMAT_SEL        0x00400000  // Bit 22 - Format select
#define I2S_CONFIG_USE_AUDIO_PLL     0x00800000  // Bit 23 - Use Audio PLL

// Error register bits (Enhanced - synchronized with avalon-mm_i2s.v v2.0)
#define I2S_ERROR_UNDERRUN           0x00000001  // Bit 0 - Data underrun error
#define I2S_ERROR_SAMPLE_RATE        0x00000002  // Bit 1 - Sample rate error
#define I2S_ERROR_PLL_LOCK           0x00000004  // Bit 2 - PLL lock error
#define I2S_ERROR_CROSS_DOMAIN       0x00000008  // Bit 3 - Cross-domain synchronization error
#define I2S_ERROR_TIMING_VIOLATION   0x00000010  // Bit 4 - Timing violation error
#define I2S_ERROR_MASK               0x0000001F  // All error bits

// Status register bits (Enhanced - synchronized with avalon-mm_i2s.v v2.0)
#define I2S_STATUS_PLL_LOCKED        0x00000001  // Bit 0 - Audio PLL locked
#define I2S_STATUS_I2S_ACTIVE        0x00000002  // Bit 1 - I2S transmission active
#define I2S_STATUS_DATA_REQUEST      0x00000004  // Bit 2 - Data request flag
#define I2S_STATUS_AUDIO_CLK_VALID   0x00000008  // Bit 3 - Audio clock domain valid
#define I2S_STATUS_CROSS_DOMAIN_OK   0x00000010  // Bit 4 - Cross-domain synchronization OK

// Control register bits
#define I2S_CTRL_START               0x00000001  // Bit 0 - Start I2S transmission
#define I2S_CTRL_STOP                0x00000000  // Stop I2S transmission

// Sample rate selections
#define I2S_SAMPLE_RATE_44_1K        0x00000000  // 44.1 kHz
#define I2S_SAMPLE_RATE_48K          0x00004000  // 48 kHz  
#define I2S_SAMPLE_RATE_96K          0x00008000  // 96 kHz
#define I2S_SAMPLE_RATE_192K         0x0000C000  // 192 kHz

// Audio PLL configurations (Enhanced for 12.288 MHz operation)
#define AUDIO_PLL_FREQ_12_288_MHZ    12288000    // Primary audio PLL frequency
#define AUDIO_PLL_FREQ_11_289_MHZ    11289600    // Alternative for 44.1kHz family

// CRITICAL FIX: Updated BCK ratio calculations for corrected I2S hardware v2.1
// Hardware now uses proper 32-bit I2S compliance with enhanced PLL stabilization
// For 12.288MHz Audio PLL: BCK_divisor = 12.288MHz / BCK_frequency
#define AUDIO_PLL_BCK_RATIO_44_1K    9           // 12.288MHz / (44.1kHz × 64) ≈ 8.7 → 9
#define AUDIO_PLL_BCK_RATIO_48K      4           // 12.288MHz / (48kHz × 64) = 4 ✅ CORRECTED
#define AUDIO_PLL_BCK_RATIO_96K      2           // 12.288MHz / (96kHz × 64) = 2
#define AUDIO_PLL_BCK_RATIO_192K     1           // 12.288MHz / (192kHz × 64) = 1

// Enhanced configuration structure (kept for future use)
typedef struct {
    uint32_t sample_rate;        // Sample rate in Hz
    uint8_t bit_depth;          // Bit depth (16, 24, 32)
    uint8_t use_audio_pll;      // Use audio PLL (1) or system clock (0)
    uint8_t master_mode;        // Master (1) or slave (0) mode
    uint8_t channel_swap;       // Swap L/R channels
    uint8_t de_emphasis;        // De-emphasis enable
    uint8_t filter_select;      // Filter select
    uint8_t format_select;      // I2S (0) or Left-justified (1)
    uint8_t enable_interrupts;  // Enable data request interrupts
} i2s_audio_config_t;

// Core I2S function prototypes (ONLY USED FUNCTIONS)
int i2s_init(void);
void i2s_cleanup(void);
uint32_t i2s_read_reg(uint32_t offset);
void i2s_write_reg(uint32_t offset, uint32_t value);
void i2s_deinit(void);

// Hardware-synchronized audio output functions
int i2s_hardware_data_requested(void);
int i2s_wait_for_hardware_request(int keep_running_flag);
void i2s_send_enhanced_stereo_sample_hardware_sync(int16_t left_sample, int16_t right_sample);
void i2s_check_sample_rate_accuracy(void);
int i2s_check_initial_status(void);

// Shared memory management functions
void i2s_set_shared_mapping(void* shared_axi_base);

// PCM5102A configuration
void i2s_configure_for_adafruit_pcm5102a(void);

// Status and diagnostic functions
void i2s_print_status(void);

// Hardware test functions (ONLY USED FUNCTIONS)
int i2s_test_hardware_corrections(void);
void i2s_print_hardware_corrections_status(void);
int i2s_verify_pll_stabilization(void);
int i2s_test_clock_domain_crossing(void);
int i2s_verify_i2s_compliance(void);
int i2s_test_auto_recovery(void);

// ===== LUT-BASED WAVEFORM GENERATION (NEW: 2048x8 band-limited) =====
#define LUT_SIZE 2048                   // 2048 campioni per ciclo (alta qualità)
#define LUT_MASK (LUT_SIZE - 1)
#define NUM_NOTES 12                    // 12 note musicali (DO a SI)
#define NUM_OCTAVES 8                   // 8 ottave per band-limiting (55Hz-7040Hz)
#define PHASE_FRAC_BITS 16              // 16 bit frazionari per phase accumulator
#define PHASE_ONE (1u << PHASE_FRAC_BITS)

// Debug settings
#define DEBUG_REG_ACCESS 1

// Missing constants from hps_0.h
#ifndef HPS_I2S_BASE
#define HPS_I2S_BASE 0xFF207000
#endif

// Musical notes enumeration
typedef enum {
    NOTE_DO = 0,   // C
    NOTE_DOd,      // C#
    NOTE_RE,       // D
    NOTE_REd,      // D#
    NOTE_MI,       // E
    NOTE_FA,       // F
    NOTE_FAd,      // F#
    NOTE_SOL,      // G
    NOTE_SOLd,     // G#
    NOTE_LA,       // A
    NOTE_LAd,      // A#
    NOTE_SI        // B
} musical_note_t;

// Waveform types
typedef enum {
    WAVE_SINE = 0,
    WAVE_SQUARE,
    WAVE_TRIANGLE,
    WAVE_SAWTOOTH
} waveform_type_t;

// Center frequencies for octave-based band-limiting (A1 → A8)
extern float octave_center_frequencies[NUM_OCTAVES];

// Band-limited Look-Up Tables: [octave][sample] 
// Each waveform has 8 tables for different frequency ranges
extern float sine_lut[NUM_OCTAVES][LUT_SIZE];
extern float square_lut[NUM_OCTAVES][LUT_SIZE]; 
extern float triangle_lut[NUM_OCTAVES][LUT_SIZE];
extern float sawtooth_lut[NUM_OCTAVES][LUT_SIZE];

// Musical note frequencies (4th octave: C4-B4)
extern const float note_frequencies[NUM_NOTES];

// NEW: High-quality interpolation and octave selection
float lut_get_cubic(const float *lut, uint32_t phase);
int select_octave_for_frequency(float frequency);      // Fixed function name
int i2s_select_octave_for_frequency(float frequency);  // Public wrapper function
uint32_t calculate_phase_increment(double frequency, double sample_rate);

// LUT-based waveform generation (UPDATED FUNCTIONS)
int i2s_load_luts_from_w25q64_flash(void);             // NEW: Load from W25Q64 flash memory
void i2s_init_waveform_luts(void);                     // Initialize LUTs (loads from flash memory)
int16_t i2s_get_lut_sample(waveform_type_t waveform, musical_note_t note, uint32_t phase_index, float amplitude);
int16_t i2s_get_lut_sample_legacy(int lut_type, uint32_t phase_index, float amplitude); // Backward compatibility
void i2s_send_enhanced_stereo_sample(int16_t left_sample, int16_t right_sample);

// Musical note functions
float i2s_get_note_frequency(musical_note_t note);     // Get frequency for musical note
musical_note_t i2s_frequency_to_note(float frequency); // Convert frequency to closest note
uint32_t i2s_calculate_phase_increment(float frequency, float sample_rate); // Safe phase increment calculation

// Audio test functions (ONLY USED FUNCTIONS)
void i2s_play_enhanced_scale(void);
void i2s_play_enhanced_waveform_test(void);
void i2s_test_stereo_separation(void);
void i2s_boost_output_level(void);
void i2s_test_headphone_compatibility(void);

#endif // I2S_DRIVER_H
