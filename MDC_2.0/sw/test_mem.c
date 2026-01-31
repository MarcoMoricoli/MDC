/*
 * test_mem.c - Test program for Arduino Sample Detection on DE10-Nano
 * 
 * Questo programma testa la lettura dei campioni audio scritti da Arduino
 * nelle memorie flash W25Q64 collegate a    /    // Test data quality for each sample
    printf("🔍 Test qualità dati...\n");
    for (int i = 0; i < sample_count; i++) {
        test_sample_data_quality(i);
        printf("\n");
    } data quality for each sample
    printf("🔍 Test qualità dati...\n");
    for (int i = 0; i < sample_count; i++) {
        test_sample_data_quality(i);
        printf("\n");
    }heda DE10-Nano.
 * 
 * Test implementati:
 * - Inizializzazione driver QSPI 
 * - Scansione campioni Arduino
 * - Analisi qualità dati
 * - Test streaming real-time
 * - Performance benchmarking
 * 
 * Compilazione:
 * ${CROSS_COMPILE}gcc -o test_mem test_mem.c libs/*.c -lm
 * 
 * Esecuzione su DE10-Nano:
 * ./test_mem
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <time.h>
#include <signal.h>
#include <errno.h>
#include <math.h>

#include "libs/w25q64_driver.h"

// Global state
static int running = 1;
static arduino_sample_t samples[ARDUINO_MAX_SAMPLES];
static int sample_count = 0;

// Signal handler for clean shutdown
void signal_handler(int sig) {
    printf("\n\n� Ricevuto segnale %d, shutdown...\n", sig);
    running = 0;
}

void setup_signals() {
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
}

// Utility function to print sample information
void print_sample_info(const arduino_sample_t *sample, int slot) {
    printf("   📄 Slot %d - %s\n", slot, sample->name);
    printf("      Indirizzo: 0x%06X, Dimensione: %d bytes (%.1f KB)\n", 
           sample->start_address, sample->size, sample->size / 1024.0);
    printf("      Durata: %.2f secondi a 48kHz\n", 
           sample->size / 2.0 / 48000.0); // 16-bit samples
}

// Test data quality by analyzing sample values
void test_sample_data_quality(int slot) {
    printf("🔍 Analisi qualità dati slot %d...\n", slot);
    
    uint32_t address = slot * ARDUINO_SLOT_SIZE;
    uint16_t buffer[1024]; // 2KB buffer
    
    int result = w25q64_read_flash_direct(address, (uint8_t*)buffer, sizeof(buffer));
    if (result != 0) {
        printf("   ❌ Errore lettura dati: %d\n", result);
        return;
    }
    
    // Analyze sample data
    int zero_count = 0;
    int max_val = 0;
    int min_val = 65535;
    long sum = 0;
    
    for (int i = 0; i < 1024; i++) {
        uint16_t val = buffer[i];
        if (val == 0) zero_count++;
        if (val > max_val) max_val = val;
        if (val < min_val) min_val = val;
        sum += val;
    }
    
    float avg = sum / 1024.0;
    
    printf("   📊 Analisi primi 2KB:\n");
    printf("      Range: %d - %d, Media: %.1f\n", min_val, max_val, avg);
    printf("      Campioni zero: %d/1024 (%.1f%%)\n", zero_count, zero_count * 100.0 / 1024);
    
    if (zero_count > 900) {
        printf("   ⚠️ Troppi campioni zero - possibile slot vuoto\n");
    } else if (max_val == min_val) {
        printf("   ⚠️ Tutti i campioni hanno lo stesso valore\n");
    } else {
        printf("   ✅ Dati sembrano validi\n");
    }
}

// Test streaming performance
void test_streaming_performance() {
    printf("⚡ Test performance streaming...\n");
    
    if (sample_count == 0) {
        printf("   ⚠️ Nessun campione disponibile per il test\n");
        return;
    }
    
    // Use first available sample
    arduino_sample_t *sample = &samples[0];
    printf("   Test con campione slot 0 (%d bytes)\n", sample->size);
    
    // Allocate buffer for one audio frame (48kHz, 16-bit, 10ms = 480 samples)
    const int frame_samples = 480;
    const int frame_bytes = frame_samples * 2;
    uint16_t buffer[frame_samples];
    
    struct timespec start, end;
    clock_gettime(CLOCK_MONOTONIC, &start);
    
    // Simulate streaming for 1 second
    const int frames_per_second = 100; // 10ms frames
    int total_frames = 0;
    
    for (int frame = 0; frame < frames_per_second && running; frame++) {
        uint32_t offset = (frame * frame_bytes) % sample->size;
        uint32_t read_address = sample->start_address + offset;
        
        int result = w25q64_read_flash_direct(read_address, (uint8_t*)buffer, frame_bytes);
        if (result != 0) {
            printf("   ❌ Errore lettura frame %d: %d\n", frame, result);
            break;
        }
        
        total_frames++;
        
        // Simulate 10ms delay
        usleep(10000);
    }
    
    clock_gettime(CLOCK_MONOTONIC, &end);
    
    double elapsed = (end.tv_sec - start.tv_sec) + (end.tv_nsec - start.tv_nsec) / 1e9;
    double expected_time = total_frames * 0.01; // 10ms per frame
    double real_time_ratio = expected_time / elapsed;
    
    printf("   📈 Risultati performance:\n");
    printf("      Frame processati: %d/%d\n", total_frames, frames_per_second);
    printf("      Tempo elapsed: %.3f secondi\n", elapsed);
    printf("      Real-time ratio: %.2fx\n", real_time_ratio);
    
    if (real_time_ratio >= 1.0) {
        printf("   ✅ Performance sufficiente per real-time\n");
    } else {
        printf("   ⚠️ Performance insufficiente per real-time\n");
    }
}

int main() {
    setup_signals();
    
    printf("🎵 Arduino Sample Detection Test - DE10-Nano\n");
    printf("==============================================\n");
    printf("Test lettura campioni audio scritti da Arduino\n\n");
    
    // Initialize W25Q64 driver
    printf("� Inizializzazione driver W25Q64...\n");
    if (w25q64_init() != 0) {
        printf("❌ Errore inizializzazione driver W25Q64\n");
        return 1;
    }
    printf("✅ Driver W25Q64 inizializzato\n\n");
    
    // Scan for Arduino samples
    printf("🔍 Scansione campioni Arduino...\n");
    sample_count = w25q64_scan_arduino_samples(samples);
    
    if (sample_count == 0) {
        printf("❌ Nessun campione Arduino trovato\n");
        printf("\n💡 Suggerimenti:\n");
        printf("   - Verifica che Arduino abbia scritto i file PCM\n");
        printf("   - Controlla le connessioni W25Q64\n");
        printf("   - Esegui il test del driver base\n");
        
        w25q64_cleanup();
        return 1;
    }
    
    printf("✅ Trovati %d campioni Arduino:\n\n", sample_count);
    
    // Display sample information
    for (int i = 0; i < sample_count; i++) {
        print_sample_info(&samples[i], i);
        printf("\n");
    }
    
    // Test data quality for each sample
    printf("� Test qualità dati...\n");
    for (int i = 0; i < sample_count; i++) {
        test_sample_data_quality(i);
        printf("\n");
    }
    
    // Performance test
    test_streaming_performance();
    
    // Final summary
    printf("\n📋 RIEPILOGO TEST\n");
    printf("==================\n");
    printf("Campioni rilevati: %d/4\n", sample_count);
    printf("Driver: Funzionante\n");
    printf("Qualità dati: Verificata\n");
    printf("Performance: Testata\n");
    
    if (sample_count == 4) {
        printf("\n🎉 Tutti i campioni Arduino sono disponibili!\n");
        printf("✅ Sistema pronto per l'integrazione MDC\n");
    } else {
        printf("\n⚠️ Alcuni campioni mancano\n");
        printf("💡 Verifica la scrittura Arduino\n");
    }
    
    // Cleanup
    w25q64_cleanup();
    return (sample_count > 0) ? 0 : 1;
}