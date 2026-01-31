/*
 * Button Driver for DE10-Nano FPGA
 * Handles GPIO button input via Lightweight AXI bridge
 */

#include "button_driver.h"
#include "hps_0.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/mman.h>
#include <fcntl.h>

// Forward declaration to avoid circular dependency - will include main header later

// Note: All memory mapping constants are now defined in hps_0.h

// Global variables
static void *virtual_base = MAP_FAILED;
static void *button_base = NULL;
static void *switch_base = NULL;  // Add switch base pointer
static int fd = -1;
static uint32_t prev_button_state = 0;

// Forward declarations
uint32_t read_buttons_internal(void);  // Rimossa static per debug

// Initialize memory mapping for button access
int init_buttons(void) {
    if ((fd = open("/dev/mem", (O_RDWR | O_SYNC))) == -1) {
        printf("ERROR: could not open \"/dev/mem\"...\n");
        return -1;
    }
    
    // Map the AXI bridge space (buttons are on normal AXI bridge)
    virtual_base = mmap(NULL, HPS_AXI_BRIDGE_SPAN, 
                       (PROT_READ | PROT_WRITE), MAP_SHARED, 
                       fd, HPS_AXI_BRIDGE_BASE);
    if (virtual_base == MAP_FAILED) {
        printf("ERROR: mmap() failed...\n");
        close(fd);
        return -1;
    }
    
    // Calculate button base address within the mapped region
    button_base = virtual_base + (BUTTON_PIO_BASE & HPS_AXI_BRIDGE_MASK);
    
    // Calculate switch base address within the mapped region  
    switch_base = virtual_base + (DIPSW_PIO_BASE & HPS_AXI_BRIDGE_MASK);
    
    // Initialize previous state
    prev_button_state = read_buttons_internal();
    
    return 0;
}

// Internal function to read button states
uint32_t read_buttons_internal(void) {
    if (button_base == NULL) {
        return 0;
    }
    
    uint32_t button_data = *(volatile uint32_t *)(button_base + 0x0);
    uint32_t result = button_data & 0xFFF; // Mask to 12 bits for 12 musical keys
    
    return result;
}

// Read button states (returns bitmask of pressed buttons)
// Hardware logic: buttons connect pin to GND when pressed (active LOW)
// Raw hardware: not_pressed=1 (HIGH), pressed=0 (LOW)
// This function converts to positive logic: pressed=1, not_pressed=0
uint32_t read_buttons(void) {
    uint32_t raw_state = read_buttons_internal();
    
    // Invert the bits: 0 becomes 1, 1 becomes 0
    // Only consider the 12 bits for musical keys
    uint32_t inverted = (~raw_state) & 0xFFF;
    
    return inverted;
}

// Check if a specific button was just pressed (edge detection)
// Returns 1 if button was just pressed, 0 otherwise
int check_button_press(int button_num) {
    static uint32_t current_state_cache = 0;
    static int cache_valid = 0;
    
    if (button_num < 0 || button_num > 11) { // 12 buttons: 0-11
        return 0;
    }
    
    // Read current state only once per cycle
    if (!cache_valid) {
        current_state_cache = read_buttons();
        cache_valid = 1;
    }
    
    uint32_t button_mask = (1 << button_num);
    
    // Detect rising edge (transition from 0 to 1)
    int pressed = (current_state_cache & button_mask) && !(prev_button_state & button_mask);
    
    // If this is the last button (BUTTON_11), update state and reset cache
    if (button_num == 11) {
        prev_button_state = current_state_cache;
        cache_valid = 0;
    }
    
    return pressed;
}

// Reset button state to current state (consume current press)
void reset_button_state(void) {
    prev_button_state = read_buttons();
}

// Read switch states (stable hardware switches, not debounced)
uint32_t read_switches(void) {
    if (switch_base == NULL) {
        return 0;
    }
    
    uint32_t switch_data = *(volatile uint32_t *)(switch_base + 0x0);
    return switch_data & 0x7;  // 3-bit mask for 3 switches
}

// Check if a specific musical note is currently pressed
// note_index: 0=DO, 1=DO#, 2=RE, ..., 11=SI
int is_note_pressed(int note_index) {
    if (note_index < 0 || note_index >= NUM_MUSICAL_KEYS) {
        return 0;
    }
    
    uint32_t buttons = read_buttons();  // Questa funzione già converte la logica (pressed=1)
    int hw_bit = note_to_hw_bit[note_index];
    
    // Ora la logica è corretta: bit=1 significa premuto
    return (buttons & (1 << hw_bit)) ? 1 : 0;
}

// Get bitmask of all currently pressed notes (musical note indices, not hw bits)
uint32_t get_pressed_notes_mask(void) {
    uint32_t pressed_notes = 0;
    
    for (int note = 0; note < NUM_MUSICAL_KEYS; note++) {
        if (is_note_pressed(note)) {
            pressed_notes |= (1 << note);
        }
    }
    
    return pressed_notes;
}

// Cleanup memory mapping
void cleanup_buttons(void) {
    if (virtual_base != MAP_FAILED) {
        if (munmap(virtual_base, HPS_AXI_BRIDGE_SPAN) != 0) {
            printf("ERROR: munmap() failed...\n");
        }
        virtual_base = MAP_FAILED;
    }
    
    if (fd != -1) {
        close(fd);
        fd = -1;
    }
    
    // Reset pointers
    button_base = NULL;
    switch_base = NULL;
}

// ===== DEBUG FUNCTIONS =====

// Note names for debug (must match MDC_lib.c order)
const char* note_names_debug[NUM_MUSICAL_KEYS] = {
    "DO", "DO#", "RE", "RE#", "MI", "FA",
    "FA#", "SOL", "SOL#", "LA", "LA#", "SI"
};

// Mapping array: note[indice_nota_musicale] = bit_hardware_corrispondente
// Basato sui test di Marco:
// DO(0) → bit 11, DO#(1) → bit 9, RE(2) → bit 10, RE#(3) → bit 7
// MI(4) → bit 8, FA(5) → bit 6, FA#(6) → bit 4, SOL(7) → bit 5
// SOL#(8) → bit 2, LA(9) → bit 3, LA#(10) → bit 0, SI(11) → bit 1
const int note_to_hw_bit[NUM_MUSICAL_KEYS] = {
    11,  // DO (nota 0) → hardware bit 11
    9,   // DO# (nota 1) → hardware bit 9
    10,  // RE (nota 2) → hardware bit 10
    7,   // RE# (nota 3) → hardware bit 7
    8,   // MI (nota 4) → hardware bit 8
    6,   // FA (nota 5) → hardware bit 6
    4,   // FA# (nota 6) → hardware bit 4
    5,   // SOL (nota 7) → hardware bit 5
    2,   // SOL# (nota 8) → hardware bit 2
    3,   // LA (nota 9) → hardware bit 3
    0,   // LA# (nota 10) → hardware bit 0
    1    // SI (nota 11) → hardware bit 1
};

// Print current button state in binary and individual bits
void debug_print_button_state(uint32_t buttons) {
    printf("🔍 Raw HW state: 0x%03X (", buttons);
    for (int i = 11; i >= 0; i--) {
        printf("%d", (buttons >> i) & 1);
        if (i % 4 == 0 && i > 0) printf(" ");
    }
    printf(")\n");
    
    // Print individual pressed notes using musical mapping
    printf("🎹 Pressed notes: ");
    int any_pressed = 0;
    for (int note = 0; note < NUM_MUSICAL_KEYS; note++) {
        int hw_bit = note_to_hw_bit[note];
        if (buttons & (1 << hw_bit)) {  // Usa la stessa logica di read_buttons()
            printf("[%s=bit%d] ", note_names_debug[note], hw_bit);
            any_pressed = 1;
        }
    }
    if (!any_pressed) {
        printf("(none)");
    }
    printf("\n");
    
    // Show pressed notes mask
    uint32_t notes_mask = get_pressed_notes_mask();
    printf("🎵 Notes mask: 0x%03X\n", notes_mask);
}

// DEBUG FUNCTIONS REMOVED - use core button functions only

/*
 * High-level musical button handler that integrates with the main system state
 * This function should be called from the main loop to handle button input
 */
void handle_musical_buttons(void* state_ptr) {
    // Simplified stub - functionality moved to input thread
    // This function is kept for compatibility but does minimal work
    if (!state_ptr) {
        return;
    }
    // All actual button handling is now done in the input thread
}
