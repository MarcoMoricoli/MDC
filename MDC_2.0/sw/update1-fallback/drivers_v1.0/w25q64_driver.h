/*
 * W25Q64 SPI Flash Memory Driver for LUT and PCM Audio Storage
 * Manages two W25Q64 chips: one for LUT data, one for PCM audio files
 * Handles LUT storage from ./lut_data and PCM conversion from ./sound_preset
 */

#ifndef W25Q64_DRIVER_H
#define W25Q64_DRIVER_H

#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>  // for bool type
#include "wav_translator.h"  // Use dedicated WAV translation library
// #include "i2s_driver.h"   // Removed to avoid conflicts - use forward declarations

// Arduino Sample Structure for direct flash reading
typedef struct {
    uint32_t start_address;    // Starting address in flash
    uint32_t size;             // Size in bytes
    bool     valid;            // True if sample contains data
    char     name[16];         // Sample name
    uint32_t sample_rate;      // Sample rate (typically 48000)
    uint8_t  bits_per_sample;  // Bits per sample (typically 16)
    uint8_t  channels;         // Number of channels (1=mono, 2=stereo)
} arduino_sample_t;

// Forward declarations to avoid conflicts
#define LUT_SIZE 2048  // Samples per LUT
#define NUM_OCTAVES 8

// W25Q64 Memory Layout
#define W25Q64_PAGE_SIZE        256      // bytes per page
#define W25Q64_SECTOR_SIZE      4096     // bytes per sector (4KB)
#define W25Q64_BLOCK_SIZE       65536    // bytes per block (64KB)
#define W25Q64_CHIP_SIZE        8388608  // total size (8MB)

// Memory chip identifiers
#define W25Q64_CHIP_LUT         0        // Chip 0: LUT data storage
#define W25Q64_CHIP_PCM         1        // Chip 1: PCM audio storage

// Arduino Memory Layout (compatible with Arduino sketch)
#define ARDUINO_SLOT_SIZE       0x10000  // 64KB per slot
#define ARDUINO_BANK1_BASE      0x000000 // Bank 1 base address
#define ARDUINO_MAX_SAMPLES     4        // Maximum 4 samples

// LUT Data Storage Structure
typedef struct {
    char filename[128];       // Original LUT filename (increased from 32 to 128 chars)
    uint32_t data_size;       // Size of LUT data in bytes
    uint32_t samples_per_lut; // Number of samples per LUT (should be LUT_SIZE)
    uint32_t num_octaves;     // Number of octave tables (should be NUM_OCTAVES)
    uint32_t waveform_type;   // Waveform type (sine=0, square=1, triangle=2, sawtooth=3)
    uint32_t flash_address;   // Address in flash memory
    uint32_t crc32;           // CRC32 checksum of LUT data
} lut_info_t;

// PCM File Storage Structure (uses wav_info_t from wav_translator.h)
typedef wav_info_t pcm_file_info_t;

// LUT Directory structure (stored at beginning of LUT flash chip)
typedef struct {
    uint32_t magic;           // Magic number: 0xDEADLUT5
    uint32_t version;         // Directory version
    uint32_t lut_count;       // Number of stored LUT files
    uint32_t next_free_addr;  // Next free address for new LUTs
    lut_info_t luts[16];      // Support up to 16 LUT files (4 waveforms x 4 variants max)
    uint32_t directory_crc;   // CRC of directory
} lut_directory_t;

// PCM Directory structure (stored at beginning of PCM flash chip)
typedef struct {
    uint32_t magic;           // Magic number: 0xDEADPCM5
    uint32_t version;         // Directory version
    uint32_t file_count;      // Number of stored PCM files
    uint32_t next_free_addr;  // Next free address for new files
    pcm_file_info_t files[64]; // Support up to 64 PCM files
    uint32_t directory_crc;   // CRC of directory
} pcm_directory_t;

// Function declarations

// === INITIALIZATION AND BASIC OPERATIONS ===
int w25q64_init(void);
int w25q64_deinit(void);

// === HARDWARE ACCESS FUNCTIONS ===
int w25q64_init_qspi_controller(void);
int w25q64_read_jedec_id(uint32_t *jedec_id);
int w25q64_read_flash_data(uint32_t address, uint8_t *buffer, uint32_t size);
int w25q64_write_flash_page(uint32_t address, const uint8_t *buffer, uint32_t size);
int w25q64_erase_sector(uint32_t address);
void w25q64_cleanup(void);

// === LUT MANAGEMENT FUNCTIONS ===
int w25q64_read_lut_directory(lut_directory_t *dir);
int w25q64_write_lut_directory(const lut_directory_t *dir);
int w25q64_store_lut_file(const char *lut_filename, const char *lut_path);
int w25q64_scan_and_store_luts(void);
int w25q64_list_lut_files(void);
int w25q64_delete_lut_file(int index);
int w25q64_get_lut_count(void);
int w25q64_load_lut_to_memory(int lut_index, float **lut_data, uint32_t *lut_size);
int w25q64_erase_lut_chip(void);

// === PCM MANAGEMENT FUNCTIONS ===
int w25q64_read_pcm_directory(pcm_directory_t *dir);
int w25q64_write_pcm_directory(const pcm_directory_t *dir);
int w25q64_store_wav_as_pcm(const char *filename, const char *wav_path);
int w25q64_store_wav_file(const char* wav_filename, const char* wav_path);
int w25q64_store_pcm_file(const char* wav_filename, const char* wav_path);  // Alias for store_wav_file
int w25q64_scan_and_store_sound_presets(void);  // Alias for w25q64_scan_and_store_presets
int w25q64_list_pcm_files(void);
int w25q64_delete_pcm_file(int index);
int w25q64_get_pcm_file_count(void);
int w25q64_load_pcm_to_memory(int pcm_index, uint8_t **pcm_data, uint32_t *pcm_size, pcm_file_info_t *info);
int w25q64_load_pcm_to_memory_by_name(const char *filename, uint8_t **pcm_data, uint32_t *pcm_size, pcm_file_info_t *info);
int w25q64_erase_pcm_chip(void);

// === PLAYBACK FUNCTIONS ===
int w25q64_play_pcm_by_index(int index);
int w25q64_play_pcm_by_name(const char *filename);
int w25q64_stream_pcm_to_i2s(int pcm_index, float volume);

// === UTILITY FUNCTIONS ===
int w25q64_erase_all_chips(void);
void w25q64_print_memory_usage(void);
int w25q64_verify_chip_integrity(int chip_id);

// I2S callback function type (to be provided by I2S driver)
typedef void (*i2s_sample_callback_t)(uint32_t sample);
typedef void (*i2s_stereo_callback_t)(int16_t left, int16_t right);

// === CALLBACK SETUP FUNCTIONS ===
void w25q64_set_i2s_callback(i2s_sample_callback_t callback);
void w25q64_set_i2s_stereo_callback(i2s_stereo_callback_t callback);

// === BANK MANAGEMENT FUNCTIONS ===
int w25q64_get_bank_file_count(int bank);
int w25q64_get_bank_file_info(int bank, int file_index, pcm_file_info_t *info);

// === ARDUINO SAMPLE FUNCTIONS ===
int w25q64_scan_arduino_samples(arduino_sample_t samples[4]);
int w25q64_load_arduino_sample(uint8_t slot, int16_t *buffer, uint32_t offset_samples, uint32_t num_samples);
bool w25q64_read_flash_direct(uint32_t address, uint8_t *buffer, uint32_t size);
uint32_t w25q64_get_arduino_slot_address(uint8_t slot);
bool w25q64_test_arduino_sample(uint8_t slot);

#endif // W25Q64_DRIVER_H
