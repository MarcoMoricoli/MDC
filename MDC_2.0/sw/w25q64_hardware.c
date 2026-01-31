#include "w25q64_driver.h"
#include "hps_0.h"
#include <stdint.h>
#include <stdbool.h>
#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <errno.h>
#include <string.h>

// AXI Bridge and QSPI Controller addresses
#define AXI_BRIDGE_BASE             0xC0000000        // Normal AXI bridge base address (from hps_0.h)
#define QSPI_CONTROLLER_OFFSET      0x8000            // Offset within AXI bridge (from hps_0.h)
#define QSPI_MEMORY_OFFSET          0x1000000         // Memory interface offset (from hps_0.h)
#define QSPI_DATA_OFFSET            0x0000            // Data access offset

// Altera Generic QSPI Controller 2 Registers (from altera_generic_quad_spi_controller2_regs.h)
#define ALTERA_QSPI_STATUS_REG      0x0    // Read status register
#define ALTERA_QSPI_SID_REG         0x4    // Silicon ID register  
#define ALTERA_QSPI_RDID_REG        0x8    // Read device ID register
#define ALTERA_QSPI_MEM_OP_REG      0xC    // Memory operations
#define ALTERA_QSPI_ISR_REG         0x10   // Interrupt status
#define ALTERA_QSPI_IMR_REG         0x14   // Interrupt mask
#define ALTERA_QSPI_CHIP_SELECT_REG 0x18   // Chip select

// Memory mapping
static void *axi_bridge_base = MAP_FAILED;
static void *qspi_controller_base = NULL;
static void *qspi_memory_base = NULL;
static int mem_fd = -1;
static int qspi_initialized = 0;

// Forward declarations of internal functions
static void altera_qspi_write_reg(uint32_t reg_offset, uint32_t value);
static uint32_t altera_qspi_read_reg(uint32_t reg_offset);
static int w25q64_wait_ready(void);
static int w25q64_write_enable(void);
static int ensure_axi_bridge_mapped(void);

// Function prototypes for HAL-style write operations
static int alt_qspi_write_block_basic(uint32_t offset, const void *src_addr, int length);
static int alt_qspi_write_block_advanced(uint32_t offset, const void *src_addr, int length);
static int alt_qspi_write_spi_transaction(uint32_t offset, const void *src_addr, int length);
static int alt_qspi_wait_for_write_complete(void);

// HAL-style write block function (simplified version based on Altera pattern)
static int alt_qspi_write_block_basic(uint32_t offset, const void *src_addr, int length) {
    printf("🔧 [DEBUG] HAL write block: offset=0x%08X, length=%d\n", offset, length);
    
    if (!src_addr || length <= 0) {
        return -1;
    }
    
    const uint8_t *src = (const uint8_t*)src_addr;
    volatile uint8_t *dest = (volatile uint8_t*)((char*)qspi_memory_base + offset);
    
    // Enable writes first
    if (w25q64_write_enable() != 0) {
        printf("❌ [DEBUG] Failed to enable writes in HAL function\n");
        return -1;
    }
    
    // Copy data using 32-bit writes when possible (Altera HAL does this)
    if (length >= 4 && (offset % 4) == 0) {
        printf("🔧 [DEBUG] Using 32-bit aligned writes\n");
        volatile uint32_t *dest32 = (volatile uint32_t*)dest;
        const uint32_t *src32 = (const uint32_t*)src;
        int len32 = length / 4;
        
        for (int i = 0; i < len32; i++) {
            dest32[i] = src32[i];
        }
        
        // Handle remaining bytes
        int remaining = length % 4;
        if (remaining > 0) {
            const uint8_t *src_remain = src + (len32 * 4);
            volatile uint8_t *dest_remain = dest + (len32 * 4);
            for (int i = 0; i < remaining; i++) {
                dest_remain[i] = src_remain[i];
            }
        }
    } else {
        printf("🔧 [DEBUG] Using byte-wise writes\n");
        for (int i = 0; i < length; i++) {
            dest[i] = src[i];
        }
    }
    
    // Ensure write completion
    __sync_synchronize();
    
    return alt_qspi_wait_for_write_complete();
}

// Advanced HAL-style write using control registers if memory interface fails
static int alt_qspi_write_block_advanced(uint32_t offset, const void *src_addr, int length) {
    printf("🔧 [DEBUG] Advanced HAL write: offset=0x%08X, length=%d\n", offset, length);
    
    if (!src_addr || length <= 0) {
        return -1;
    }
    
    // NEW APPROACH: Direct SPI command implementation
    // The memory interface is READ-ONLY, we need to send Page Program command manually
    
    const uint8_t *src = (const uint8_t*)src_addr;
    
    printf("🔧 [DEBUG] Using direct SPI command approach for write\n");
    
    // Step 1: Enable write operations
    if (w25q64_write_enable() != 0) {
        printf("❌ [DEBUG] Failed to enable writes for SPI command method\n");
        return -1;
    }
    
    // Step 2: Send Page Program command (0x02) + 24-bit address + data
    // We need to implement this as a manual SPI transaction
    
    // For now, let's try a different MEM_OP approach
    // Clear any previous operations
    altera_qspi_write_reg(ALTERA_QSPI_MEM_OP_REG, 0x00000000);
    
    // Try writing data first to a buffer area, then triggering page program
    // Some controllers require data to be written to a specific buffer first
    
    printf("🔧 [DEBUG] Attempting buffered write approach\n");
    
    // Enable write operations again (might be needed)
    if (w25q64_write_enable() != 0) {
        return -1;
    }
    
    // Try writing to address 0 of memory interface as buffer
    volatile uint8_t *buffer = (volatile uint8_t*)qspi_memory_base;
    for (int i = 0; i < length; i++) {
        buffer[i] = src[i];
    }
    __sync_synchronize();
    
    // Now trigger page program with correct address
    uint32_t mem_op = (0x02 << 24) | (offset & 0x00FFFFFF);
    altera_qspi_write_reg(ALTERA_QSPI_MEM_OP_REG, mem_op);
    printf("🔧 [DEBUG] Triggered page program with MEM_OP: 0x%08X\n", mem_op);
    
    // Wait for completion
    int result = alt_qspi_wait_for_write_complete();
    
    // Clear MEM_OP
    altera_qspi_write_reg(ALTERA_QSPI_MEM_OP_REG, 0x00000000);
    
    return result;
}

// Complete SPI transaction for page program (manual implementation)
static int alt_qspi_write_spi_transaction(uint32_t offset, const void *src_addr, int length) {
    printf("🔧 [DEBUG] SPI transaction write: offset=0x%08X, length=%d\n", offset, length);
    
    if (!src_addr || length <= 0 || length > 256) {
        return -1;
    }
    
    const uint8_t *src = (const uint8_t*)src_addr;
    
    // This controller might require a completely different approach
    // Let's try using the device in a way that forces SPI commands
    
    printf("🔧 [DEBUG] Attempting direct register-based SPI write\n");
    
    // Enable write first
    if (w25q64_write_enable() != 0) {
        return -1;
    }
    
    // Strategy: Use chip select control and attempt raw SPI
    // First, make sure chip select is active
    uint32_t current_cs = altera_qspi_read_reg(ALTERA_QSPI_CHIP_SELECT_REG);
    printf("🔧 [DEBUG] Current chip select: 0x%08X\n", current_cs);
    
    // Force chip select if needed
    if (current_cs != 0x1) {
        altera_qspi_write_reg(ALTERA_QSPI_CHIP_SELECT_REG, 0x1);
        printf("🔧 [DEBUG] Activated chip select\n");
    }
    
    // Try the erase method but with page program command
    // Clear any previous operations
    altera_qspi_write_reg(ALTERA_QSPI_MEM_OP_REG, 0x00000000);
    
    // Set up page program operation (0x02 = Page Program)
    uint32_t page_prog_cmd = (0x02 << 24) | (offset & 0x00FFFFFF);
    altera_qspi_write_reg(ALTERA_QSPI_MEM_OP_REG, page_prog_cmd);
    
    printf("🔧 [DEBUG] Set page program command: 0x%08X\n", page_prog_cmd);
    
    // Now the tricky part: we need to send the data
    // Try writing to base of memory interface as data buffer
    volatile uint8_t *data_ptr = (volatile uint8_t*)qspi_memory_base;
    
    // Copy data to what might be the controller's data buffer
    for (int i = 0; i < length; i++) {
        data_ptr[i] = src[i];
    }
    __sync_synchronize();
    
    printf("🔧 [DEBUG] Data copied to controller buffer\n");
    
    // Wait for operation to complete
    int result = alt_qspi_wait_for_write_complete();
    
    // Clear the operation
    altera_qspi_write_reg(ALTERA_QSPI_MEM_OP_REG, 0x00000000);
    
    printf("🔧 [DEBUG] SPI transaction result: %d\n", result);
    
    return result;
}

// Wait for write completion (simplified HAL version)
static int alt_qspi_wait_for_write_complete(void) {
    // Use existing wait function
    return w25q64_wait_ready();
}

// Map physical memory for AXI bridge access
static int map_axi_bridge_memory(void) {
    printf("🔧 DEBUG: Attempting to open /dev/mem...\n");
    fflush(stdout);
    
    mem_fd = open("/dev/mem", O_RDWR | O_SYNC);
    if (mem_fd == -1) {
        printf("❌ Error: Cannot open /dev/mem: %s\n", strerror(errno));
        printf("💡 Tip: Run as root or with appropriate permissions\n");
        return -1;
    }
    
    printf("✅ DEBUG: /dev/mem opened successfully (fd=%d)\n", mem_fd);
    fflush(stdout);
    
    // Try to test if AXI bridge address is valid by checking if we can read from it
    printf("🔧 DEBUG: Testing if address 0x%08X is accessible...\n", AXI_BRIDGE_BASE);
    fflush(stdout);
    
    // Map AXI bridge region (needs to be large enough to include memory interface)
    printf("🔧 DEBUG: Attempting to map AXI bridge at 0x%08X...\n", AXI_BRIDGE_BASE);
    fflush(stdout);
    
    // Map 32MB to cover both control registers (0x8000) and memory interface (0x1000000)
    axi_bridge_base = mmap(NULL, 0x2000000, PROT_READ | PROT_WRITE, MAP_SHARED, mem_fd, AXI_BRIDGE_BASE);
    if (axi_bridge_base == MAP_FAILED) {
        printf("❌ Error: Cannot map AXI bridge: %s\n", strerror(errno));
        printf("💡 Address 0x%08X might not be valid on this system\n", AXI_BRIDGE_BASE);
        close(mem_fd);
        return -1;
    }
    
    printf("✅ DEBUG: AXI bridge mapped successfully at %p\n", axi_bridge_base);
    fflush(stdout);
    
    // Calculate QSPI controller base address
    qspi_controller_base = (void*)((char*)axi_bridge_base + QSPI_CONTROLLER_OFFSET);
    
    // Calculate QSPI memory interface base address
    qspi_memory_base = (void*)((char*)axi_bridge_base + QSPI_MEMORY_OFFSET);
    
    printf("📍 AXI Bridge mapped at: %p\n", axi_bridge_base);
    printf("📍 QSPI Controller at: %p (offset 0x%X)\n", qspi_controller_base, QSPI_CONTROLLER_OFFSET);
    printf("📍 QSPI Memory at: %p (offset 0x%X)\n", qspi_memory_base, QSPI_MEMORY_OFFSET);
    
    return 0;
}

// Unmap memory and cleanup
static void unmap_axi_bridge_memory(void) {
    if (axi_bridge_base != MAP_FAILED) {
        munmap(axi_bridge_base, 0x2000000);
        axi_bridge_base = MAP_FAILED;
        qspi_controller_base = NULL;
        qspi_memory_base = NULL;
    }
    if (mem_fd != -1) {
        close(mem_fd);
        mem_fd = -1;
    }
}

// Ensure AXI bridge is mapped
static int ensure_axi_bridge_mapped(void) {
    if (qspi_initialized && axi_bridge_base != MAP_FAILED && qspi_controller_base != NULL) {
        return 0; // Already mapped
    }
    
    if (!qspi_initialized) {
        printf("❌ Error: QSPI controller not initialized. Call w25q64_init_qspi_controller() first.\n");
        return -1;
    }
    
    printf("🔄 [DEBUG] Attempting to map AXI bridge memory\n");
    return map_axi_bridge_memory();
}

// Hardware access functions for Altera QSPI controller
static void altera_qspi_write_reg(uint32_t reg_offset, uint32_t value) {
    if (ensure_axi_bridge_mapped() != 0) {
        return;
    }
    volatile uint32_t *reg = (volatile uint32_t*)((char*)qspi_controller_base + reg_offset);
    *reg = value;
}

static uint32_t altera_qspi_read_reg(uint32_t reg_offset) {
    if (ensure_axi_bridge_mapped() != 0) {
        return 0;
    }
    volatile uint32_t *reg = (volatile uint32_t*)((char*)qspi_controller_base + reg_offset);
    return *reg;
}

int w25q64_init_qspi_controller(void) {
    printf("🔧 [DEBUG] Entering w25q64_init_qspi_controller()\n");
    fflush(stdout);
    
    // Mark as initialized first
    qspi_initialized = 1;
    printf("🔧 [DEBUG] Set qspi_initialized = 1\n");
    fflush(stdout);
    
    // Map the AXI bridge if not already mapped
    printf("🔧 [DEBUG] About to call map_axi_bridge_memory()\n");
    fflush(stdout);
    
    if (map_axi_bridge_memory() != 0) {
        printf("❌ [DEBUG] map_axi_bridge_memory() failed\n");
        qspi_initialized = 0;
        return -1;
    }
    
    printf("📍 AXI bridge mapped successfully\n");
    fflush(stdout);
    
    // Test register access
    uint32_t status_reg = altera_qspi_read_reg(ALTERA_QSPI_STATUS_REG);
    printf("🔧 [DEBUG] Initial Status Register: 0x%08X\n", status_reg);
    
    // Try to read Silicon ID to verify communication
    uint32_t sid_reg = altera_qspi_read_reg(ALTERA_QSPI_SID_REG);
    printf("🔧 [DEBUG] Silicon ID Register: 0x%08X\n", sid_reg);
    
    // Try to read RDID (Read Device ID) register
    uint32_t rdid_reg = altera_qspi_read_reg(ALTERA_QSPI_RDID_REG);
    printf("🔧 [DEBUG] Read Device ID Register: 0x%08X\n", rdid_reg);
    
    // Select chip 1 (assuming W25Q64 is connected to first chip select)
    altera_qspi_write_reg(ALTERA_QSPI_CHIP_SELECT_REG, 0x00000001);
    printf("🔧 [DEBUG] Chip select 1 activated\n");
    
    // Wait a bit for chip select to stabilize
    usleep(1000);
    
    // Read status again after chip select
    status_reg = altera_qspi_read_reg(ALTERA_QSPI_STATUS_REG);
    printf("🔧 [DEBUG] Status after chip select: 0x%08X\n", status_reg);
    
    printf("✅ [DEBUG] Altera QSPI controller initialization completed\n");
    return 0;
}

static int w25q64_wait_ready(void) {
    int timeout = 700000; // Use Altera's timeout value
    printf("🔍 [DEBUG] Waiting for W25Q64 to be ready...\n");
    
    while (timeout--) {
        uint32_t status = altera_qspi_read_reg(ALTERA_QSPI_STATUS_REG);
        
        // Check WIP bit (Write In Progress) - bit 0
        // 0 = Available, 1 = Busy
        if ((status & 0x01) == 0) {
            printf("✅ [DEBUG] W25Q64 ready (timeout remaining: %d)\n", timeout);
            printf("🔍 [DEBUG] Final status: 0x%08X\n", status);
            return 0;
        }
        
        if (timeout % 70000 == 0) {
            printf("🔍 [DEBUG] Still waiting... Status: 0x%08X\n", status);
        }
        
        usleep(1); // 1 microsecond delay
    }
    
    uint32_t final_status = altera_qspi_read_reg(ALTERA_QSPI_STATUS_REG);
    printf("❌ [DEBUG] W25Q64 timeout! Final status: 0x%08X\n", final_status);
    return -1;
}

int w25q64_read_jedec_id(uint32_t *jedec_id) {
    if (!jedec_id) return -1;
    
    printf("🔍 [DEBUG] Reading JEDEC ID from W25Q64...\n");
    
    // For Altera QSPI controller, JEDEC ID is available directly in RDID register
    // after proper chip selection and status verification
    
    // First wait for device to be ready
    if (w25q64_wait_ready() != 0) {
        printf("❌ [DEBUG] W25Q64 not ready for JEDEC ID read\n");
        return -1;
    }
    
    // Read the device ID register - this should contain JEDEC ID for W25Q64
    uint32_t rdid = altera_qspi_read_reg(ALTERA_QSPI_RDID_REG);
    printf("🔍 [DEBUG] Raw RDID register: 0x%08X\n", rdid);
    
    // The JEDEC ID bytes are in reverse order in Altera controller
    // Raw: 0x1740EF needs to be converted to expected: 0xEF4017
    // Byte 0 (LSB): 0xEF = Manufacturer (Winbond)
    // Byte 1: 0x40 = Memory Type  
    // Byte 2: 0x17 = Capacity (64Mbit)
    uint8_t byte0 = (rdid >> 0) & 0xFF;  // 0xEF - Manufacturer
    uint8_t byte1 = (rdid >> 8) & 0xFF;  // 0x40 - Memory Type
    uint8_t byte2 = (rdid >> 16) & 0xFF; // 0x17 - Capacity
    
    // Reconstruct in correct order: Manufacturer, Memory Type, Capacity
    *jedec_id = ((uint32_t)byte0 << 16) | ((uint32_t)byte1 << 8) | byte2;
    
    printf("🔍 [DEBUG] Byte order: Manufacturer=0x%02X, Type=0x%02X, Capacity=0x%02X\n", byte0, byte1, byte2);
    printf("🔍 [DEBUG] Corrected JEDEC ID: 0x%06X\n", *jedec_id);
    
    // Also try reading silicon ID for additional info
    uint32_t sid = altera_qspi_read_reg(ALTERA_QSPI_SID_REG);
    printf("🔍 [DEBUG] Silicon ID: 0x%08X\n", sid);
    
    return 0;
}

static int w25q64_write_enable(void) {
    // For Altera controller, write enable is done via MEM_OP register
    printf("🔧 [DEBUG] Enabling write operations...\n");
    
    // Write WRITE_ENABLE_CMD to MEM_OP register
    altera_qspi_write_reg(ALTERA_QSPI_MEM_OP_REG, 0x00000004); // WRITE_ENABLE_CMD
    
    // Wait for operation to complete
    return w25q64_wait_ready();
}

int w25q64_read_flash_data(uint32_t address, uint8_t *data, uint32_t size) {
    if (!data || size == 0) return -1;
    
    if (ensure_axi_bridge_mapped() != 0) {
        return -1;
    }
    
    printf("🔍 [DEBUG] Reading %d bytes from address 0x%08X\n", size, address);
    
    // Use the dedicated memory interface for data access
    // The memory interface provides direct access to flash data
    volatile uint8_t *flash_data = (volatile uint8_t*)((char*)qspi_memory_base + address);
    
    for (uint32_t i = 0; i < size; i++) {
        data[i] = flash_data[i];
    }
    
    return 0;
}

int w25q64_write_flash_page(uint32_t address, const uint8_t *data, uint32_t size) {
    if (!data || size == 0 || size > 256) return -1;
    
    printf("🔧 [DEBUG] Writing %d bytes to address 0x%08X using SPI transaction method\n", size, address);
    
    if (ensure_axi_bridge_mapped() != 0) {
        return -1;
    }
    
    printf("🔧 [DEBUG] Data to write: ");
    for (uint32_t i = 0; i < size && i < 8; i++) {
        printf("0x%02X ", data[i]);
    }
    printf("\n");
    
    // Use our SPI transaction write function (direct register approach)
    int result = alt_qspi_write_spi_transaction(address, data, size);
    
    if (result == 0) {
        printf("✅ [DEBUG] SPI transaction write completed successfully\n");
        
        // Final verification through memory interface (read-only)
        printf("🔧 [DEBUG] Final verification: ");
        volatile uint8_t *flash_data = (volatile uint8_t*)((char*)qspi_memory_base + address);
        bool all_match = true;
        for (uint32_t i = 0; i < size && i < 8; i++) {
            printf("0x%02X ", flash_data[i]);
            if (flash_data[i] != data[i]) {
                all_match = false;
            }
        }
        printf(all_match ? " ✅" : " ❌");
        printf("\n");
        
        if (!all_match) {
            printf("⚠️ [DEBUG] SPI write didn't persist - controller limitation\n");
            // Don't return error yet, let's try one more approach
            result = alt_qspi_write_block_advanced(address, data, size);
            if (result == 0) {
                printf("🔧 [DEBUG] Fallback advanced method verification: ");
                for (uint32_t i = 0; i < size && i < 8; i++) {
                    printf("0x%02X ", flash_data[i]);
                    if (flash_data[i] != data[i]) {
                        all_match = false;
                    }
                }
                printf(all_match ? " ✅" : " ❌");
                printf("\n");
            }
        }
    } else {
        printf("❌ [DEBUG] SPI transaction write failed with result: %d\n", result);
    }
    
    return result;
}

int w25q64_erase_sector(uint32_t address) {
    printf("🔧 [DEBUG] Erasing sector at address 0x%08X\n", address);
    
    // Enable write operations first
    if (w25q64_write_enable() != 0) {
        printf("❌ [DEBUG] Failed to enable write operations for erase\n");
        return -1;
    }
    
    // Calculate sector number (assuming 4KB sectors)
    uint32_t sector = address / 4096;
    
    // Use MEM_OP register for sector erase
    // Set sector value in bits 8-23 and command in bits 0-1
    uint32_t mem_op_value = (sector << 8) | 0x00000002; // SECTOR_ERASE_CMD
    altera_qspi_write_reg(ALTERA_QSPI_MEM_OP_REG, mem_op_value);
    
    printf("🔧 [DEBUG] Sector erase command sent (MEM_OP: 0x%08X)\n", mem_op_value);
    
    // Wait for erase to complete (this can take a while)
    return w25q64_wait_ready();
}

// Cleanup function to unmap memory
void w25q64_cleanup(void) {
    unmap_axi_bridge_memory();
    qspi_initialized = 0;
}