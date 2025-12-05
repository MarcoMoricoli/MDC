/*
 * WAV to PCM Translator Library
 * Handles WAV file parsing and PCM conversion for audio processing
 * Version: 2025.09.09
 */

#ifndef WAV_TRANSLATOR_H
#define WAV_TRANSLATOR_H

#include <stdint.h>
#include <stdio.h>

// WAV file format structures
typedef struct {
    char riff[4];           // "RIFF"
    uint32_t size;          // File size - 8
    char wave[4];           // "WAVE"
    char fmt[4];            // "fmt "
    uint32_t fmt_size;      // Format chunk size
    uint16_t audio_format;  // Audio format (1 = PCM)
    uint16_t num_channels;  // Number of channels
    uint32_t sample_rate;   // Sample rate
    uint32_t byte_rate;     // Byte rate
    uint16_t block_align;   // Block align
    uint16_t bits_per_sample; // Bits per sample
    char data[4];           // "data"
    uint32_t data_size;     // Data size
} __attribute__((packed)) wav_header_t;

// WAV file information structure
typedef struct {
    char filename[128];       // Original filename (increased from 32 to 128 chars)
    uint32_t pcm_size;        // Size of PCM data in bytes
    uint32_t sample_rate;     // Sample rate (Hz) - Changed from uint16_t
    uint16_t channels;        // Number of channels (1=mono, 2=stereo)
    uint16_t bits_per_sample; // Bits per sample (8, 16, 24, 32)
    uint16_t format;          // Audio format (1=PCM)
    uint32_t start_address;   // Start address in flash memory
    uint32_t crc32;           // CRC32 checksum of PCM data
} wav_info_t;

// Function declarations

/*
 * Convert WAV file to raw PCM data
 * @param wav_path: Path to WAV file
 * @param pcm_data: Pointer to store allocated PCM data (caller must free)
 * @param pcm_size: Pointer to store PCM data size
 * @param info: Pointer to store WAV file information
 * @return: 0 on success, -1 on error
 */
int wav_to_pcm_convert(const char *wav_path, uint8_t **pcm_data, 
                      uint32_t *pcm_size, wav_info_t *info);

/*
 * Parse WAV file header and extract metadata
 * @param wav_path: Path to WAV file
 * @param info: Pointer to store WAV file information
 * @return: 0 on success, -1 on error
 */
int wav_parse_header(const char *wav_path, wav_info_t *info);

/*
 * Validate WAV file format
 * @param wav_path: Path to WAV file
 * @return: 1 if valid WAV file, 0 if invalid
 */
int wav_validate_file(const char *wav_path);

/*
 * Convert PCM data to specific sample rate and format
 * @param input_pcm: Input PCM data
 * @param input_size: Input PCM data size
 * @param input_rate: Input sample rate
 * @param input_bits: Input bits per sample
 * @param input_channels: Input number of channels
 * @param output_pcm: Pointer to store converted PCM data (caller must free)
 * @param output_size: Pointer to store output PCM data size
 * @param target_rate: Target sample rate
 * @param target_bits: Target bits per sample
 * @param target_channels: Target number of channels
 * @return: 0 on success, -1 on error
 */
int pcm_convert_format(const uint8_t *input_pcm, uint32_t input_size,
                      uint16_t input_rate, uint16_t input_bits, uint16_t input_channels,
                      uint8_t **output_pcm, uint32_t *output_size,
                      uint16_t target_rate, uint16_t target_bits, uint16_t target_channels);

/*
 * Calculate CRC32 checksum
 * @param data: Data buffer
 * @param length: Data length
 * @return: CRC32 checksum
 */
uint32_t wav_calculate_crc32(const uint8_t *data, size_t length);

/*
 * Print WAV file information
 * @param info: WAV file information structure
 */
void wav_print_info(const wav_info_t *info);

/*
 * Get WAV file duration in seconds
 * @param info: WAV file information structure
 * @return: Duration in seconds
 */
float wav_get_duration(const wav_info_t *info);

/*
 * Extract stereo samples for I2S output
 * @param pcm_data: PCM data buffer
 * @param pcm_size: PCM data size
 * @param bits_per_sample: Bits per sample
 * @param channels: Number of channels
 * @param sample_index: Sample index to extract
 * @param left_sample: Pointer to store left channel sample
 * @param right_sample: Pointer to store right channel sample
 * @return: 0 on success, -1 on error
 */
int wav_extract_stereo_sample(const uint8_t *pcm_data, uint32_t pcm_size,
                             uint16_t bits_per_sample, uint16_t channels,
                             uint32_t sample_index, int16_t *left_sample, int16_t *right_sample);

#endif // WAV_TRANSLATOR_H