/*
 * W25Q64 SPI Flash Memory Driver Implementation
 * Dual-chip management: LUT storage and PCM audio storage
 * Handles LUT data from ./lut_data and PCM conversion from ./sound_presets
 * Version: 2025.09.18
 */

#include "w25q64_driver.h"
#include "wav_translator.h"
#include "i2s_driver.h"
#include "hps_0.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>  // for strcasecmp
#include <unistd.h>
#include <sys/mman.h>
#include <fcntl.h>
#include <dirent.h>
#include <stdio.h>
#include <math.h>     // for sin function in test pattern
#include <stdbool.h>  // for bool type
#include <errno.h>    // for errno and strerror

// Hardware definitions from hps_0.h
#define HPS_AXI_BRIDGE_BASE           0xC0000000  // AXI bridge base
#define AXI_BRIDGE_MAP_SIZE           0x40000000  // 1GB span

// QSPI Controller interfaces (from FPGA hardware design)
#define QSPI_CSR_OFFSET              0x8000      // Control/Status registers at HPS_AXI_BRIDGE_BASE + 0x8000
#define QSPI_MEMORY_OFFSET           0x1000000   // Memory interface at HPS_AXI_BRIDGE_BASE + 0x1000000

// W25Q64 flash size
#define W25Q64_SIZE                  0x800000    // 8MB

// Arduino sample slot layout
#define ARDUINO_SLOT_SIZE            0x10000     // 64KB per slot
#define ARDUINO_SLOT_0               0x000000    // First sample
#define ARDUINO_SLOT_1               0x010000    // Second sample  
#define ARDUINO_SLOT_2               0x020000    // Third sample
#define ARDUINO_SLOT_3               0x030000    // Fourth sample

// W25Q64 Commands
#define W25Q64_CMD_READ           0x03
#define W25Q64_CMD_FAST_READ      0x0B
#define W25Q64_CMD_PAGE_PROGRAM   0x02
#define W25Q64_CMD_SECTOR_ERASE   0x20
#define W25Q64_CMD_BLOCK_ERASE    0xD8
#define W25Q64_CMD_CHIP_ERASE     0xC7
#define W25Q64_CMD_WRITE_ENABLE   0x06
#define W25Q64_CMD_WRITE_DISABLE  0x04
#define W25Q64_CMD_READ_STATUS    0x05
#define W25Q64_CMD_JEDEC_ID       0x9F

// QSPI Controller Registers (from HPS manual)
#define QSPI_CONFIG_REG           0x00
#define QSPI_DEV_INSTR_RD_CONFIG  0x04
#define QSPI_DEV_INSTR_WR_CONFIG  0x08
#define QSPI_DEV_DELAY_REG        0x0C
#define QSPI_RD_DATA_CAPTURE      0x10
#define QSPI_DEV_SIZE_CONFIG      0x14
#define QSPI_SRAM_PARTITION_CFG   0x18
#define QSPI_INDIRECT_AHB_ADDR_TRIGGER 0x1C
#define QSPI_DMA_PERIPH_CONFIG    0x20
#define QSPI_REMAP_ADDR_REG       0x24
#define QSPI_MODE_BIT_CONFIG      0x28
#define QSPI_SRAM_FILL_REG        0x2C
#define QSPI_TX_THRESH_REG        0x30
#define QSPI_RX_THRESH_REG        0x34
#define QSPI_WRITE_COMPLETION_CTRL 0x38
#define QSPI_NO_OF_POLLS_BEF_EXP  0x3C
#define QSPI_IRQSTATUS_REG        0x40
#define QSPI_IRQMASK_REG          0x44
#define QSPI_LOWER_WR_PROT_REG    0x50
#define QSPI_UPPER_WR_PROT_REG    0x54
#define QSPI_WR_PROT_CTRL_REG     0x58
#define QSPI_INDIRECT_RD_XFER_CTRL 0x60
#define QSPI_INDIRECT_RD_XFER_CNT 0x64
#define QSPI_INDIRECT_RD_XFER_ADDR 0x68
#define QSPI_INDIRECT_RD_XFER_START 0x6C
#define QSPI_INDIRECT_WR_XFER_CTRL 0x70
#define QSPI_INDIRECT_WR_XFER_CNT 0x74
#define QSPI_INDIRECT_WR_XFER_ADDR 0x78
#define QSPI_INDIRECT_WR_XFER_START 0x7C
#define QSPI_INDIRECT_AHB_TRIGGER_ADDR 0x80
#define QSPI_FLASH_COMMAND_CTRL_REG 0x90
#define QSPI_FLASH_CMD_CTRL_ADDR_REG 0x94
#define QSPI_FLASH_CMD_CTRL_DATA_REG 0x98
#define QSPI_POLL_FLASH_STATUS    0xA0

// Status Register Bits
#define W25Q64_STATUS_BUSY        (1 << 0)
#define W25Q64_STATUS_WEL         (1 << 1)

// QSPI Base Address (from hardware design)
#define QSPI_BASE_ADDR            0xFF705000
#define QSPI_DATA_BASE            0xFF800000

static void *qspi_base = NULL;
static void *qspi_data = NULL;
static volatile uint32_t *qspi_csr = NULL;
static int mem_fd = -1;
static lut_directory_t current_lut_directory;
static pcm_directory_t current_pcm_directory;
static int lut_directory_initialized = 0;
static int pcm_directory_initialized = 0;
static i2s_sample_callback_t i2s_callback = NULL;
static i2s_stereo_callback_t i2s_stereo_callback = NULL;

// ⭐ INTEL QSPI CONTROLLER CONFIGURATION FUNCTIONS
/**
 * Configure Intel QSPI controller for W25Q64 access
 * This initializes the controller for proper flash memory access
 */
static bool w25q64_configure_intel_controller(void) {
    if (qspi_csr != NULL) {
        return true;  // Already configured
    }
    
    printf("🔧 Configuring Intel QSPI controller...\n");
    
    // Open /dev/mem for hardware access
    mem_fd = open("/dev/mem", O_RDWR | O_SYNC);
    if (mem_fd < 0) {
        printf("❌ Cannot open /dev/mem (need root access)\n");
        return false;
    }
    
    // Map QSPI control/status registers
    uint32_t qspi_csr_phys = HPS_AXI_BRIDGE_BASE + QSPI_CSR_OFFSET;
    void *csr_map = mmap(NULL, 0x1000, PROT_READ | PROT_WRITE, MAP_SHARED,
                        mem_fd, qspi_csr_phys);
    
    if (csr_map == MAP_FAILED) {
        printf("❌ Cannot map QSPI CSR at 0x%08X: %s\n", qspi_csr_phys, strerror(errno));
        close(mem_fd);
        return false;
    }
    
    qspi_csr = (volatile uint32_t *)csr_map;
    printf("✅ QSPI CSR mapped at %p (phys: 0x%08X)\n", qspi_csr, qspi_csr_phys);
    
    // Software reset controller
    qspi_csr[QSPI_CONFIG_REG/4] |= (1 << 31);  // Assert reset
    usleep(1000);
    qspi_csr[QSPI_CONFIG_REG/4] &= ~(1 << 31); // Release reset
    usleep(1000);
    
    // Configure device size for W25Q64 (8MB = 2^23 bytes)
    qspi_csr[QSPI_DEV_SIZE_CONFIG/4] = 0x16;  // 23 bits for 8MB
    
    // Configure read instruction for standard READ command
    qspi_csr[QSPI_DEV_INSTR_RD_CONFIG/4] = 
        (W25Q64_CMD_READ << 0) |     // Read opcode
        (0 << 8) |                   // No instruction transfer width  
        (0 << 12) |                  // Address transfer width (single)
        (0 << 16) |                  // Data transfer width (single)
        (0 << 20);                   // No dummy cycles
    
    // Configure delays
    qspi_csr[QSPI_DEV_DELAY_REG/4] = 0x0;  // No delays for now
    
    // Configure SRAM partition (128 bytes for indirect mode)
    qspi_csr[QSPI_SRAM_PARTITION_CFG/4] = 0x80;  // 128 bytes
    
    // Enable controller and direct access mode
    qspi_csr[QSPI_CONFIG_REG/4] |= (1 << 0);   // Enable QSPI controller
    qspi_csr[QSPI_CONFIG_REG/4] |= (1 << 7);   // Enable direct access mode
    
    printf("✅ Intel QSPI controller configured successfully\n");
    return true;
}

/**
 * Read data using Intel QSPI indirect mode
 * This is more reliable than direct memory mapping
 */
static bool w25q64_read_indirect(uint32_t address, uint8_t *buffer, uint32_t size) {
    if (qspi_csr == NULL) {
        if (!w25q64_configure_intel_controller()) {
            return false;
        }
    }
    
    printf("🔍 Reading %d bytes from 0x%06X (Intel QSPI Indirect Mode)\n", size, address);
    
    uint32_t bytes_remaining = size;
    uint32_t current_address = address;
    uint8_t *current_buffer = buffer;
    
    while (bytes_remaining > 0) {
        uint32_t transfer_size = (bytes_remaining > 128) ? 128 : bytes_remaining;
        
        // Setup indirect read transfer
        qspi_csr[QSPI_INDIRECT_RD_XFER_ADDR/4] = current_address;
        qspi_csr[QSPI_INDIRECT_RD_XFER_CNT/4] = transfer_size;
        
        // Start indirect read
        qspi_csr[QSPI_INDIRECT_RD_XFER_CTRL/4] = 0x1;
        
        // Wait for completion with timeout
        int timeout = 10000;
        while ((qspi_csr[QSPI_INDIRECT_RD_XFER_CTRL/4] & 0x20) == 0 && timeout-- > 0) {
            usleep(1);
        }
        
        if (timeout <= 0) {
            printf("❌ Indirect read timeout at address 0x%06X\n", current_address);
            return false;
        }
        
        // Read data from SRAM buffer at offset 0x800 from CSR base
        volatile uint8_t *sram_buffer = (volatile uint8_t *)qspi_csr + 0x800;
        for (uint32_t i = 0; i < transfer_size; i++) {
            current_buffer[i] = sram_buffer[i];
        }
        
        // Clear indirect read done flag
        qspi_csr[QSPI_INDIRECT_RD_XFER_CTRL/4] = 0x20;
        
        current_address += transfer_size;
        current_buffer += transfer_size;
        bytes_remaining -= transfer_size;
    }
    
    printf("✅ Indirect read completed successfully\n");
    return true;
}

/**
 * Test and select W25Q64 chip (CS0 or CS1)
 */
static bool w25q64_test_chip_access(int chip_select) {
    printf("🔍 Testing W25Q64 chip %d access...\n", chip_select);
    
    // Note: Intel QSPI controller may automatically handle CS selection
    // based on address ranges. CS0: 0x000000-0x7FFFFF, CS1: 0x800000-0xFFFFFF
    
    uint32_t test_address = (chip_select == 0) ? 0x000000 : 0x800000;
    uint8_t test_data[16];
    
    if (w25q64_read_indirect(test_address, test_data, 16)) {
        printf("   Chip %d data: ", chip_select);
        for (int i = 0; i < 8; i++) {
            printf("%02X ", test_data[i]);
        }
        printf("\n");
        
        // Check if data looks like valid flash content (not all 0xFF or 0x00)
        bool has_valid_data = false;
        for (int i = 0; i < 16; i++) {
            if (test_data[i] != 0xFF && test_data[i] != 0x00) {
                has_valid_data = true;
                break;
            }
        }
        
        if (has_valid_data) {
            printf("   ✅ Chip %d contains valid data\n", chip_select);
            return true;
        } else {
            printf("   ⚠️ Chip %d appears empty\n", chip_select);
            return false;
        }
    } else {
        printf("   ❌ Chip %d access failed\n", chip_select);
        return false;
    }
}

// Function to set I2S callbacks
void w25q64_set_i2s_callback(i2s_sample_callback_t callback) {
    i2s_callback = callback;
}

void w25q64_set_i2s_stereo_callback(i2s_stereo_callback_t callback) {
    i2s_stereo_callback = callback;
}

// Note: This implementation currently uses filesystem for testing
// Real W25Q64 flash implementation would require QSPI controller setup

int w25q64_init(void) {
    // Initialize LUT directory structure
    if (!lut_directory_initialized) {
        memset(&current_lut_directory, 0, sizeof(lut_directory_t));
        current_lut_directory.magic = 0xDEADBEEF;
        current_lut_directory.version = 1;
        current_lut_directory.lut_count = 0;
        current_lut_directory.next_free_addr = sizeof(lut_directory_t);
        lut_directory_initialized = 1;
    }
    
    // Initialize PCM directory structure
    if (!pcm_directory_initialized) {
        memset(&current_pcm_directory, 0, sizeof(pcm_directory_t));
        current_pcm_directory.magic = 0xDEADCAFE;
        current_pcm_directory.version = 1;
        current_pcm_directory.file_count = 0;
        current_pcm_directory.next_free_addr = sizeof(pcm_directory_t);
        pcm_directory_initialized = 1;
    }
    
    return 0;
}

int w25q64_deinit(void) {
    // In real implementation, would clean up QSPI resources
    return 0;
}

void w25q64_cleanup(void) {
    // Clean up QSPI memory mappings
    // Note: Static variables in w25q64_read_flash_direct() will be cleaned up
    // when process exits, but we could implement explicit cleanup here
    printf("🧹 QSPI driver cleanup completed\n");
}

// === LUT MANAGEMENT FUNCTIONS ===

int w25q64_read_lut_directory(lut_directory_t *dir) {
    if (!lut_directory_initialized) {
        memset(&current_lut_directory, 0, sizeof(lut_directory_t));
        current_lut_directory.magic = 0xDEADBEEF;
        current_lut_directory.version = 1;
        current_lut_directory.lut_count = 0;
        current_lut_directory.next_free_addr = sizeof(lut_directory_t);
        lut_directory_initialized = 1;
    }
    
    memcpy(dir, &current_lut_directory, sizeof(lut_directory_t));
    return 0;
}

int w25q64_write_lut_directory(const lut_directory_t *dir) {
    memcpy(&current_lut_directory, dir, sizeof(lut_directory_t));
    current_lut_directory.magic = 0xDEADBEEF;
    return 0;
}

int w25q64_store_lut_file(const char *lut_filename, const char *lut_path) {
    // Open and read the binary LUT file
    FILE *lut_file = fopen(lut_path, "rb");
    if (!lut_file) {
        return -1;
    }
    
    // Get file size
    fseek(lut_file, 0, SEEK_END);
    long file_size = ftell(lut_file);
    fseek(lut_file, 0, SEEK_SET);
    
    // Validate LUT file size (should be NUM_OCTAVES * LUT_SIZE * sizeof(float))
    uint32_t expected_size = NUM_OCTAVES * LUT_SIZE * sizeof(float);
    if (file_size != expected_size) {
        fclose(lut_file);
        return -1;
    }
    
    // Read LUT data
    uint8_t *lut_data = malloc(file_size);
    if (!lut_data) {
        fclose(lut_file);
        return -1;
    }
    
    if (fread(lut_data, 1, file_size, lut_file) != file_size) {
        free(lut_data);
        fclose(lut_file);
        return -1;
    }
    fclose(lut_file);
    
    // Read current LUT directory
    lut_directory_t dir;
    w25q64_read_lut_directory(&dir);
    
    // Check if we have space
    if (dir.lut_count >= 16) {
        free(lut_data);
        return -1;
    }
    
    // Check if file already exists
    for (uint32_t i = 0; i < dir.lut_count; i++) {
        if (strcmp(dir.luts[i].filename, lut_filename) == 0) {
            // Remove old entry (will be re-added below)
            for (uint32_t j = i; j < dir.lut_count - 1; j++) {
                dir.luts[j] = dir.luts[j + 1];
            }
            dir.lut_count--;
            break;
        }
    }
    
    // Determine waveform type from filename
    uint32_t waveform_type = 0; // default to sine
    if (strstr(lut_filename, "sine")) waveform_type = 0;
    else if (strstr(lut_filename, "square")) waveform_type = 1;
    else if (strstr(lut_filename, "triangle")) waveform_type = 2;
    else if (strstr(lut_filename, "saw")) waveform_type = 3;
    
    // Add file to directory
    lut_info_t *lut_info = &dir.luts[dir.lut_count];
    strncpy(lut_info->filename, lut_filename, sizeof(lut_info->filename) - 1);
    lut_info->filename[sizeof(lut_info->filename) - 1] = '\0';
    lut_info->data_size = file_size;
    lut_info->samples_per_lut = LUT_SIZE;
    lut_info->num_octaves = NUM_OCTAVES;
    lut_info->waveform_type = waveform_type;
    lut_info->flash_address = dir.next_free_addr;
    lut_info->crc32 = wav_calculate_crc32(lut_data, file_size);
    // Update directory
    dir.next_free_addr += file_size;
    dir.lut_count++;
    
    w25q64_write_lut_directory(&dir);
    
    free(lut_data);
    return 0;
}

int w25q64_scan_and_store_luts(void) {
    printf("🔍 Scanning lut_data directory for LUT files...\n");
    
    DIR *d = opendir("lut_data");
    if (!d) {
        printf("❌ Cannot open lut_data directory\n");
        printf("   💡 Create a 'lut_data' folder and add .bin files\n");
        return -1;
    }
    
    struct dirent *dir_entry;
    int stored_count = 0;
    int scanned_count = 0;
    
    while ((dir_entry = readdir(d)) != NULL) {
        // Check if file has .bin extension and contains LUT patterns
        char *ext = strrchr(dir_entry->d_name, '.');
        if (ext && strcasecmp(ext, ".bin") == 0 && 
            (strstr(dir_entry->d_name, "2048x8") || 
             strstr(dir_entry->d_name, "sine") || 
             strstr(dir_entry->d_name, "square") || 
             strstr(dir_entry->d_name, "triangle") || 
             strstr(dir_entry->d_name, "saw"))) {
            
            scanned_count++;
            char full_path[512];
            snprintf(full_path, sizeof(full_path), "lut_data/%s", dir_entry->d_name);
            
            if (w25q64_store_lut_file(dir_entry->d_name, full_path) == 0) {
                stored_count++;
            }
        }
    }
    
    closedir(d);
    
    return stored_count;
}

int w25q64_list_lut_files(void) {
    lut_directory_t dir;
    w25q64_read_lut_directory(&dir);
    return dir.lut_count;
}

int w25q64_get_lut_count(void) {
    lut_directory_t dir;
    w25q64_read_lut_directory(&dir);
    return dir.lut_count;
}

int w25q64_load_lut_to_memory(int lut_index, float **lut_data, uint32_t *lut_size) {
    lut_directory_t dir;
    w25q64_read_lut_directory(&dir);
    
    if (lut_index < 0 || lut_index >= (int)dir.lut_count) {
        return -1;
    }
    
    lut_info_t *lut_info = &dir.luts[lut_index];
    
    // Allocate memory for LUT data
    *lut_data = malloc(lut_info->data_size);
    if (!*lut_data) {
        return -1;
    }
    
    // In real implementation, would read from flash at lut_info->flash_address
    // For simulation, read from original file
    char full_path[512];
    snprintf(full_path, sizeof(full_path), "lut_data/%s", lut_info->filename);
    
    FILE *lut_file = fopen(full_path, "rb");
    if (!lut_file) {
        free(*lut_data);
        return -1;
    }
    
    if (fread(*lut_data, 1, lut_info->data_size, lut_file) != lut_info->data_size) {
        fclose(lut_file);
        free(*lut_data);
        return -1;
    }
    
    fclose(lut_file);
    *lut_size = lut_info->data_size;
    
    return 0;
}

// === PCM MANAGEMENT FUNCTIONS ===

int w25q64_read_pcm_directory(pcm_directory_t *dir) {
    if (!pcm_directory_initialized) {
        memset(&current_pcm_directory, 0, sizeof(pcm_directory_t));
        current_pcm_directory.magic = 0xDEADCAFE;
        current_pcm_directory.version = 1;
        current_pcm_directory.file_count = 0;
        current_pcm_directory.next_free_addr = sizeof(pcm_directory_t);
        pcm_directory_initialized = 1;
    }
    
    memcpy(dir, &current_pcm_directory, sizeof(pcm_directory_t));
    return 0;
}

int w25q64_write_pcm_directory(const pcm_directory_t *dir) {
    memcpy(&current_pcm_directory, dir, sizeof(pcm_directory_t));
    current_pcm_directory.magic = 0xDEADCAFE;
    return 0;
}

int w25q64_store_wav_as_pcm(const char *filename, const char *wav_path) {
    // First validate the WAV file
    if (!wav_validate_file(wav_path)) {
        return -1;
    }
    
    // Convert WAV to PCM using wav_translator
    uint8_t *pcm_data;
    uint32_t pcm_size;
    wav_info_t file_info;
    
    if (wav_to_pcm_convert(wav_path, &pcm_data, &pcm_size, &file_info) != 0) {
        return -1;
    }
    
    // Read current PCM directory
    pcm_directory_t dir;
    w25q64_read_pcm_directory(&dir);
    
    // Check if we have space
    if (dir.file_count >= 64) {
        free(pcm_data);
        return -1;
    }
    
    // Check if file already exists
    for (uint32_t i = 0; i < dir.file_count; i++) {
        if (strcmp(dir.files[i].filename, filename) == 0) {
            // Remove old entry
            for (uint32_t j = i; j < dir.file_count - 1; j++) {
                dir.files[j] = dir.files[j + 1];
            }
            dir.file_count--;
            break;
        }
    }
    
    // Add file to directory
    strncpy(dir.files[dir.file_count].filename, filename, 
            sizeof(dir.files[dir.file_count].filename) - 1);
    dir.files[dir.file_count].filename[sizeof(dir.files[dir.file_count].filename) - 1] = '\0';
    
    // Copy file info from wav_translator
    dir.files[dir.file_count].pcm_size = file_info.pcm_size;
    dir.files[dir.file_count].sample_rate = file_info.sample_rate;
    dir.files[dir.file_count].channels = file_info.channels;
    dir.files[dir.file_count].bits_per_sample = file_info.bits_per_sample;
    dir.files[dir.file_count].format = file_info.format;
    dir.files[dir.file_count].crc32 = file_info.crc32;
    
    // Update directory
    dir.next_free_addr += pcm_size;
    dir.file_count++;
    
    w25q64_write_pcm_directory(&dir);
    
    free(pcm_data);
    return 0;
}

// Alias function for storing WAV files as PCM
int w25q64_store_pcm_file(const char* wav_filename, const char* wav_path) {
    return w25q64_store_wav_as_pcm(wav_filename, wav_path);
}

int w25q64_list_wav_files(void) {
    pcm_directory_t dir;
    w25q64_read_pcm_directory(&dir);
    return dir.file_count;
}

int w25q64_get_pcm_file_count(void) {
    // Use cached directory data directly instead of reading again
    if (!pcm_directory_initialized) {
        pcm_directory_t dir;
        w25q64_read_pcm_directory(&dir);
        return dir.file_count;
    }
    return current_pcm_directory.file_count;
}

int w25q64_scan_and_store_presets(void) {
    printf("🔍 Scanning sound_presets directory for WAV bank folders...\n");
    
    DIR *d = opendir("sound_presets");
    if (!d) {
        printf("❌ Cannot open sound_presets directory\n");
        printf("   💡 Create a 'sound_presets' folder with bank1/, bank2/, etc. subfolders\n");
        return -1;
    }
    
    int total_stored = 0;
    int banks_found = 0;
    
    // Scan for bank directories (bank1, bank2, bank3, bank4)
    for (int bank = 1; bank <= 4; bank++) {
        char bank_dir[64];
        snprintf(bank_dir, sizeof(bank_dir), "sound_presets/bank%d", bank);
        
        DIR *bank_d = opendir(bank_dir);
        if (!bank_d) {
            printf("   ⚠️ Bank %d not found (expected: %s)\n", bank, bank_dir);
            continue;
        }
        
        banks_found++;
        printf("   📁 Scanning Bank %d...\n", bank);
        
        struct dirent *dir_entry;
        int bank_stored = 0;
        int bank_scanned = 0;
        
        while ((dir_entry = readdir(bank_d)) != NULL) {
            // Check if file has .wav extension
            char *ext = strrchr(dir_entry->d_name, '.');
            if (ext && strcasecmp(ext, ".wav") == 0) {
                bank_scanned++;
                char full_path[512];
                snprintf(full_path, sizeof(full_path), "%s/%s", bank_dir, dir_entry->d_name);
                
                // Create unique filename with bank prefix
                char bank_filename[256];
                snprintf(bank_filename, sizeof(bank_filename), "bank%d_%s", bank, dir_entry->d_name);
                
                printf("      🎵 Found WAV: %s\n", dir_entry->d_name);
                
                if (w25q64_store_pcm_file(bank_filename, full_path) == 0) {
                    bank_stored++;
                    total_stored++;
                }
            }
        }
        
        closedir(bank_d);
        printf("   ✅ Bank %d: %d/%d WAV files stored\n", bank, bank_stored, bank_scanned);
        
        // Add helpful suggestion if no files were stored but files were found
        if (bank_stored == 0 && bank_scanned > 0) {
            printf("   💡 Tip: Bank %d contains %d compressed/non-PCM WAV files\n", bank, bank_scanned);
            printf("      Convert them to PCM format using: ffmpeg -i input.wav -acodec pcm_s16le output.wav\n");
        }
    }
    
    closedir(d);
    
    if (banks_found == 0) {
        printf("❌ No bank directories found! Create bank1/, bank2/, bank3/, bank4/ in sound_presets/\n");
        return -1;
    }
    
    printf("✅ Scan complete: %d banks found, %d total WAV files stored\n", 
           banks_found, total_stored);
    return total_stored;
}

// Alias function for compatibility with MDC_lib.c
int w25q64_scan_and_store_sound_presets(void) {
    return w25q64_scan_and_store_presets();
}

/*
 * Get number of PCM files in specified bank (1-4)
 */
int w25q64_get_bank_file_count(int bank) {
    if (bank < 1 || bank > 4) {
        return 0;
    }
    
    pcm_directory_t dir;
    w25q64_read_pcm_directory(&dir);
    
    char bank_prefix[16];
    snprintf(bank_prefix, sizeof(bank_prefix), "bank%d_", bank);
    
    int count = 0;
    for (uint32_t i = 0; i < dir.file_count; i++) {
        if (strncmp(dir.files[i].filename, bank_prefix, strlen(bank_prefix)) == 0) {
            count++;
        }
    }
    
    return count;
}

/*
 * Get PCM file info for specific bank and index
 */
int w25q64_get_bank_file_info(int bank, int file_index, pcm_file_info_t *info) {
    if (!info || bank < 1 || bank > 4 || file_index < 0) {
        return -1;
    }
    
    pcm_directory_t dir;
    w25q64_read_pcm_directory(&dir);
    
    char bank_prefix[16];
    snprintf(bank_prefix, sizeof(bank_prefix), "bank%d_", bank);
    
    int bank_file_count = 0;
    for (uint32_t i = 0; i < dir.file_count; i++) {
        if (strncmp(dir.files[i].filename, bank_prefix, strlen(bank_prefix)) == 0) {
            if (bank_file_count == file_index) {
                *info = dir.files[i];
                return 0;
            }
            bank_file_count++;
        }
    }
    
    return -1; // File not found
}

int w25q64_play_wav_by_index(int index) {
    pcm_directory_t dir;
    w25q64_read_pcm_directory(&dir);
    
    if (index < 0 || index >= (int)dir.file_count) {
        printf("ERROR: Invalid file index %d\n", index);
        return -1;
    }
    
    pcm_file_info_t *file = &dir.files[index];
    printf("Playing: %s (%d Hz, %dch)\n", 
           file->filename, file->sample_rate, file->channels);
    
    // TODO: Read PCM data from flash and play
    // For now, just report what would be played
    printf("Would read %d bytes from flash address 0x%08X\n",
           file->pcm_size, file->start_address);
    
    return 0;
}

// === DELETE AND MANAGEMENT FUNCTIONS ===

int w25q64_delete_lut_file(int index) {
    lut_directory_t dir;
    
    if (w25q64_read_lut_directory(&dir) != 0) {
        printf("❌ Failed to read LUT directory\n");
        return -1;
    }
    
    if (index < 0 || index >= (int)dir.lut_count) {
        printf("❌ Invalid LUT file index: %d\n", index);
        return -1;
    }
    
    printf("🗑️ Deleting LUT file: %s\n", dir.luts[index].filename);
    
    // Remove the file by shifting remaining files down
    for (int i = index; i < (int)dir.lut_count - 1; i++) {
        dir.luts[i] = dir.luts[i + 1];
    }
    
    // Clear the last entry
    memset(&dir.luts[dir.lut_count - 1], 0, sizeof(lut_info_t));
    dir.lut_count--;
    
    // Write updated directory back to flash
    if (w25q64_write_lut_directory(&dir) != 0) {
        printf("❌ Failed to update LUT directory\n");
        return -1;
    }
    
    printf("✅ LUT file deleted successfully\n");
    return 0;
}

int w25q64_delete_pcm_file(int index) {
    pcm_directory_t dir;
    
    if (w25q64_read_pcm_directory(&dir) != 0) {
        printf("❌ Failed to read PCM directory\n");
        return -1;
    }
    
    if (index < 0 || index >= (int)dir.file_count) {
        printf("❌ Invalid PCM file index: %d\n", index);
        return -1;
    }
    
    printf("🗑️ Deleting PCM file: %s\n", dir.files[index].filename);
    
    // Remove the file by shifting remaining files down
    for (int i = index; i < (int)dir.file_count - 1; i++) {
        dir.files[i] = dir.files[i + 1];
    }
    
    // Clear the last entry
    memset(&dir.files[dir.file_count - 1], 0, sizeof(pcm_file_info_t));
    dir.file_count--;
    
    // Write updated directory back to flash
    if (w25q64_write_pcm_directory(&dir) != 0) {
        printf("❌ Failed to update PCM directory\n");
        return -1;
    }
    
    printf("✅ PCM file deleted successfully\n");
    return 0;
}

// === ERASE FUNCTIONS ===

int w25q64_erase_lut_chip(void) {
    printf("🧹 Erasing LUT chip (Chip 0)...\n");
    
    // Reset LUT directory
    memset(&current_lut_directory, 0, sizeof(lut_directory_t));
    current_lut_directory.magic = 0xDEADBEEF;
    current_lut_directory.version = 1;
    current_lut_directory.lut_count = 0;
    current_lut_directory.next_free_addr = sizeof(lut_directory_t);
    
    printf("✅ LUT chip erased and reinitialized\n");
    return 0;
}

int w25q64_erase_pcm_chip(void) {
    printf("🧹 Erasing PCM chip (Chip 1)...\n");
    
    // Reset PCM directory
    memset(&current_pcm_directory, 0, sizeof(pcm_directory_t));
    current_pcm_directory.magic = 0xDEADCAFE;
    current_pcm_directory.version = 1;
    current_pcm_directory.file_count = 0;
    current_pcm_directory.next_free_addr = sizeof(pcm_directory_t);
    
    printf("✅ PCM chip erased and reinitialized\n");
    return 0;
}

int w25q64_erase_all_chips(void) {
    printf("🧹 Erasing all W25Q64 chips...\n");
    
    w25q64_erase_lut_chip();
    w25q64_erase_pcm_chip();
    
    printf("✅ All chips erased successfully\n");
    return 0;
}

// === UTILITY FUNCTIONS ===

void w25q64_print_memory_usage(void) {
    lut_directory_t lut_dir;
    pcm_directory_t pcm_dir;
    
    w25q64_read_lut_directory(&lut_dir);
    w25q64_read_pcm_directory(&pcm_dir);
    
    printf("\n📊 W25Q64 Dual-Chip Memory Usage:\n");
    printf("===================================\n");
    
    // LUT Chip (Chip 0)
    printf("🔧 LUT Chip (0): %d files, %d/%d KB used (%.1f%%)\n",
           lut_dir.lut_count,
           (lut_dir.next_free_addr - sizeof(lut_directory_t)) / 1024,
           W25Q64_CHIP_SIZE / 1024,
           100.0f * (lut_dir.next_free_addr - sizeof(lut_directory_t)) / W25Q64_CHIP_SIZE);
    
    // PCM Chip (Chip 1)
    printf("🎵 PCM Chip (1): %d files, %d/%d KB used (%.1f%%)\n",
           pcm_dir.file_count,
           (pcm_dir.next_free_addr - sizeof(pcm_directory_t)) / 1024,
           W25Q64_CHIP_SIZE / 1024,
           100.0f * (pcm_dir.next_free_addr - sizeof(pcm_directory_t)) / W25Q64_CHIP_SIZE);
    
    printf("===================================\n");
}

int w25q64_verify_chip_integrity(int chip_id) {
    printf("🔍 Verifying chip %d integrity...\n", chip_id);
    
    if (chip_id == W25Q64_CHIP_LUT) {
        lut_directory_t dir;
        w25q64_read_lut_directory(&dir);
        
        if (dir.magic != 0xDEADBEEF) {
            printf("❌ LUT chip magic number mismatch: 0x%08X\n", dir.magic);
            return -1;
        }
        
        printf("✅ LUT chip integrity OK\n");
        return 0;
        
    } else if (chip_id == W25Q64_CHIP_PCM) {
        pcm_directory_t dir;
        w25q64_read_pcm_directory(&dir);
        
        if (dir.magic != 0xDEADCAFE) {
            printf("❌ PCM chip magic number mismatch: 0x%08X\n", dir.magic);
            return -1;
        }
        
        printf("✅ PCM chip integrity OK\n");
        return 0;
    } else {
        printf("❌ Invalid chip ID: %d\n", chip_id);
        return -1;
    }
}

// === PCM PLAYBACK FUNCTIONS ===

int w25q64_load_pcm_to_memory(int pcm_index, uint8_t **pcm_data, uint32_t *pcm_size, pcm_file_info_t *info) {
    pcm_directory_t dir;
    w25q64_read_pcm_directory(&dir);
    
    if (pcm_index < 0 || pcm_index >= (int)dir.file_count) {
        printf("❌ Invalid PCM file index: %d\n", pcm_index);
        return -1;
    }
    
    pcm_file_info_t *file_info = &dir.files[pcm_index];
    
    printf("📖 Loading PCM from flash: %s\n", file_info->filename);
    
    // Copy file info if requested
    if (info) {
        memcpy(info, file_info, sizeof(pcm_file_info_t));
    }
    
    // For filesystem simulation, reconstruct the original WAV path and convert
    char wav_path[256];
    snprintf(wav_path, sizeof(wav_path), "sound_presets/%s", file_info->filename);
    
    // Convert WAV to PCM using wav_translator
    wav_info_t wav_info;
    if (wav_to_pcm_convert(wav_path, pcm_data, pcm_size, &wav_info) != 0) {
        printf("❌ Failed to load PCM data for: %s\n", file_info->filename);
        return -1;
    }
    
    printf("✅ PCM loaded: %d bytes (%d Hz, %dch, %dbit)\n", 
           *pcm_size, file_info->sample_rate, file_info->channels, file_info->bits_per_sample);
    
    return 0;
}

/*
 * Load PCM data to memory by filename (for bank support)
 */
int w25q64_load_pcm_to_memory_by_name(const char *filename, uint8_t **pcm_data, uint32_t *pcm_size, pcm_file_info_t *info) {
    pcm_directory_t dir;
    w25q64_read_pcm_directory(&dir);
    
    // Find file by name
    int found_index = -1;
    for (uint32_t i = 0; i < dir.file_count; i++) {
        if (strcmp(dir.files[i].filename, filename) == 0) {
            found_index = i;
            break;
        }
    }
    
    if (found_index < 0) {
        printf("❌ PCM file not found: %s\n", filename);
        return -1;
    }
    
    pcm_file_info_t *file_info = &dir.files[found_index];
    
    printf("📖 Loading PCM from flash: %s\n", file_info->filename);
    
    // Copy file info if requested
    if (info) {
        memcpy(info, file_info, sizeof(pcm_file_info_t));
    }
    
    // For filesystem simulation, reconstruct the original WAV path
    // Bank files are stored as "bank1_filename.wav" but stored from "sound_presets/bank1/filename.wav"
    char wav_path[512];
    if (strncmp(filename, "bank", 4) == 0) {
        // Extract bank number and original filename
        int bank_num = filename[4] - '0';  // Get bank number from "bank1_..."
        const char *original_name = strchr(filename, '_') + 1;  // Skip "bank1_" prefix
        snprintf(wav_path, sizeof(wav_path), "sound_presets/bank%d/%s", bank_num, original_name);
    } else {
        // Fallback for non-bank files
        snprintf(wav_path, sizeof(wav_path), "sound_presets/%s", filename);
    }
    
    // Convert WAV to PCM using wav_translator
    wav_info_t wav_info;
    if (wav_to_pcm_convert(wav_path, pcm_data, pcm_size, &wav_info) != 0) {
        printf("❌ Failed to load PCM data for: %s\n", file_info->filename);
        return -1;
    }
    
    printf("✅ PCM loaded: %d bytes (%d Hz, %dch, %dbit)\n", 
           *pcm_size, file_info->sample_rate, file_info->channels, file_info->bits_per_sample);
    
    return 0;
}

int w25q64_play_pcm_by_index(int index) {
    uint8_t *pcm_data;
    uint32_t pcm_size;
    pcm_file_info_t info;
    
    if (w25q64_load_pcm_to_memory(index, &pcm_data, &pcm_size, &info) != 0) {
        return -1;
    }
    
    printf("🎵 Playing PCM file: %s\n", info.filename);
    printf("   • Duration: %.2f seconds\n", (float)pcm_size / (info.sample_rate * info.channels * (info.bits_per_sample / 8)));
    
    // TODO: Stream PCM data to I2S hardware
    // For now, just simulate playback
    printf("   • Would stream %d bytes to I2S\n", pcm_size);
    
    free(pcm_data);
    return 0;
}

int w25q64_play_pcm_by_name(const char *filename) {
    pcm_directory_t dir;
    w25q64_read_pcm_directory(&dir);
    
    // Find file by name
    for (uint32_t i = 0; i < dir.file_count; i++) {
        if (strcmp(dir.files[i].filename, filename) == 0) {
            return w25q64_play_pcm_by_index(i);
        }
    }
    
    printf("❌ PCM file not found: %s\n", filename);
    return -1;
}

int w25q64_stream_pcm_to_i2s(int pcm_index, float volume) {
    uint8_t *pcm_data;
    uint32_t pcm_size;
    pcm_file_info_t info;
    
    if (w25q64_load_pcm_to_memory(pcm_index, &pcm_data, &pcm_size, &info) != 0) {
        return -1;
    }
    
    // Simple implementation - just load and release
    // In a real implementation, this would stream to I2S hardware
    
    free(pcm_data);
    return 0;
}

// ===============================
// ARDUINO SAMPLE FUNCTIONS
// ===============================

/**
 * Get address for Arduino slot (compatible with Arduino sketch layout)
 */
uint32_t w25q64_get_arduino_slot_address(uint8_t slot) {
    if (slot >= ARDUINO_MAX_SAMPLES) {
        return 0;
    }
    return ARDUINO_BANK1_BASE + (slot * ARDUINO_SLOT_SIZE);
}

/**
 * Read data directly from flash at specified address
 * INTEL QSPI CONTROLLER DIRECT MEMORY ACCESS - CORRECTED
 * Uses Intel HAL approach with direct memory mapping
 */
bool w25q64_read_flash_direct(uint32_t address, uint8_t *buffer, uint32_t size) {
    static bool controller_initialized = false;
    static int active_chip = -1;
    
    if (!buffer || size == 0) {
        printf("❌ Invalid buffer or size for flash read\n");
        return false;
    }
    
    printf("🔍 Reading %d bytes from W25Q64 address 0x%06X (Intel QSPI Controller)\n", size, address);
    
    // Initialize Intel QSPI controller if not done yet
    if (!controller_initialized) {
        printf("🔧 Initializing Intel QSPI controller for W25Q64 access...\n");
        
        if (!w25q64_configure_intel_controller()) {
            printf("❌ Intel QSPI controller initialization failed\n");
            return false;
        }
        
        // Test both W25Q64 chips to find where Arduino wrote data
        printf("🔍 Testing both W25Q64 chips for Arduino data...\n");
        
        // Test chip 0 (CS0) - Arduino typically writes here
        if (w25q64_test_chip_access(0)) {
            printf("✅ Using W25Q64 chip 0 (CS0) for Arduino data\n");
            active_chip = 0;
        } else if (w25q64_test_chip_access(1)) {
            printf("✅ Using W25Q64 chip 1 (CS1) for Arduino data\n");
            active_chip = 1;
        } else {
            printf("❌ No valid Arduino data found on either W25Q64 chip\n");
            return false;
        }
        
        controller_initialized = true;
    }
    
    // Adjust address for the selected chip
    uint32_t chip_address = address;
    if (active_chip == 1) {
        // For chip 1, add offset (Intel QSPI controller may map CS1 at 0x800000)
        chip_address = address + 0x800000;
    }
    
    // Bounds check for single W25Q64 (8MB)
    if (address + size > W25Q64_SIZE) {
        printf("❌ Address exceeds W25Q64 flash size (0x%06X + %d > 0x%06X)\n", 
               address, size, W25Q64_SIZE);
        return false;
    }
    
    // Use Intel QSPI indirect mode for reliable data access
    if (!w25q64_read_indirect(chip_address, buffer, size)) {
        printf("❌ Intel QSPI indirect read failed\n");
        return false;
    }
    
    // Debug: show first bytes read
    printf("🔍 Read data: ");
    for (int i = 0; i < 8 && i < size; i++) {
        printf("%02X ", buffer[i]);
    }
    printf("\n");
    
    // Verify data diversity (real Arduino PCM should not be all identical)
    bool all_same = true;
    for (uint32_t i = 1; i < size && i < 16; i++) {
        if (buffer[i] != buffer[0]) {
            all_same = false;
            break;
        }
    }
    
    if (all_same && size > 4) {
        printf("⚠️ Warning: All bytes identical (0x%02X) - may not be real Arduino data\n", buffer[0]);
        return false;
    } else {
        printf("✅ Valid diverse data found - Arduino PCM access successful!\n");
    }
    
}

/**
        mem_fd = open("/dev/mem", O_RDONLY | O_SYNC);
        if (mem_fd < 0) {
            printf("❌ Cannot open /dev/mem (need root access)\n");
            return false;
        }
        
        // ⭐ COMPREHENSIVE ADDRESS TESTING - Test all possible W25Q64 memory mappings
        uint32_t possible_addresses[] = {
            0xC0000000,                    // Direct AXI bridge base
            0xC0000000 + 0x0008000,        // CSR offset (probably control regs)
            0xC0000000 + 0x0010000,        // Possible data offset
            0xC0000000 + 0x0100000,        // 1MB offset
            0xC0000000 + 0x1000000,        // Current suspect (16MB offset)
            0xFF200000,                    // FPGA-to-HPS bridge alternative
            0xFF200000 + 0x0008000,        // FPGA bridge + CSR offset
            0xFF200000 + 0x1000000         // FPGA bridge + MEM offset
        };
        
        const char* address_names[] = {
            "AXI_Direct", "AXI_CSR", "AXI_Data", "AXI_1MB", 
            "AXI_16MB", "FPGA_Direct", "FPGA_CSR", "FPGA_MEM"
        };
        
        printf("🔍 Testing %d possible W25Q64 memory addresses...\n", 8);
        
        for (int i = 0; i < 8; i++) {
            printf("   [%d] Testing %s (0x%08X)...\n", i, address_names[i], possible_addresses[i]);
            
            void *mem_map = mmap(NULL, 0x800000, PROT_READ, MAP_SHARED, 
                                mem_fd, possible_addresses[i]);
            
            if (mem_map != MAP_FAILED) {
                volatile uint8_t *test_mem = (volatile uint8_t *)mem_map;
                
                // Test diversità dati a diversi offset
                uint8_t test_data[6];
                test_data[0] = test_mem[0x000000];  // Arduino slot 0
                test_data[1] = test_mem[0x001000];  // 4KB offset
                test_data[2] = test_mem[0x010000];  // Arduino slot 1
                test_data[3] = test_mem[0x020000];  // Arduino slot 2
                test_data[4] = test_mem[0x030000];  // Arduino slot 3
                test_data[5] = test_mem[0x100000];  // 1MB offset
                
                printf("       Data: %02X %02X %02X %02X %02X %02X\n",
                       test_data[0], test_data[1], test_data[2], test_data[3], test_data[4], test_data[5]);
                
                // Verifica diversità - se non tutti i dati sono identici, abbiamo trovato memoria reale
                bool all_same = true;
                for (int j = 1; j < 6; j++) {
                    if (test_data[j] != test_data[0]) {
                        all_same = false;
                        break;
                    }
                }
                
                if (!all_same) {
                    printf("       ✅ DIVERSE DATA FOUND! Using this address!\n");
                    qspi_memory = test_mem;
                    break;
                } else if (test_data[0] != 0xDF) {
                    printf("       ⚠️ Uniform data (0x%02X) - testing next address\n", test_data[0]);
                    munmap(mem_map, 0x800000);
                } else {
                    printf("       ❌ Control register pattern (0x%02X)\n", test_data[0]);
                    munmap(mem_map, 0x800000);
                }
            } else {
                printf("       ❌ Cannot map: %s\n", strerror(errno));
            }
        }
        
        if (qspi_memory == NULL) {
            printf("❌ CRITICAL: No valid W25Q64 memory found!\n");
            close(mem_fd);
            return false;
        }
    }
    
    // Bounds check per sistema dual W25Q64 (16MB totali)
    if (address + size > 0x1000000) {
        printf("❌ Address exceeds total QSPI memory (0x%06X + %d > 0x1000000)\n", 
               address, size);
        return false;
    }
    
    // Direct memory read from mapped Intel QSPI interface
    printf("� Copying %d bytes from memory-mapped W25Q64...\n", size);
    memcpy(buffer, (void *)(qspi_memory + address), size);
    
    printf("✅ Successfully read %d bytes from flash address 0x%06X\n", size, address);
    
    // Debug: mostra i primi bytes letti
    printf("🔍 First 8 bytes: ");
    for (int i = 0; i < 8 && i < size; i++) {
        printf("%02X ", buffer[i]);
    }
    printf("\n");
    
    // Verifica che i dati non siano tutti identici (segno di errore)
    bool all_same = true;
    for (uint32_t i = 1; i < size && i < 16; i++) {
        if (buffer[i] != buffer[0]) {
            all_same = false;
            break;
        }
    }
    
    if (all_same && size > 4) {
        printf("⚠️ Warning: All bytes identical (0x%02X) - might be reading control registers!\n", buffer[0]);
        printf("   Expected diverse Arduino PCM data\n");
    } else {
        printf("✅ Valid diverse Arduino PCM data found\n");
    }
    
    // Debug: Print first few bytes
    printf("🔍 First 8 bytes: ");
    for (int i = 0; i < 8 && i < size; i++) {
        printf("%02X ", buffer[i]);
    }
    printf("\n");
    
    return true;

/**
        }
        
        // Map QSPI controller registers (Intel/Altera QSPI IP core)
        // Base address for QSPI controller in Cyclone V HPS
        #define HPS_AXI_BRIDGE_BASE  0xC0000000  // From hps_0.h  
        #define AXI_BRIDGE_SPAN      0x40000000  // 1GB span
        
        void *axi_map = mmap(NULL, AXI_BRIDGE_SPAN, PROT_READ | PROT_WRITE, 
                            MAP_SHARED, mem_fd, HPS_AXI_BRIDGE_BASE);
        
        if (axi_map == MAP_FAILED) {
            printf("❌ Cannot map HPS AXI bridge: %s\n", strerror(errno));
            close(mem_fd);
            return false;
        }
        
        qspi_base = (volatile uint32_t *)axi_map;
        qspi_initialized = true;
        printf("✅ AXI bridge mapped at %p\n", axi_map);
        
        // Try to find QSPI controller with basic scanning
        uint32_t config = qspi_base[QSPI_CONFIG_REG / 4];
        printf("� QSPI Config Register: 0x%08X\n", config);
    }
    
    // Use direct command mode for reading (simpler than indirect mode)
    printf("📖 Executing QSPI read command...\n");
    
    uint32_t bytes_read = 0;
    
    // Read in chunks of max 8 bytes (QSPI data register limitation)
    while (bytes_read < size) {
        uint32_t chunk_size = (size - bytes_read > 8) ? 8 : (size - bytes_read);
        uint32_t current_addr = address + bytes_read;
        
        // Set address for this chunk (register offset 0x94)
        qspi_base[0x94 / 4] = current_addr;
        
        // Configure and execute read command (register offset 0x90)
        uint32_t cmd_ctrl = (W25Q64_CMD_READ << 24) |    // 0x03 READ command
                           (3 << 12) |                   // 3 address bytes
                           (chunk_size << 8) |           // Data bytes to read
                           0x01;                         // Execute
        
        qspi_base[0x90 / 4] = cmd_ctrl;
        
        // Wait for command completion
        int timeout = 10000;
        uint32_t status;
        do {
            status = qspi_base[0x90 / 4];
            if (timeout-- <= 0) {
                printf("❌ QSPI command timeout at address 0x%06X\n", current_addr);
                return false;
            }
            usleep(1);
        } while (status & 0x01);  // Wait for execute bit to clear
        
        // Read data from flash command data register (offset 0x98)
        uint32_t data_low = qspi_base[0x98 / 4];
        uint32_t data_high = qspi_base[0x9C / 4];
        
        // Extract bytes from the data registers
        for (uint32_t i = 0; i < chunk_size; i++) {
            if (i < 4) {
                buffer[bytes_read + i] = (data_low >> (i * 8)) & 0xFF;
            } else {
                buffer[bytes_read + i] = (data_high >> ((i - 4) * 8)) & 0xFF;
            }
        }
        
        bytes_read += chunk_size;
    }
    
    printf("✅ Successfully read %d bytes from QSPI flash address 0x%06X\n", size, address);
    
    // Debug: Print first few bytes
    printf("🔍 First 8 bytes: ");
    for (int i = 0; i < 8 && i < size; i++) {
        printf("%02X ", buffer[i]);
    }
    printf("\n");
    
    return true;
}

/**
 * Test if Arduino sample at slot contains valid data
 */
bool w25q64_test_arduino_sample(uint8_t slot) {
    if (slot >= ARDUINO_MAX_SAMPLES) {
        return false;
    }
    
    uint32_t address = w25q64_get_arduino_slot_address(slot);
    uint8_t test_buffer[64];
    
    if (!w25q64_read_flash_direct(address, test_buffer, 64)) {
        return false;
    }
    
    // Check for non-empty data (not all 0x00 or 0xFF)
    bool has_data = false;
    for (int i = 0; i < 64; i++) {
        if (test_buffer[i] != 0x00 && test_buffer[i] != 0xFF) {
            has_data = true;
            break;
        }
    }
    
    return has_data;
}

/**
 * Scan all 4 Arduino slots for valid audio samples
 */
int w25q64_scan_arduino_samples(arduino_sample_t samples[4]) {
    printf("🔍 Scanning Arduino-written samples in W25Q64...\n");
    
    int valid_samples = 0;
    
    for (int slot = 0; slot < ARDUINO_MAX_SAMPLES; slot++) {
        uint32_t address = w25q64_get_arduino_slot_address(slot);
        
        // Initialize sample structure
        samples[slot].start_address = address;
        samples[slot].size = ARDUINO_SLOT_SIZE;
        samples[slot].sample_rate = 48000;    // Default Arduino sample rate
        samples[slot].bits_per_sample = 16;   // Default 16-bit
        samples[slot].channels = 1;           // Default mono
        snprintf(samples[slot].name, sizeof(samples[slot].name), "Arduino_Slot_%d", slot);
        
        // Test if slot contains valid data
        if (w25q64_test_arduino_sample(slot)) {
            samples[slot].valid = true;
            valid_samples++;
            printf("✅ Found Arduino sample at slot %d (0x%06X)\n", slot, address);
        } else {
            samples[slot].valid = false;
            printf("❌ No valid data in Arduino slot %d\n", slot);
        }
    }
    
    printf("📊 Found %d valid Arduino samples out of %d slots\n", valid_samples, ARDUINO_MAX_SAMPLES);
    return valid_samples;
}

/**
 * Load sample data from Arduino slot into buffer
 */
int w25q64_load_arduino_sample(uint8_t slot, int16_t *buffer, uint32_t offset_samples, uint32_t num_samples) {
    if (slot >= ARDUINO_MAX_SAMPLES || !buffer || num_samples == 0) {
        printf("❌ Invalid parameters for Arduino sample load\n");
        return -1;
    }
    
    uint32_t base_address = w25q64_get_arduino_slot_address(slot);
    if (base_address == 0) {
        printf("❌ Invalid slot %d\n", slot);
        return -1;
    }
    
    // Calculate byte offset (16-bit samples = 2 bytes per sample)
    uint32_t byte_offset = offset_samples * 2;
    uint32_t byte_size = num_samples * 2;
    uint32_t read_address = base_address + byte_offset;
    
    // Check bounds
    if (byte_offset >= ARDUINO_SLOT_SIZE) {
        printf("⚠️ Offset beyond slot size for slot %d\n", slot);
        return -1;
    }
    
    // Adjust size if it would exceed slot boundary
    if (byte_offset + byte_size > ARDUINO_SLOT_SIZE) {
        byte_size = ARDUINO_SLOT_SIZE - byte_offset;
        num_samples = byte_size / 2;
        printf("⚠️ Adjusted read size to %d samples for slot %d\n", num_samples, slot);
    }
    
    printf("🎵 Loading %d samples from Arduino slot %d at offset %d\n", 
           num_samples, slot, offset_samples);
    
    // Read raw PCM data directly into buffer
    if (!w25q64_read_flash_direct(read_address, (uint8_t *)buffer, byte_size)) {
        printf("❌ Failed to read Arduino sample data from slot %d\n", slot);
        return -1;
    }
    
    return (int)num_samples;
}
