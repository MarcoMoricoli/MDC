/*
 * Musical Digital Controller (MDC) Library Header
 * DE10-Nano FPGA Musical Instrument Library
 * 
 * Contains all functions for the MDC system
 */

#ifndef MDC_LIB_H
#define MDC_LIB_H

#include <stdint.h>
#include <time.h>
#include <stdbool.h>
#include <pthread.h>

// Hardware addresses
#include "libs/hps_0.h"
#include "libs/button_driver.h"
#include "libs/adsr_envelope.h"  // Include ADSR envelope system
#include "libs/w25q64_driver.h"  // Include W25Q64 driver for arduino_sample_t

// ===== SHARED MEMORY MANAGEMENT =====
// Global shared memory mapping for all hardware components
int mdc_init_shared_memory_mapping(void);
void mdc_cleanup_shared_memory_mapping(void);
void* mdc_get_shared_axi_base(void);
int mdc_is_shared_memory_initialized(void);

// ===== SYSTEM CONFIGURATION =====
#define SAMPLE_RATE 48000  // Changed to 48kHz to match I2S hardware configuration
#define MAX_AMPLITUDE 32000
#define NUM_MUSICAL_KEYS 12

// ===== THREAD TIMING CONFIGURATION =====
#define AUDIO_SAMPLE_RATE       48000    // Audio sample rate (Hz)
#define AUDIO_THREAD_DELAY      10       // 10µs - hardware-driven timing with CPU prevention delay
#define PITCH_THREAD_DELAY      20000    // 20ms = 50Hz FDC2112 sampling
#define DISPLAY_TIMEOUT_MS      100      // 100ms display update timeout

// I2S Register offsets (synchronized with avalon-mm_i2s.v v2.0)
#define I2S_REG_VERSION     0x0
#define I2S_REG_CONFIG      0x4
#define I2S_REG_STATUS      0x8
#define I2S_REG_CONTROL     0xC
#define I2S_REG_AUDIO_DATA  0x10
#define I2S_REG_ERROR       0x14
#define I2S_REG_DEBUG_RESET 0x18    // FIXED: Debug reset counter
#define I2S_REG_DEBUG_PLL   0x1C    // FIXED: PLL unlock counter

// Enhanced I2S status bits for v2.0 hardware
#define I2S_STATUS_PLL_LOCKED        0x00000001  // Audio PLL locked
#define I2S_STATUS_I2S_ACTIVE        0x00000002  // I2S transmission active  
#define I2S_STATUS_DATA_REQUEST      0x00000004  // Data request flag
#define I2S_STATUS_AUDIO_CLK_VALID   0x00000008  // Audio clock domain valid
#define I2S_STATUS_CROSS_DOMAIN_OK   0x00000010  // Cross-domain sync OK

// Enhanced I2S error bits for v2.0 hardware
#define I2S_ERROR_UNDERRUN           0x00000001  // Data underrun error
#define I2S_ERROR_SAMPLE_RATE        0x00000002  // Sample rate error
#define I2S_ERROR_PLL_LOCK           0x00000004  // PLL lock error
#define I2S_ERROR_CROSS_DOMAIN       0x00000008  // Cross-domain sync error
#define I2S_ERROR_TIMING_VIOLATION   0x00000010  // Timing violation error

// Switch bit definitions for dipsw_pio
#define SW_MODE_BIT     0  // Switch modalità (0 = SYNTHESIS, 1 = WAV)
#define SW_WAVE_0_BIT   1  // Bit 0 selezione waveform
#define SW_WAVE_1_BIT   2  // Bit 1 selezione waveform

// ===== WAVEFORM TYPES =====
typedef enum {
    MDC_WAVE_SINE = 0,
    MDC_WAVE_SQUARE,
    MDC_WAVE_SAWTOOTH,
    MDC_WAVE_TRIANGLE,
    MDC_NUM_WAVE_TYPES
} wave_type_t;

// ===== SYSTEM STATE STRUCTURE =====
typedef struct {
    int current_mode;                    // 0 = SYNTHESIS, 1 = WAV
    wave_type_t current_wave;           // Current waveform type
    int current_wav_bank;               // Current WAV sample bank
    float phase_accumulator[NUM_MUSICAL_KEYS];  // Phase for each note
    int active_notes[NUM_MUSICAL_KEYS]; // Active note states
    
    // W25Q64 memory management
    int lut_loaded;                     // LUTs loaded from W25Q64 #1
    int wav_loaded;                     // WAV data loaded from W25Q64 #2
    
    // Arduino samples support
    arduino_sample_t arduino_samples[4]; // Arduino-written samples info
    bool arduino_samples_available;      // True if Arduino samples found
    int arduino_samples_count;           // Number of valid Arduino samples
    uint32_t arduino_sample_position;    // Current position in Arduino sample playback
    uint8_t current_arduino_sample;      // Currently playing Arduino sample index
    
    int system_initialized;             // System initialization flag
    uint32_t prev_buttons;              // Previous button state
    int display_available;              // Display availability flag
    
    // FDC2112 capacitive sensor
    int fdc2112_available;              // FDC2112 sensor availability
    int fdc2112_calibrated;             // FDC2112 sensor calibrated flag
    uint16_t fdc2112_baseline_ch0;      // FDC2112 CH0 baseline value
    uint16_t fdc2112_baseline_ch1;      // FDC2112 CH1 baseline value
    float current_pitch_bend;           // Current pitch bend value
    float pitch_bend_sensitivity;       // Pitch bend sensitivity
    
    // Sample counter for WAV mode
    uint32_t sample_counter;            // Sample counter for timing
    
    // ADSR Envelope System
    adsr_envelope_t adsr_envelope;      // ADSR envelope generator
    int adsr_enabled;                   // ADSR system enabled flag
} mdc_system_state_t;

// ===== SYSTEM INITIALIZATION FUNCTIONS =====
int mdc_initialize_system(mdc_system_state_t* state);
void mdc_cleanup_system(mdc_system_state_t* state);

// ===== STATE MANAGEMENT =====
void mdc_init_state(mdc_system_state_t* state);
void mdc_sync_state_with_switches(mdc_system_state_t* state);
void mdc_print_system_status(mdc_system_state_t* state);

// ===== UTILITY FUNCTIONS =====
void mdc_reset_note_phases(mdc_system_state_t* state);
int mdc_count_active_notes(mdc_system_state_t* state);
void mdc_clear_all_notes(mdc_system_state_t* state);

// ===== THREAD CONTROL FUNCTIONS =====
void mdc_set_keep_running(int value);
int mdc_get_keep_running(void);

// ===== PITCH CONTROL FUNCTIONS =====
int mdc_calibrate_fdc2112_baseline(mdc_system_state_t* state);
float mdc_calculate_pitch_bend(mdc_system_state_t* state);
void mdc_update_pitch_bend(mdc_system_state_t* state);

// ===== EXTERNAL ARRAYS =====
extern const float note_frequencies[NUM_MUSICAL_KEYS];
extern const char* note_names[NUM_MUSICAL_KEYS];
extern const char* wave_names[MDC_NUM_WAVE_TYPES];

// ===== INPUT HANDLING =====
uint32_t mdc_read_switches(void);
void mdc_handle_button_input(mdc_system_state_t* state);
void mdc_handle_switch_change(mdc_system_state_t* state, uint32_t prev_switches, uint32_t new_switches);
void mdc_handle_special_combinations(mdc_system_state_t* state);

// ===== THREADING FUNCTIONS =====
// Audio thread functions (real-time synthesis and WAV playback)
void* mdc_audio_thread_func(void* arg);
void mdc_audio_synthesis_step(mdc_system_state_t* state);
void mdc_audio_wav_step(mdc_system_state_t* state);

// Input & Control thread functions (buttons, switches, debouncing)
void* mdc_input_thread_func(void* arg);
void mdc_notify_audio_thread(void);
void mdc_update_cached_input_state(uint32_t buttons, uint32_t switches);
uint32_t mdc_get_cached_button_state(void);
uint32_t mdc_get_cached_switch_state(void);

// Pitch control thread functions (FDC2112 sensor management)
void* mdc_pitch_thread_func(void* arg);
void mdc_update_pitch_modulation(mdc_system_state_t* state);

// Display thread functions (SSD1306 OLED management)
void* mdc_display_thread_func(void* arg);
void mdc_request_display_update(void);

// ===== THREAD CONTROL FUNCTIONS =====
void mdc_set_keep_running(int value);
int mdc_get_keep_running(void);

// ===== AUDIO GENERATION =====
void mdc_synthesis_audio_step(mdc_system_state_t* state);
void mdc_wav_audio_step(mdc_system_state_t* state);

// ===== DISPLAY FUNCTIONS =====
void mdc_update_display(mdc_system_state_t* state);
void mdc_display_startup_message(mdc_system_state_t* state);

// ===== AUDIO SYNTHESIS FUNCTIONS =====
float mdc_generate_waveform(wave_type_t type, float phase);

// ===== ADSR ENVELOPE FUNCTIONS =====
void mdc_init_adsr_system(mdc_system_state_t* state);
void mdc_adsr_note_on(mdc_system_state_t* state, int note_index);
void mdc_adsr_note_off(mdc_system_state_t* state, int note_index);
void mdc_adsr_toggle_enable(mdc_system_state_t* state);
float mdc_adsr_process_note(mdc_system_state_t* state, int note_index);

// ===== WAV PLAYBACK FUNCTIONS =====
void mdc_play_wav_note(mdc_system_state_t* state, int note_index);

// ===== ARDUINO SAMPLE PLAYBACK FUNCTIONS =====
void mdc_play_arduino_sample(mdc_system_state_t* state, int note_index);
uint8_t mdc_map_note_to_arduino_sample(int note_index);

// ===== I2S INTERFACE FUNCTIONS =====
int i2s_send_audio_sample_sync(int16_t left, int16_t right);
int i2s_is_data_request_ready(void);
int mdc_run_i2s_hardware_selftest(void);
void mdc_dump_i2s_registers(void);

#endif // MDC_LIB_H
