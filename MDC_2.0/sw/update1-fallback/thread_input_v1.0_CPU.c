/*
 * MDC Input Thread Implementation
 * Handles button input, switch debouncing, and input state management
 * Provides cached input state for the audio thread
 */

#include "MDC_lib.h"
#include "libs/button_driver.h"
#include "libs/adsr_envelope.h"  // Added for ADSR note on/off control
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <unistd.h>

// External variables from MDC_lib.c
extern pthread_mutex_t state_mutex;
extern volatile int keep_running;
extern volatile uint32_t cached_button_state;
extern volatile uint32_t cached_switch_state;
extern volatile int input_state_changed;

// External functions from MDC_lib.c
extern uint32_t mdc_read_switches(void);
extern void mdc_handle_switch_change(mdc_system_state_t* state, uint32_t prev_switches, uint32_t new_switches);
extern void mdc_request_display_update(void);
extern void mdc_notify_audio_thread(void);
extern void mdc_update_cached_input_state(uint32_t buttons, uint32_t switches);
extern uint32_t mdc_get_cached_button_state(void);
extern uint32_t mdc_get_cached_switch_state(void);
extern void mdc_handle_special_combinations(mdc_system_state_t* state);

// ===== INPUT & CONTROL THREAD FUNCTION =====
void* mdc_input_thread_func(void* arg) {
    mdc_system_state_t* state = (mdc_system_state_t*)arg;
    
    printf("🎛️ Input & Control thread started (buttons, switches, debouncing)\n");
    
    // Input processing variables
    uint32_t prev_switches = 0;
    uint32_t switch_debounce_counter = 0;
    uint32_t last_stable_switches = 0;
    uint32_t prev_buttons = 0;
    
    while (keep_running) {
        // ===== SWITCH PROCESSING =====
        uint32_t current_switches = mdc_read_switches();
        
        if (current_switches == last_stable_switches) {
            switch_debounce_counter++;
        } else {
            switch_debounce_counter = 0;
            last_stable_switches = current_switches;
        }
        
        // Process stable switch changes
        if (switch_debounce_counter >= 5 && current_switches != prev_switches) {
            pthread_mutex_lock(&state_mutex);
            mdc_handle_switch_change(state, prev_switches, current_switches);
            pthread_mutex_unlock(&state_mutex);
            prev_switches = current_switches;
            mdc_request_display_update();
            
            // Update cached state for audio thread
            mdc_update_cached_input_state(prev_buttons, current_switches);
        }
        
        // ===== BUTTON PROCESSING =====
        uint32_t current_buttons = get_pressed_notes_mask();
        if (current_buttons != prev_buttons) {
            
            // Handle ADSR note on/off events (only in synthesis mode)
            if (state->current_mode == 0 && state->adsr_enabled) { // Synthesis mode
                for (int note = 0; note < NUM_MUSICAL_KEYS; note++) {
                    uint32_t note_bit = (1 << note);
                    bool was_pressed = (prev_buttons & note_bit) != 0;
                    bool is_pressed = (current_buttons & note_bit) != 0;
                    
                    if (!was_pressed && is_pressed) {
                        // Note on
                        adsr_note_on(&state->adsr_envelope, note);
                    } else if (was_pressed && !is_pressed) {
                        // Note off
                        adsr_note_off(&state->adsr_envelope, note);
                    }
                }
            }
            
            prev_buttons = current_buttons;
            
            // Update cached state for audio thread
            mdc_update_cached_input_state(current_buttons, current_switches);
            
            // Handle special button combinations (ADSR presets, etc.)
            mdc_handle_special_combinations(state);
            
            // Log only significant button changes (only when pressing, not releasing)
            if (current_buttons > 0) {
                printf("🎹 Notes: ");
                for (int i = 0; i < NUM_MUSICAL_KEYS; i++) {
                    if (current_buttons & (1 << i)) printf("%d ", i);
                }
                printf("\n");
            }
        }
        
        // Check inputs at 1kHz (1ms intervals)
        usleep(1000);
        
        // Check shutdown every 10ms for fast response
        static int shutdown_check_counter = 0;
        shutdown_check_counter++;
        if (shutdown_check_counter >= 10) { // 10 * 1ms = 10ms
            shutdown_check_counter = 0;
            if (!keep_running) {
                printf("🔄 Input thread received shutdown signal\n");
                break;
            }
        }
    }
    
    printf("🎛️ Input & Control thread terminated\n");
    return NULL;
}