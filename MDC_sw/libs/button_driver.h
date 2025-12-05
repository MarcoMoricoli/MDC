/*
 * Button Driver for DE10-Nano FPGA
 * Handles GPIO button input via Lightweight AXI bridge
 */

#ifndef BUTTON_DRIVER_H_INCLUDED
#define BUTTON_DRIVER_H_INCLUDED

#include <stdint.h>

// Forward declaration per evitare dipendenze circolari - non ridefinire il typedef

// Musical key constants
#define NUM_MUSICAL_KEYS 12

// Function prototypes
int init_buttons(void);
uint32_t read_buttons(void);
uint32_t read_buttons_internal(void);  // Raw button reading for debug
uint32_t read_switches(void);  // Add switch reading function
void cleanup_buttons(void);
int check_button_press(int button_num);
uint32_t get_pressed_notes_mask();
int get_number_of_pressed_notes();
void handle_musical_buttons(void* state);
void reset_button_state(void);

// Musical note functions (use musical note indices 0-11)
int is_note_pressed(int note_index);
uint32_t get_pressed_notes_mask(void);

// DEBUG functions removed - use core functions only

// Musical constants
#define NUM_MUSICAL_KEYS 12

// Note names for debug
extern const char* note_names_debug[NUM_MUSICAL_KEYS];

// Mapping array: note[nota_musicale] = bit_hardware
// note[0]=DO → bit 11, note[1]=DO# → bit 9, ecc.
extern const int note_to_hw_bit[NUM_MUSICAL_KEYS];

// Button definitions - 12 musical keys
#define BUTTON_0    0   // DO
#define BUTTON_1    1   // DO#
#define BUTTON_2    2   // RE
#define BUTTON_3    3   // RE#
#define BUTTON_4    4   // MI
#define BUTTON_5    5   // FA
#define BUTTON_6    6   // FA#
#define BUTTON_7    7   // SOL
#define BUTTON_8    8   // SOL#
#define BUTTON_9    9   // LA
#define BUTTON_10   10  // LA#
#define BUTTON_11   11  // SI

// Switch definitions (from dipsw_pio)
#define SW_MODE_BIT    0   // Switch 0: mode selection
#define SW_WAVE_0_BIT  1   // Switch 1: wave selection bit 0
#define SW_WAVE_1_BIT  2   // Switch 2: wave selection bit 1

#endif /* BUTTON_DRIVER_H_INCLUDED */
