# MDC (Music Digital Controller) - Embedded Audio System

## Project Overview

Complete embedded audio processing system implemented on DE10-Nano SoC platform, featuring custom FPGA-based audio interfaces, real-time software synthesis, and comprehensive analog amplification. The project demonstrates hardware-software co-design with multi-protocol communication and real-time signal processing.

---

## System Architecture

### Platform
- **Hardware:** Terasic DE10-Nano SoC Development Board
  - **FPGA:** Intel Cyclone V (5CSEBA6U23I7) @ 50 MHz
  - **HPS:** ARM Cortex-A9 dual-core @ 800 MHz
  - **RAM:** 1GB DDR3
  - **Architecture:** Hardware-software co-design with AXI bridge

### Operational Modes
1. **WAV Mode:** Sample playback from flash memory
2. **SYNT Mode:** Real-time waveform synthesis (sine, square, triangle, sawtooth)

### Design Approach
- Modular architecture with centralized state management
- Real-time multi-threaded software on embedded Linux
- Custom VHDL IP cores for audio and peripherals
- Direct memory mapping for low-latency peripheral access

---

## Audio Processing Chain

### 1. Digital Audio Generation

**Synthesis Engine (SYNT Mode):**
- Real-time waveform generation: sine, square, triangle, sawtooth
- 48 kHz sample rate with 16-bit resolution
- Software-based synthesis with lookup tables
- ADSR (Attack, Decay, Sustain, Release) envelope modulation

**Sample Playback (WAV Mode):**
- PCM audio samples from flash memory
- 256-sample buffering for smooth playback
- Lock-free caching for real-time access
- Support for multiple banks and slots

### 2. Custom I2S Audio Interface (VHDL Implementation)

**Four-Module Architecture:**

#### AVALON_MM_I2S (Top-Level Controller)
- Avalon Memory-Mapped interface for HPS communication
- I2S protocol engine with precise timing control
- Control/status registers for configuration
- Sample data buffering and transmission

#### FIFO_AVALON (Audio Buffer)
- 256-entry deep FIFO for audio samples
- Avalon-MM write interface from HPS
- Read interface for I2S transmission
- Full/empty flags for flow control

#### CDC_FIFO_I2S (Clock Domain Crossing)
- Gray code synchronization between clock domains
- 50 MHz (FPGA) ↔ 48 kHz (audio) clock crossing
- Reliable asynchronous FIFO implementation
- Prevents metastability issues

#### I2S_DEBUG_MONITOR (Diagnostics)
- Real-time state monitoring
- Signal integrity verification
- Timing analysis support
- Development and debugging aid

**Clock Generation:**
- **MCK (Master Clock):** 12.288 MHz (256 × 48 kHz)
- **BCK (Bit Clock):** 3.072 MHz (64 × 48 kHz)
- **LRCK (LR Clock):** 48 kHz (sample rate)
- PLL-based stable clock generation

**I2S Protocol Implementation:**
- Standard I2S timing with left/right channel separation
- 16-bit sample transmission
- Proper setup/hold times
- PCM5102 DAC compatibility

### 3. Digital-to-Analog Conversion

**PCM5102 DAC:**
- High-performance audio DAC
- I2S digital input interface
- Differential voltage output
- Low THD+N (Total Harmonic Distortion + Noise)

**Performance Metrics:**
- Output voltage: 1.289 Vpp (64.5% of theoretical 2V)
- Reference voltage: 4.399V DC (97.8% of target 4.5V)
- Clean waveform reproduction across all synthesis modes

### 4. Analog Amplification Chain

**Pre-Amplification Stage:**
- **Op-Amp:** LM4562 dual operational amplifier
  - Channel 1: Audio signal amplification
  - Channel 2: Reference voltage generation (VREF = VCC/2)
- High-performance audio-grade specifications
- Low noise and distortion

**Power Amplification Stage:**
- **Configuration:** Class AB complementary symmetry (BD139/BD140) or Class D (LM386)
- **Implementations:**
  - **Option 1:** BD139 (NPN) + BD140 (PNP) discrete transistors with diode-based thermal compensation
  - **Option 2:** LM4562 + LM386 (Class D, improved efficiency and performance)
- **Output Power:** 5.10 mW into 8Ω speaker (current implementation)
- **Dual Outputs:** 8Ω speaker + 3.5mm audio jack

**Volume Control:**
- Analog potentiometer for user adjustment
- Pre-amplification stage attenuation
- Overall system gain: -7.08 dB

---

## Memory Subsystem

### Flash Memory Configuration

**Hardware:**
- 2× W25Q64 SPI flash chips (8MB each, 16MB total)
- Quad-SPI interface for high-speed access
- Parallel operation for increased bandwidth

**Memory Organization:**
- **Banks:** 4 banks (Bank 0-3)
- **Slots per Bank:** 32 slots
- **Slot Size:** 64 KB (256 samples × 256 bytes)
- **Total Capacity:** 128 slots across 8MB

**Access Method:**
- Intel Generic Quad SPI Controller II IP core
- Memory-mapped read operations
- Direct addressing from HPS software
- Efficient sequential access for audio streaming

### Flash Programming System

**Arduino-Based Programmer:**
- Custom Arduino firmware for flash writing
- Serial communication with host PC
- Bank and slot addressing
- Verification after write operations

---

## User Interface & Control

### Input System

**Musical Keyboard:**
- 12-key keyboard (chromatic scale: C-B)
- Hardware debouncing circuitry
- Direct GPIO connection to FPGA
- Intel PIO cores for state reading

**Mode Selection:**
- 3-position switch for operational modes
- WAV/SYNT selection
- Parameter control in different modes
- Debounced via software polling

### Display System

**Hardware:**
- SSD1306 OLED display (128×64 pixels, monochrome)
- I2C communication at 100 kHz
- 5V logic level compatible

**Graphics Engine Implementation:**
- Custom frame buffer management (1KB)
- Graphics primitives:
  - Pixel manipulation
  - Lines (Bresenham algorithm)
  - Rectangles (filled/outlined)
  - Circles
  - Text rendering (5×7 font)
- Double buffering for flicker-free updates
- Optimized bit-level operations

**Display Content:**
- Current mode indication (WAV/SYNT)
- Active note and octave
- Bank and slot selection
- ADSR envelope parameters
- Real-time status information

---

## Sensor Integration

### Capacitive Touch Sensing

**Hardware:**
- **Sensor:** FDC2112 capacitance-to-digital converter
- **Resolution:** 28-bit measurement
- **Communication:** I2C at 100 kHz
- **Channels:** 2 independent capacitive inputs

**Configuration Modes:**
- Ultra-High Resolution
- Conservative (balanced)
- Fast Response

**Application:**
- Real-time ADSR envelope modulation
- Expressive control over synthesis parameters
- Touch-based parameter adjustment
- 50 Hz sampling rate for responsive control

**Integration:**
- Dedicated software thread for FDC2112 polling
- I2C communication via Intel Avalon I2C IP
- Parameter mapping to ADSR stages
- Smooth interpolation for musical expression

---

## Multi-Protocol Communication System

### I2C Implementation

**Intel Avalon I2C IP Core:**
- Configurable FIFO depths per master
- Register-based control interface
- Comprehensive error handling
- Speed: Standard mode (100 kHz)

**I2C Masters Configuration:**
1. **FDC2112 Master:** 8-entry command/response FIFO
2. **SSD1306 Master:** 256-entry command/response FIFO (display intensive)

**Protocol Features:**
- START/STOP condition generation
- ACK/NACK handling
- Clock stretching support
- Multi-byte transactions

### SPI/QSPI System

**Intel Generic Quad SPI Controller II:**
- Quad-SPI for high-speed flash access
- Memory-mapped read interface
- Avalon-MM integration with HPS
- Direct addressing without protocol overhead

**Dual-Chip Configuration:**
- Parallel access to both flash chips
- Increased effective bandwidth
- Bank selection via addressing
- Seamless memory space

### Custom I2S Interface (Detailed)

**VHDL Implementation Highlights:**
- Fully custom design (not vendor IP)
- Precise timing control for audio applications
- Avalon-MM slave interface for HPS integration
- Multi-clock domain design with proper CDC

**Register Interface:**
- Control registers for start/stop/reset
- Status registers for FIFO state
- Data registers for sample transmission
- Debug registers for development

**Performance:**
- FIFO-based buffering reduces immediate CPU intervention
- Continuous streaming without underruns
- Moderate CPU overhead (polling-based, not true DMA)
- Reliable clock domain crossing

---

## Software Architecture

### Multi-Threaded Real-Time Design

**Thread Structure:**

#### 1. Audio Thread (Highest Priority)
- **Priority:** SCHED_FIFO 99 (real-time)
- **Rate:** 48 kHz (20.83 μs period)
- **Function:** 
  - Sample generation (SYNT) or retrieval (WAV)
  - ADSR envelope application
  - I2S FIFO feeding
  - Lock-free audio buffer access

#### 2. Input Processing Thread
- **Function:**
  - Keyboard scanning with debouncing
  - Mode switch reading
  - Note detection and pitch calculation
  - State machine management

#### 3. Pitch Control Thread
- **Rate:** 50 Hz (20 ms period)
- **Function:**
  - FDC2112 I2C communication
  - Capacitive data acquisition
  - ADSR parameter modulation
  - Smooth interpolation

#### 4. Display Management Thread
- **Rate:** Event-driven with condition variables
- **Function:**
  - OLED rendering updates
  - Graphics buffer management
  - I2C communication to SSD1306
  - UI state visualization

### Hardware Integration

**Direct Memory Access:**
- `/dev/mem` mapping for peripheral access
- AXI bridge utilization for FPGA-HPS communication
- Memory-mapped I/O for all custom IP cores
- Minimal kernel overhead

**Synchronization:**
- Mutex locks for shared state
- Condition variables for display updates
- Lock-free ring buffers for audio data
- Atomic operations where applicable

**System Calls:**
- `mmap()` for peripheral address space
- `pthread` for multi-threading
- `clock_nanosleep()` for precise timing
- Real-time scheduling policies

---

## Power Management

### Power Distribution

**Voltage Domains:**
1. **3.3V Digital:** FPGA, HPS, logic ICs
2. **3.3V Analog:** DAC, sensors, audio circuitry
3. **9V Audio:** Amplification stage (BD139/BD140)
4. **5V Display:** SSD1306 OLED

**Power Supply:**
- 12V DC adapter (1A rating, 12W maximum)
- Linear regulators for voltage conversion
- Separate analog/digital grounds for noise isolation

### Power Consumption Analysis

**Quartus Power Analyzer Results:**
- **FPGA Logic:** 0.54W
  - Core static: ~300 mW
  - Core dynamic: ~200 mW
  - I/O: ~40 mW
- **Peripherals:** ~0.15W
  - Flash memories
  - Sensors and display
  - DAC and amplification (idle)

**Total System:** ~0.69W (typical operation)

**Design Margin:** 12W supply / 0.69W consumption = 17.4× safety factor

---

## Performance Verification

### Audio Quality Metrics

**Waveform Fidelity:**
- Clean sine wave reproduction
- Square wave with sharp transitions
- Triangle wave with linear ramps
- Sawtooth wave with controlled slopes

**Frequency Accuracy:**
- Correct musical pitch across octaves
- Stable 48 kHz sample rate
- Minimal jitter and phase noise

**ADSR Envelope:**
- Smooth attack transitions
- Proper decay to sustain level
- Stable sustain plateau
- Controlled release timing

### Quantitative Measurements

**DAC Output:**
- Measured: 1.289 Vpp
- Theoretical: 2.0 Vpp (PCM5102 full scale)
- Utilization: 64.5%
- **Analysis:** Output lower than expected, potential gain adjustment needed

**Reference Voltage:**
- Target: 4.5V DC (VCC/2 for single-supply operation)
- Measured: 4.399V DC
- Accuracy: 97.8%
- **Analysis:** Excellent reference stability

**Speaker Power Delivery:**
- Output Power: 5.10 mW (into 8Ω)
- Current Utilization: 7.52% of amplifier capability
- Speaker Utilization: 1.02% of nominal 500mW
- **Analysis:** Conservative power levels, headroom for improvement

**System Gain:**
- Overall: -7.08 dB (attenuation)
- **Analysis:** Signal chain reduces amplitude, volume control compensates

### Functional Verification

✅ **Dual-Mode Operation:** Successful switching between WAV and SYNT

✅ **Protocol Communication:** Reliable I2C, SPI, I2S operation

✅ **Real-Time Performance:** Consistent 48 kHz audio generation

✅ **Capacitive Modulation:** Responsive ADSR control via touch sensing

✅ **User Interface:** Functional keyboard, display, and switch inputs

✅ **Memory Access:** Correct flash reading across all banks/slots

---

## Technical Achievements

### FPGA/HDL Design

✅ **Custom I2S Controller:**
- Complete VHDL implementation from scratch
- Four-module hierarchical architecture
- Clock domain crossing with Gray code synchronization
- Avalon-MM interface integration

✅ **FIFO Design:**
- 256-entry deep buffering
- Asynchronous read/write with separate clocks
- Full/empty flag generation
- Metastability-safe CDC implementation

✅ **IP Core Integration:**
- Intel QSPI Controller for flash memory
- Intel I2C Controller for peripherals
- Intel PIO for GPIO
- AXI bridge for HPS communication

### Software Engineering

✅ **Multi-Threaded Real-Time System:**
- SCHED_FIFO scheduling for audio priority
- Thread synchronization with mutexes
- Lock-free data structures for critical paths
- Precise timing with nanosleep

✅ **Hardware Abstraction:**
- Clean driver interfaces for all peripherals
- Memory-mapped I/O wrappers
- Protocol-specific communication layers
- Modular and maintainable code structure

✅ **Graphics Engine:**
- Custom frame buffer implementation
- Efficient bit manipulation
- Font rendering system
- Geometric primitive drawing

### Analog Circuit Design

✅ **Audio Amplification:**
- **Class AB implementation:** BD139/BD140 discrete transistors with proper biasing and thermal compensation
- **Alternative Class D design:** LM4562 + LM386 for improved efficiency
- Reference voltage generation (VREF = VCC/2)
- Output stage design with dual outputs

✅ **Signal Chain:**
- Low-noise pre-amplification
- Impedance matching
- Volume control integration
- Dual output configuration (speaker + jack)

### System Integration

✅ **Hardware-Software Co-Design:**
- FPGA IP cores with software drivers
- Real-time data flow management
- Peripheral communication protocols
- Complete embedded system

---

## Limitations & Future Improvements

### Current Limitations

⚠️ **Communication Architecture:**
- **Avalon Memory-Mapped used instead of Avalon Streaming**
- **Critical for display performance:** SSD1306 OLED would benefit significantly from Avalon Streaming
- CPU polling for peripheral status (not ideal for real-time)
- No DMA for FPGA-HPS communication (audio and display)
- Higher CPU overhead than necessary for I/O operations

⚠️ **Display Refresh Rate:**
- I2C bandwidth limits OLED update speed
- Frame rate constrained by 100 kHz I2C clock
- SPI alternative could improve performance

⚠️ **DAC Output Voltage:**
- 64.5% of theoretical maximum (1.289V vs 2.0V)
- Potential gain stage optimization needed
- Signal chain attenuation not fully compensated

⚠️ **Power Utilization:**
- Speaker power at 1.02% of nominal capacity
- Conservative amplification levels
- Opportunity for louder output

⚠️ **Audio Quality:**
- Square wave harmonic content could be improved
- Potential for additional filtering
- Synthesis algorithm optimization possible

### Proposed Improvements

#### Digital Pipeline & Communication (Critical Priority)

🔄 **DMA Integration:**
- Implement Avalon Streaming interface for peripherals (especially display)
- Add DMA controller for FPGA↔HPS data transfer
- Eliminate CPU polling overhead for I2C/SPI/I2S operations
- **Zero-copy data pipeline:** Direct hardware transfers without intermediate CPU buffers
- **Priority:** Display (SSD1306) would see most significant improvement in refresh rate

🔄 **Enhanced Real-Time Performance:**
- Interrupt-driven peripheral communication
- Reduce audio thread latency
- Optimize critical path execution
- Better CPU utilization and lower power consumption

🔄 **Display Upgrade:**
- Switch to SPI-based display for higher refresh rate
- Larger resolution (e.g., 128×128 or color display)
- Hardware-accelerated graphics with Avalon Streaming

#### Audio Hardware Enhancements

🔄 **Amplification Stage Upgrade:**
- **Replace Class AB (BD139/BD140) with Class D (LM4562 + LM386)**
- Improved efficiency (Class D vs Class AB)
- Lower THD+N (Total Harmonic Distortion + Noise)
- Increased output power capability
- Better thermal management

🔄 **DAC Signal Chain Optimization:**
- Increase DAC output voltage to full scale (2.0 Vpp)
- Optimize pre-amplifier gain stages
- Implement EQ or tone control
- Add compression/limiting

#### Feature Extensions

🔄 **Advanced Synthesis:**
- Wavetable synthesis with morphing
- FM (Frequency Modulation) synthesis
- Polyphonic capability (multiple voices)
- Effects processing (reverb, delay, chorus)

🔄 **Extended Connectivity:**
- MIDI input/output support
- USB audio interface
- Recording capability to flash
- Preset management system

---

## Project Files Structure

**Located in:** `Projects/MDC/`

### FPGA/VHDL Files
- **DE10_NANO_SoC_GHRD/** - Quartus project and HDL files
  - I2S controller modules (AVALON_MM_I2S, FIFO_AVALON, CDC_FIFO_I2S, I2S_DEBUG_MONITOR)
  - Qsys system integration
  - Pin assignments and constraints
  - PLL configurations

### Software Files
- **MDC_sw/** - Main embedded software (multiple versions)
  - Multi-threaded audio application
  - Peripheral drivers (I2C, SPI, I2S)
  - Graphics engine for OLED
  - Synthesis algorithms
  - State machine implementation

### Arduino Flash Programmer
- **Arduino_Audio_Playback/** - Flash memory writer
  - Serial communication interface
  - Bank/slot addressing
  - Write verification

### Documentation & Assets
- **EFES_final_project_report/** - Project documentation
- **Images/** - Schematics and diagrams
- **wavetables_48k_256samp.txt** - Sample waveform data
- Audio test files (sawtooth, square, triangle)

### Development Tools
- **.vscode/** - VSCode configuration
  - C/C++ properties
  - Launch configurations
  - Build settings

---

## Skills Demonstrated

### Digital Design & VHDL
- **Custom IP Core Development:** I2S controller from scratch
- **Clock Domain Crossing:** Gray code synchronization, metastability handling
- **FIFO Design:** Asynchronous buffering with proper flags
- **Protocol Implementation:** Precise timing control for I2S
- **IP Integration:** Avalon-MM, Intel IP cores, Qsys system

### Embedded Software
- **Real-Time Programming:** SCHED_FIFO, precise timing, thread priorities
- **Multi-Threading:** pthread, synchronization primitives, lock-free structures
- **Hardware Drivers:** Memory-mapped I/O, protocol communication
- **DSP Algorithms:** Waveform synthesis, ADSR envelopes
- **Embedded Linux:** Device tree, kernel interaction, system programming

### Communication Protocols
- **I2S:** Custom implementation with clock generation
- **I2C:** Multi-master configuration, FIFO-based communication
- **SPI/QSPI:** High-speed flash memory access
- **Avalon:** Memory-mapped and streaming interfaces

### Analog Electronics
- **Amplifier Design:** Class AB power stage, biasing, thermal compensation
- **Op-Amp Circuits:** Pre-amplification, reference generation, signal conditioning
- **Audio Signal Chain:** DAC interface, volume control, impedance matching
- **Power Distribution:** Multiple voltage domains, noise isolation

### System Integration
- **Hardware-Software Co-Design:** FPGA + HPS integration
- **Complete Product:** From audio generation to analog output
- **Performance Analysis:** Measurements, verification, optimization
- **Debugging:** Logic analyzer, oscilloscope, software profiling

---

## Course Context

**Course:** Electronics for Embedded Systems  
**Institution:** Politecnico di Torino  
**Academic Year:** 2024-2025  
**Platform:** Terasic DE10-Nano (Intel Cyclone V SoC)  
**Development Tools:** Quartus Prime, GCC ARM, ModelSim
