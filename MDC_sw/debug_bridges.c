#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <stdint.h>

#define HPS_AXI_BRIDGE_BASE   0xC0000000  // Normal bridge  
#define HPS_AXI_BRIDGE_SPAN   0x40000000  // 1GB

// Offsets dei tuoi componenti FPGA (dal device tree)
#define SYSID_OFFSET          0x00001000  // sysid_qsys
#define JTAG_UART_OFFSET      0x00002000  // jtag_uart
#define DIPSW_PIO_OFFSET      0x00004000  // dipsw_pio
#define BUTTON_PIO_OFFSET     0x00005000  // button_pio
#define I2C_0_OFFSET          0x00006000  // i2c_0
#define I2S_INTERFACE_OFFSET  0x00007000  // i2s_interface_0
#define I2C_1_OFFSET          0x00009000  // i2c_1

int main() {
    int fd;
    void *axi_base;
    
    printf("🔍 Testing Normal AXI Bridge and FPGA components...\n");
    
    fd = open("/dev/mem", O_RDWR | O_SYNC);
    if (fd == -1) {
        printf("❌ Cannot open /dev/mem\n");
        return -1;
    }
    
    // Test Normal AXI Bridge  
    printf("\n--- Testing Normal AXI Bridge (0xC0000000) ---\n");
    axi_base = mmap(NULL, HPS_AXI_BRIDGE_SPAN, PROT_READ | PROT_WRITE,
                    MAP_SHARED, fd, HPS_AXI_BRIDGE_BASE);
    if (axi_base == MAP_FAILED) {
        printf("❌ Cannot map Normal AXI bridge\n");
        close(fd);
        return -1;
    }
    
    printf("✅ Normal AXI bridge mapped at: %p\n", axi_base);
    
    // Test bridge base
    printf("\nTesting AXI bridge base (offset 0x0000)... ");
    fflush(stdout);
    volatile uint32_t *bridge_base = (volatile uint32_t*)axi_base;
    uint32_t val = *bridge_base;
    printf("SUCCESS: 0x%08X\n", val);
    
    // Test SYSID component
    printf("Testing SYSID (offset 0x1000)... ");
    fflush(stdout);
    volatile uint32_t *sysid = (volatile uint32_t*)((char*)axi_base + SYSID_OFFSET);
    val = *sysid;
    printf("SUCCESS: 0x%08X\n", val);
    
    // Test JTAG UART
    printf("Testing JTAG UART (offset 0x2000)... ");
    fflush(stdout);
    volatile uint32_t *jtag_uart = (volatile uint32_t*)((char*)axi_base + JTAG_UART_OFFSET);
    val = *jtag_uart;
    printf("SUCCESS: 0x%08X\n", val);
    
    // Test DIP Switches
    printf("Testing DIP Switches (offset 0x4000)... ");
    fflush(stdout);
    volatile uint32_t *dipsw = (volatile uint32_t*)((char*)axi_base + DIPSW_PIO_OFFSET);
    val = *dipsw;
    printf("SUCCESS: 0x%08X (DIP switches state)\n", val);
    
    // Test Push Buttons
    printf("Testing Push Buttons (offset 0x5000)... ");
    fflush(stdout);
    volatile uint32_t *buttons = (volatile uint32_t*)((char*)axi_base + BUTTON_PIO_OFFSET);
    val = *buttons;
    printf("SUCCESS: 0x%08X (Button state)\n", val);
    
    // Test I2C_0
    printf("Testing I2C_0 (offset 0x6000)... ");
    fflush(stdout);
    volatile uint32_t *i2c0 = (volatile uint32_t*)((char*)axi_base + I2C_0_OFFSET);
    val = *i2c0;
    printf("SUCCESS: 0x%08X\n", val);
    
    // Test I2S Interface
    printf("Testing I2S Interface (offset 0x7000)... ");
    fflush(stdout);
    volatile uint32_t *i2s = (volatile uint32_t*)((char*)axi_base + I2S_INTERFACE_OFFSET);
    val = *i2s;
    printf("SUCCESS: 0x%08X\n", val);
    
    // Test I2C_1
    printf("Testing I2C_1 (offset 0x9000)... ");
    fflush(stdout);
    volatile uint32_t *i2c1 = (volatile uint32_t*)((char*)axi_base + I2C_1_OFFSET);
    val = *i2c1;
    printf("SUCCESS: 0x%08X\n", val);
    
    munmap(axi_base, HPS_AXI_BRIDGE_SPAN);
    close(fd);
    
    printf("\n🎯 All FPGA components tested successfully!\n");
    printf("📍 Physical addresses tested:\n");
    printf("   • SYSID:      0x%08X\n", HPS_AXI_BRIDGE_BASE + SYSID_OFFSET);
    printf("   • JTAG UART:  0x%08X\n", HPS_AXI_BRIDGE_BASE + JTAG_UART_OFFSET);
    printf("   • DIP SW:     0x%08X\n", HPS_AXI_BRIDGE_BASE + DIPSW_PIO_OFFSET);
    printf("   • BUTTONS:    0x%08X\n", HPS_AXI_BRIDGE_BASE + BUTTON_PIO_OFFSET);
    printf("   • I2C_0:      0x%08X\n", HPS_AXI_BRIDGE_BASE + I2C_0_OFFSET);
    printf("   • I2S:        0x%08X\n", HPS_AXI_BRIDGE_BASE + I2S_INTERFACE_OFFSET);
    printf("   • I2C_1:      0x%08X\n", HPS_AXI_BRIDGE_BASE + I2C_1_OFFSET);
    
    return 0;
}