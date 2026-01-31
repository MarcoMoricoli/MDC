/*
 * WAV to PCM Translator Library Implementation
 * Handles WAV file parsing and PCM conversion for audio processing
 * Version: 2025.09.09
 */

#include "wav_translator.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/*
 * Calculate CRC32 checksum
 */
uint32_t wav_calculate_crc32(const uint8_t *data, size_t length) {
    uint32_t crc = 0xFFFFFFFF;
    static const uint32_t crc_table[16] = {
        0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC,
        0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
        0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C,
        0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C
    };
    
    for (size_t i = 0; i < length; i++) {
        crc = crc_table[(crc ^ data[i]) & 0x0F] ^ (crc >> 4);
        crc = crc_table[(crc ^ (data[i] >> 4)) & 0x0F] ^ (crc >> 4);
    }
    
    return ~crc;
}

/*
 * Validate WAV file format
 */
int wav_validate_file(const char *wav_path) {
    FILE *wav_file = fopen(wav_path, "rb");
    if (!wav_file) {
        return 0;
    }
    
    // Read RIFF header
    char riff[4], wave[4];
    uint32_t file_size;
    
    if (fread(riff, 1, 4, wav_file) != 4 || strncmp(riff, "RIFF", 4) != 0) {
        fclose(wav_file);
        return 0;
    }
    
    if (fread(&file_size, sizeof(uint32_t), 1, wav_file) != 1) {
        fclose(wav_file);
        return 0;
    }
    
    if (fread(wave, 1, 4, wav_file) != 4 || strncmp(wave, "WAVE", 4) != 0) {
        fclose(wav_file);
        return 0;
    }
    
    // Now search for fmt chunk (skip any intermediate chunks like JUNK)
    char chunk_id[4];
    uint32_t chunk_size;
    uint16_t audio_format = 0;
    uint16_t num_channels = 0;
    uint32_t sample_rate = 0;
    uint16_t bits_per_sample = 0;
    int fmt_found = 0;
    
    while (fread(chunk_id, 1, 4, wav_file) == 4) {
        if (fread(&chunk_size, sizeof(uint32_t), 1, wav_file) != 1) {
            break;
        }
        
        if (strncmp(chunk_id, "fmt ", 4) == 0) {
            // Found format chunk - read format info
            if (fread(&audio_format, sizeof(uint16_t), 1, wav_file) != 1) break;
            if (fread(&num_channels, sizeof(uint16_t), 1, wav_file) != 1) break;
            if (fread(&sample_rate, sizeof(uint32_t), 1, wav_file) != 1) break;
            fseek(wav_file, 6, SEEK_CUR); // Skip byte_rate and block_align
            if (fread(&bits_per_sample, sizeof(uint16_t), 1, wav_file) != 1) break;
            
            fmt_found = 1;
            break;
        } else {
            // Skip this chunk (could be JUNK, INFO, etc.)
            fseek(wav_file, chunk_size, SEEK_CUR);
        }
    }
    
    fclose(wav_file);
    
    if (!fmt_found) {
        return 0;
    }
    
    // Check if it's PCM format or other supported formats
    if (audio_format != 1) {
        return 0;  // Skip this file, continue with others
    }
    
    // Check supported sample rates (common audio rates)
    if (sample_rate < 8000 || sample_rate > 192000) {
        return 0;
    }
    
    // Check supported bit depths
    if (bits_per_sample != 8 && bits_per_sample != 16 && 
        bits_per_sample != 24 && bits_per_sample != 32) {
        return 0;
    }
    
    // Check number of channels
    if (num_channels < 1 || num_channels > 2) {
        return 0;
    }

    return 1;
}

/*
 * Parse WAV file header and extract metadata
 */
int wav_parse_header(const char *wav_path, wav_info_t *info) {
    if (!info) {
        return -1;
    }
    
    // First validate the file
    if (!wav_validate_file(wav_path)) {
        return -1;
    }
    
    FILE *wav_file = fopen(wav_path, "rb");
    if (!wav_file) {
        return -1;
    }
    
    // Parse WAV file with flexible chunk reading (same as in wav_to_pcm_convert)
    char chunk_id[4];
    uint32_t chunk_size;
    uint32_t file_size, data_size = 0;
    uint16_t audio_format, channels, bits_per_sample;
    uint32_t sample_rate, byte_rate;
    uint16_t block_align;
    
    // Read RIFF header
    if (fread(chunk_id, 1, 4, wav_file) != 4 || memcmp(chunk_id, "RIFF", 4) != 0) {
        fclose(wav_file);
        return -1;
    }
    
    fread(&file_size, 4, 1, wav_file);
    
    if (fread(chunk_id, 1, 4, wav_file) != 4 || memcmp(chunk_id, "WAVE", 4) != 0) {
        fclose(wav_file);
        return -1;
    }
    
    // Parse chunks dynamically
    while (fread(chunk_id, 1, 4, wav_file) == 4) {
        fread(&chunk_size, 4, 1, wav_file);
        
        if (memcmp(chunk_id, "fmt ", 4) == 0) {
            // Format chunk
            fread(&audio_format, 2, 1, wav_file);
            fread(&channels, 2, 1, wav_file);
            fread(&sample_rate, 4, 1, wav_file);
            fread(&byte_rate, 4, 1, wav_file);
            fread(&block_align, 2, 1, wav_file);
            fread(&bits_per_sample, 2, 1, wav_file);
            
            // Skip any extra format bytes
            if (chunk_size > 16) {
                fseek(wav_file, chunk_size - 16, SEEK_CUR);
            }
        } else if (memcmp(chunk_id, "data", 4) == 0) {
            // Data chunk found
            data_size = chunk_size;
            break; // Exit loop when data chunk is found
        } else {
            // Skip unknown chunk
            fseek(wav_file, chunk_size, SEEK_CUR);
        }
    }
    
    fclose(wav_file);
    
    if (data_size == 0) {
        return -1;
    }
    
    // Extract filename from path
    const char *filename = strrchr(wav_path, '/');
    if (!filename) filename = strrchr(wav_path, '\\');
    if (!filename) filename = wav_path;
    else filename++; // Skip the slash
    
    // Fill info structure
    strncpy(info->filename, filename, sizeof(info->filename) - 1);
    info->filename[sizeof(info->filename) - 1] = '\0';
    info->pcm_size = data_size;
    info->sample_rate = sample_rate;
    info->channels = channels;
    info->bits_per_sample = bits_per_sample;
    info->format = audio_format;
    info->crc32 = 0; // Will be calculated during PCM conversion
    
    return 0;
}

/*
 * Convert WAV file to raw PCM data
 */
int wav_to_pcm_convert(const char *wav_path, uint8_t **pcm_data, 
                      uint32_t *pcm_size, wav_info_t *info) {
    
    if (!pcm_data || !pcm_size || !info) {
        return -1;
    }
    
    FILE *wav_file = fopen(wav_path, "rb");
    if (!wav_file) {
        return -1;
    }
    
    // Parse WAV file with flexible chunk reading
    char chunk_id[4];
    uint32_t chunk_size;
    uint32_t file_size, data_size = 0;
    uint16_t audio_format, channels, bits_per_sample;
    uint32_t sample_rate, byte_rate;
    uint16_t block_align;
    long data_offset = 0;
    
    // Read RIFF header
    if (fread(chunk_id, 1, 4, wav_file) != 4 || memcmp(chunk_id, "RIFF", 4) != 0) {
        fclose(wav_file);
        return -1;
    }
    
    fread(&file_size, 4, 1, wav_file);
    
    if (fread(chunk_id, 1, 4, wav_file) != 4 || memcmp(chunk_id, "WAVE", 4) != 0) {
        fclose(wav_file);
        return -1;
    }
    
    // Parse chunks dynamically
    while (fread(chunk_id, 1, 4, wav_file) == 4) {
        fread(&chunk_size, 4, 1, wav_file);
        
        if (memcmp(chunk_id, "fmt ", 4) == 0) {
            // Format chunk
            fread(&audio_format, 2, 1, wav_file);
            fread(&channels, 2, 1, wav_file);
            fread(&sample_rate, 4, 1, wav_file);
            fread(&byte_rate, 4, 1, wav_file);
            fread(&block_align, 2, 1, wav_file);
            fread(&bits_per_sample, 2, 1, wav_file);
            
            // Skip any extra format bytes
            if (chunk_size > 16) {
                fseek(wav_file, chunk_size - 16, SEEK_CUR);
            }
        } else if (memcmp(chunk_id, "data", 4) == 0) {
            // Data chunk found
            data_size = chunk_size;
            data_offset = ftell(wav_file);
            break; // Exit loop when data chunk is found
        } else {
            // Skip unknown chunk
            fseek(wav_file, chunk_size, SEEK_CUR);
        }
    }
    
    if (data_size == 0) {
        fclose(wav_file);
        return -1;
    }
    
    // Extract filename from path
    const char *filename = strrchr(wav_path, '/');
    if (!filename) filename = strrchr(wav_path, '\\');
    if (!filename) filename = wav_path;
    else filename++; // Skip the slash
    
    // Fill info structure
    strncpy(info->filename, filename, sizeof(info->filename) - 1);
    info->filename[sizeof(info->filename) - 1] = '\0';
    info->pcm_size = data_size;
    info->sample_rate = sample_rate;
    info->channels = channels;
    info->bits_per_sample = bits_per_sample;
    info->format = audio_format;
    
    // Allocate PCM data buffer
    *pcm_data = malloc(data_size);
    if (!*pcm_data) {
        fclose(wav_file);
        return -1;
    }
    
    // Seek to data chunk and read PCM data
    fseek(wav_file, data_offset, SEEK_SET);
    size_t bytes_read = fread(*pcm_data, 1, data_size, wav_file);
    if (bytes_read != data_size) {
        free(*pcm_data);
        *pcm_data = NULL;
        fclose(wav_file);
        return -1;
    }
    
    fclose(wav_file);
    
    // Calculate CRC32 of PCM data
    info->crc32 = wav_calculate_crc32(*pcm_data, data_size);
    *pcm_size = data_size;
    
    return 0;
}

/*
 * Print WAV file information
 */
void wav_print_info(const wav_info_t *info) {
    // Minimal debug output removed for production
}

/*
 * Get WAV file duration in seconds
 */
float wav_get_duration(const wav_info_t *info) {
    if (!info || info->sample_rate == 0 || info->bits_per_sample == 0 || info->channels == 0) {
        return 0.0f;
    }
    
    uint32_t bytes_per_sample = (info->bits_per_sample + 7) / 8; // Round up to nearest byte
    uint32_t bytes_per_second = info->sample_rate * info->channels * bytes_per_sample;
    
    if (bytes_per_second == 0) return 0.0f;
    
    return (float)info->pcm_size / (float)bytes_per_second;
}

/*
 * Extract stereo samples for I2S output
 */
int wav_extract_stereo_sample(const uint8_t *pcm_data, uint32_t pcm_size,
                             uint16_t bits_per_sample, uint16_t channels,
                             uint32_t sample_index, int16_t *left_sample, int16_t *right_sample) {
    if (!pcm_data || !left_sample || !right_sample) {
        return -1;
    }
    
    uint32_t bytes_per_sample = (bits_per_sample + 7) / 8;
    uint32_t frame_size = bytes_per_sample * channels;
    uint32_t byte_offset = sample_index * frame_size;
    
    // Check bounds
    if (byte_offset + frame_size > pcm_size) {
        return -1;
    }
    
    // Extract samples based on bit depth
    if (bits_per_sample == 16) {
        const int16_t *samples = (const int16_t*)(pcm_data + byte_offset);
        *left_sample = samples[0];
        *right_sample = (channels == 2) ? samples[1] : samples[0]; // Mono to stereo
    } else if (bits_per_sample == 8) {
        const uint8_t *samples = pcm_data + byte_offset;
        *left_sample = (int16_t)((samples[0] - 128) << 8); // Convert unsigned 8-bit to signed 16-bit
        *right_sample = (channels == 2) ? (int16_t)((samples[1] - 128) << 8) : *left_sample;
    } else if (bits_per_sample == 24) {
        // 24-bit samples, convert to 16-bit
        const uint8_t *samples = pcm_data + byte_offset;
        int32_t left_24 = (samples[2] << 16) | (samples[1] << 8) | samples[0];
        if (left_24 & 0x800000) left_24 |= 0xFF000000; // Sign extend
        *left_sample = (int16_t)(left_24 >> 8);
        
        if (channels == 2) {
            int32_t right_24 = (samples[5] << 16) | (samples[4] << 8) | samples[3];
            if (right_24 & 0x800000) right_24 |= 0xFF000000;
            *right_sample = (int16_t)(right_24 >> 8);
        } else {
            *right_sample = *left_sample;
        }
    } else if (bits_per_sample == 32) {
        // 32-bit samples, convert to 16-bit
        const int32_t *samples = (const int32_t*)(pcm_data + byte_offset);
        *left_sample = (int16_t)(samples[0] >> 16);
        *right_sample = (channels == 2) ? (int16_t)(samples[1] >> 16) : *left_sample;
    } else {
        return -1; // Unsupported bit depth
    }
    
    return 0;
}

/*
 * Convert PCM data to specific sample rate and format
 */
int pcm_convert_format(const uint8_t *input_pcm, uint32_t input_size,
                      uint16_t input_rate, uint16_t input_bits, uint16_t input_channels,
                      uint8_t **output_pcm, uint32_t *output_size,
                      uint16_t target_rate, uint16_t target_bits, uint16_t target_channels) {
    
    if (!input_pcm || !output_pcm || !output_size) {
        return -1;
    }
    
    // For now, implement a simple conversion (no resampling)
    // This is a placeholder - full implementation would require complex resampling
    
    if (input_rate != target_rate) {
        return -1;
    }
    
    uint32_t input_bytes_per_sample = (input_bits + 7) / 8;
    uint32_t output_bytes_per_sample = (target_bits + 7) / 8;
    uint32_t input_samples = input_size / (input_bytes_per_sample * input_channels);
    
    *output_size = input_samples * output_bytes_per_sample * target_channels;
    *output_pcm = malloc(*output_size);
    
    if (!*output_pcm) {
        return -1;
    }
    
    // Simple format conversion (16-bit only for now)
    if (input_bits == 16 && target_bits == 16) {
        if (input_channels == target_channels) {
            // Direct copy
            memcpy(*output_pcm, input_pcm, input_size);
        } else if (input_channels == 1 && target_channels == 2) {
            // Mono to stereo
            const int16_t *input = (const int16_t*)input_pcm;
            int16_t *output = (int16_t*)*output_pcm;
            for (uint32_t i = 0; i < input_samples; i++) {
                output[i * 2] = input[i];     // Left
                output[i * 2 + 1] = input[i]; // Right
            }
        } else if (input_channels == 2 && target_channels == 1) {
            // Stereo to mono (mix channels)
            const int16_t *input = (const int16_t*)input_pcm;
            int16_t *output = (int16_t*)*output_pcm;
            for (uint32_t i = 0; i < input_samples; i++) {
                int32_t mixed = ((int32_t)input[i * 2] + (int32_t)input[i * 2 + 1]) / 2;
                output[i] = (int16_t)mixed;
            }
        }
    } else {
        free(*output_pcm);
        *output_pcm = NULL;
        return -1;
    }
    
    return 0;
}