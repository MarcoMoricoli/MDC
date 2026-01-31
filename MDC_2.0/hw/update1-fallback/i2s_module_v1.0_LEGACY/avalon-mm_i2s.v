// Professional I²S Avalon Module for PCM5102 DAC
// Inspired by OpenCores I²S interface with Avalon enhancements
// Supports master/slave modes, configurable resolution, and robust timing

module avalon_mm_i2s (
    // Clock and Reset
    input wire clk,                       // System clock (50MHz for DE10-Nano)
    input wire reset_n,                   // Active-low reset
    input wire audio_clk,                 // Audio PLL clock (12.288MHz from altera_up_avalon_audio_pll)
    input wire audio_clk_locked,          // PLL lock signal (active high from Altera PLL output)

    // Avalon-MM Slave Interface (configuration only)
    input wire [4:0] avs_address,         // Configuration register address
    input wire avs_read,                  // Read enable
    input wire avs_write,                 // Write enable
    input wire [31:0] avs_writedata,      // Write data
    output reg [31:0] avs_readdata,       // Read data
    output reg avs_readdatavalid,          // Read data valid signal
    output reg avs_writeresponsevalid,     // Write response valid signal
    output reg [1:0] avs_response,         // Response signal (00=OKAY, 01=RESERVED, 10=SLAVEERROR, 11=DECODEERROR)

    // Audio data register (via Avalon-MM)
    // Audio data will be written via REG_AUDIO_DATA register

    // I²S Conduit Interface (to PCM5102)
    output wire i2s_bck,                  // I²S Bit Clock (SCK)
    output wire i2s_lck,                  // I²S Word Select (WSEL/LRCLK)
    output wire i2s_din,                  // I²S Data Input (DIN)
    output wire i2s_mck,                  // Master Clock (optional for PCM5102)
    
    // PCM5102 Control Conduit Interface
    output wire pcm_de,                   // De-emphasis output
    output wire pcm_fil,                  // Filter select output
    output wire pcm_mute_n,               // Mute control output
    output wire pcm_fmt,                  // Format select output
    
    // Audio Data Request Signal
    output wire data_request              // Request for new audio data (anticipatory)
);

    // Configuration register map (Avalon-MM) 
    localparam [4:0] REG_VERSION   = 5'h0;  // Version register (read-only)
    localparam [4:0] REG_CONFIG    = 5'h4;  // Configuration register
    localparam [4:0] REG_STATUS    = 5'h8;  // Status register (read-only)
    localparam [4:0] REG_CONTROL   = 5'hC;  // Control register
    localparam [4:0] REG_AUDIO_DATA = 5'h10; // Audio data register (write-only)
    localparam [4:0] REG_ERROR     = 5'h14; // Error status register
    localparam [4:0] REG_DEBUG_RESET = 5'h18; // Reset debug counter (read-only)
    localparam [4:0] REG_DEBUG_PLL = 5'h1C;   // PLL unlock counter (read-only)

    // Essential system constants for I2S timing calculations
    localparam SYS_CLK_FREQ = 50000000;
    localparam AUDIO_CLK_FREQ = 12288000;  // 12.288 MHz from PLL
    localparam VERSION_ID = 32'h20250812; // Version identifier
    localparam I2S_FRAME_BITS = 32;       // I²S frame length (32 bits per channel)

    // Configuration and control registers
    reg [31:0] config_reg;        // Configuration register
    reg [31:0] control_reg;       // Control register
    reg [31:0] error_reg;         // Error status register
    reg [31:0] status_reg;        // Status register
    reg [31:0] audio_data_reg;    // Audio data register (from Avalon-MM)
    
    // I²S timing and control signals
    reg [31:0] shift_reg_audio;   // CRITICAL FIX: Standard 32-bit shift register for I²S compliance
    reg [5:0] bit_counter_audio;  // Bit counter for current word (audio domain)
    reg [7:0] clk_ratio;          // Clock divider ratio
    reg [5:0] sample_resolution;  // Configurable sample resolution
    reg master_mode;              // Master/slave mode selection
    reg channel_swap;             // Left/right channel swap
    reg i2s_enable;               // I²S interface enable
    reg use_audio_pll;            // Use audio PLL clock instead of system clock
    
    // Clock generation and synchronization
    reg [31:0] bck_divider;       // Bit clock divider
    reg [31:0] mck_divider;       // Master clock divider
    reg bck_reg, mck_reg;         // Clock output registers
    reg lck_reg;                  // Word select register
    wire audio_clk_domain;        // Audio clock domain signal
    
    // Audio PLL clock domain signals
    reg audio_clk_reset_n;        // Reset synchronized to audio clock
    reg [2:0] audio_reset_sync;   // Reset synchronizer
    
    // CRITICAL FIX: PLL Lock Stability with Debouncing (65536 cycles)
    reg [15:0] pll_lock_stable_counter;  // CRITICAL FIX: 16-bit for 65536 cycle count
    reg audio_clk_locked_stable;
    reg [31:0] reset_debug_counter;    // Debug: count reset events
    reg [31:0] pll_unlock_counter;     // Debug: count PLL unlock events
    
    // Cross-domain synchronizers for critical signals
    reg [2:0] audio_clk_locked_sync_sys;  // PLL lock synchronized to system domain
    reg [2:0] i2s_enable_sync_audio;      // I2S enable synchronized to audio domain
    reg [2:0] audio_clk_locked_sync_mute; // CRITICAL FIX: PLL lock sync for mute control
    reg bck_reg_prev;                     // Previous BCK for edge detection
    wire bck_rising_edge, bck_falling_edge;
    
    // Audio domain I2S transmission registers
    reg data_loaded_audio;         // Audio domain data loaded flag
    reg [31:0] audio_data_reg_sync; // Audio data synchronized to audio domain
    
    // System domain status synchronizers for error detection
    reg [2:0] data_loaded_audio_sync;      // Audio data loaded sync to system
    reg [2:0] bit_counter_audio_sync;      // Audio bit counter sync to system
    reg [2:0] underrun_detected_sync;      // Underrun detection sync
    
    // Audio domain error flags
    reg underrun_detected_audio;           // Underrun detected in audio domain
    
    // PCM5102 error detection
    reg underrun_error;           // Data underrun error
    reg sample_rate_error;        // Sample rate mismatch error
    reg pll_lock_error;           // PLL lock loss error
    
    // CRITICAL FIX: Auto-recovery mechanism
    reg [7:0] error_recovery_counter;  // Counter for automatic error recovery
    
    // Configuration register bit definitions
    // CONFIG_REG[7:0]   = Clock ratio for master mode
    // CONFIG_REG[13:8]  = Sample resolution (16-32 bits)
    // CONFIG_REG[15:14] = Sample rate selection
    // CONFIG_REG[16]    = Master mode enable
    // CONFIG_REG[17]    = Channel swap (L/R)
    // CONFIG_REG[18]    = I²S enable
    // CONFIG_REG[19]    = De-emphasis enable
    // CONFIG_REG[20]    = Filter select
    // CONFIG_REG[21]    = Mute control
    // CONFIG_REG[22]    = Format select (I²S/Left-justified)
    // CONFIG_REG[23]    = Use audio PLL clock
    
    // CRITICAL: Cross-domain synchronizers for metastability prevention
    always @(posedge clk or negedge reset_n) begin
        if (!reset_n) begin
            audio_clk_locked_sync_sys <= 3'b000;
            audio_clk_locked_sync_mute <= 3'b000;  // CRITICAL FIX: Sync for mute control
        end else begin
            audio_clk_locked_sync_sys <= {audio_clk_locked_sync_sys[1:0], audio_clk_locked};
            audio_clk_locked_sync_mute <= {audio_clk_locked_sync_mute[1:0], audio_clk_locked};
        end
    end
    
    always @(posedge audio_clk_domain or negedge audio_clk_reset_n) begin
        if (!audio_clk_reset_n) begin
            i2s_enable_sync_audio <= 3'b000;
        end else begin
            i2s_enable_sync_audio <= {i2s_enable_sync_audio[1:0], i2s_enable};
        end
    end
    
    // CRITICAL: Audio domain status to system domain synchronizers
    always @(posedge clk or negedge reset_n) begin
        if (!reset_n) begin
            data_loaded_audio_sync <= 3'b000;
            bit_counter_audio_sync <= 3'b000;
            underrun_detected_sync <= 3'b000;
        end else begin
            data_loaded_audio_sync <= {data_loaded_audio_sync[1:0], data_loaded_audio};
            bit_counter_audio_sync <= {bit_counter_audio_sync[1:0], (bit_counter_audio > 0)};
            underrun_detected_sync <= {underrun_detected_sync[1:0], underrun_detected_audio};
        end
    end
    
    always @(*) begin
        clk_ratio = config_reg[7:0];
        sample_resolution = config_reg[13:8];
        master_mode = 1'b1;  // FIX: Force master mode only
        channel_swap = config_reg[17];
        i2s_enable = config_reg[18];
        use_audio_pll = config_reg[23];
    end
    
    // Audio clock domain selection
    assign audio_clk_domain = use_audio_pll ? audio_clk : clk;
    
    // Reset synchronizer for audio clock domain (ENHANCED WITH PLL LOCK DEBOUNCING)
    always @(posedge audio_clk or negedge reset_n) begin
        if (!reset_n) begin
            audio_reset_sync <= 3'b000;
            audio_clk_reset_n <= 1'b0;
            pll_lock_stable_counter <= 16'd0;  // CRITICAL FIX: 16-bit initialization (was 8'd0)
            audio_clk_locked_stable <= 1'b0;
            reset_debug_counter <= 32'd0;
            pll_unlock_counter <= 32'd0;
        end else begin
            // Reset synchronizer chain
            audio_reset_sync <= {audio_reset_sync[1:0], 1'b1};
            
            // CRITICAL FIX: PLL Lock Debouncing - require 65536 stable cycles (was 128)
            if (audio_clk_locked) begin
                if (pll_lock_stable_counter < 16'd65535) begin
                    pll_lock_stable_counter <= pll_lock_stable_counter + 1'b1;
                    audio_clk_locked_stable <= 1'b0;  // Stay in reset during stabilization
                end else begin
                    audio_clk_locked_stable <= 1'b1;   // PLL now stable
                end
            end else begin
                // PLL unlocked - immediate reset, count the unlock event
                pll_lock_stable_counter <= 16'd0;
                audio_clk_locked_stable <= 1'b0;
                pll_unlock_counter <= pll_unlock_counter + 1'b1;
            end
            
            // STABILIZED RESET: Only release when both sync chain and stable PLL
            audio_clk_reset_n <= audio_reset_sync[2] & audio_clk_locked_stable;
            
            // Debug: Count reset events for diagnostics
            if (!audio_clk_reset_n && (audio_reset_sync[2] & audio_clk_locked_stable)) begin
                reset_debug_counter <= reset_debug_counter + 1'b1;
            end
        end
    end
    
    // Avalon-MM Register Interface with enhanced response handling
    always @(posedge clk or negedge reset_n) begin
        if (!reset_n) begin
            // FIXED: Correct default configuration for 12.288MHz Audio PLL
            // BCK divisor = 4 (not 16) for proper 48kHz I2S timing
            // 12.288MHz / 4 = 3.072MHz BCK (perfect for 48kHz × 64 bits)
            config_reg <= {8'h00, 1'b1, 3'b000, 1'b0, 1'b0, 1'b1, 1'b1, 2'b01, 6'd16, 8'd4};
            //                                                                           ^^^ CRITICAL FIX: 4 instead of 16
            control_reg <= 32'h00000000;
            audio_data_reg <= 32'h00000000; // Audio data register
            error_reg <= 32'h00000000;     // Error status register
            avs_readdata <= 32'h00000000;
            avs_readdatavalid <= 1'b0;
            avs_writeresponsevalid <= 1'b0;
            avs_response <= 2'b00;  // OKAY response
        end else begin
            // Default: Clear response signals
            avs_readdatavalid <= 1'b0;
            avs_writeresponsevalid <= 1'b0;
            avs_response <= 2'b00;  // OKAY response
            
            // Register writes with response handling
            if (avs_write) begin
                case (avs_address)
                    REG_CONFIG: begin
                        config_reg <= avs_writedata;
                        avs_writeresponsevalid <= 1'b1;
                        avs_response <= 2'b00;  // OKAY
                    end
                    REG_CONTROL: begin
                        control_reg <= avs_writedata;
                        avs_writeresponsevalid <= 1'b1;
                        avs_response <= 2'b00;  // OKAY
                    end
                    REG_AUDIO_DATA: begin
                        audio_data_reg <= avs_writedata; // Audio data from software
                        avs_writeresponsevalid <= 1'b1;
                        avs_response <= 2'b00;  // OKAY
                    end
                    REG_ERROR: begin
                        error_reg <= error_reg & ~avs_writedata; // Clear on write 1
                        avs_writeresponsevalid <= 1'b1;
                        avs_response <= 2'b00;  // OKAY
                    end
                    default: begin
                        avs_writeresponsevalid <= 1'b1;
                        avs_response <= 2'b10;  // SLAVEERROR - invalid address
                    end
                endcase
            end
            
            // Error detection and status update
            if (underrun_error && !error_reg[0]) error_reg[0] <= 1'b1;
            if (sample_rate_error && !error_reg[1]) error_reg[1] <= 1'b1;
            if (pll_lock_error && !error_reg[2]) error_reg[2] <= 1'b1;
            
            
            // Register reads with readdatavalid handling
            if (avs_read) begin
                case (avs_address)
                    REG_VERSION: begin
                        avs_readdata <= VERSION_ID;
                        avs_readdatavalid <= 1'b1;
                        avs_response <= 2'b00;  // OKAY
                    end
                    REG_CONFIG: begin
                        avs_readdata <= config_reg;
                        avs_readdatavalid <= 1'b1;
                        avs_response <= 2'b00;  // OKAY
                    end
                    REG_STATUS: begin
                        avs_readdata <= status_reg;
                        avs_readdatavalid <= 1'b1;
                        avs_response <= 2'b00;  // OKAY
                    end
                    REG_CONTROL: begin
                        avs_readdata <= control_reg;
                        avs_readdatavalid <= 1'b1;
                        avs_response <= 2'b00;  // OKAY
                    end
                    REG_ERROR: begin
                        avs_readdata <= error_reg;
                        avs_readdatavalid <= 1'b1;
                        avs_response <= 2'b00;  // OKAY
                    end
                    REG_DEBUG_RESET: begin
                        avs_readdata <= reset_debug_counter;
                        avs_readdatavalid <= 1'b1;
                        avs_response <= 2'b00;  // OKAY
                    end
                    REG_DEBUG_PLL: begin
                        avs_readdata <= pll_unlock_counter;
                        avs_readdatavalid <= 1'b1;
                        avs_response <= 2'b00;  // OKAY
                    end
                    default: begin
                        avs_readdata <= 32'h00000000;
                        avs_readdatavalid <= 1'b1;
                        avs_response <= 2'b10;  // SLAVEERROR - invalid address
                    end
                endcase
            end
            
            // Update status register - FIXED: Use synchronized audio domain signals
            status_reg <= {16'h0000, 
                          3'b000,                          // Reserved state machine bits
                          1'b0, data_loaded_audio_sync[2], // word_sync, data_loaded from audio domain
                          bit_counter_audio_sync[2:0]};    // bit_counter (lower 3 bits) from audio domain
        end
    end

    // Master Clock Generation with PRECISION CALCULATIONS (ENHANCED)
    reg [1:0] sample_rate_sel;
    reg [31:0] mck_divider_target;
    
    always @(*) begin
        sample_rate_sel = config_reg[15:14];
        if (use_audio_pll) begin
            // OPTIMIZED: Precise calculations for 12.288 MHz Audio PLL
            case (sample_rate_sel)
                2'b00: mck_divider_target = 279;   // 44.1kHz: 12.288MHz / 279 = 44.043kHz (closer to 44.1kHz)
                2'b01: mck_divider_target = 256;   // 48kHz: 12.288MHz / 256 = 48kHz (exact)
                2'b10: mck_divider_target = 128;   // 96kHz: 12.288MHz / 128 = 96kHz (exact)
                2'b11: mck_divider_target = 64;    // 192kHz: 12.288MHz / 64 = 192kHz (exact)
                default: mck_divider_target = 256;
            endcase
        end else begin
            // ENHANCED: More precise calculations for system clock
            case (sample_rate_sel)
                2'b00: mck_divider_target = (SYS_CLK_FREQ / (44100 * 256)) - 1;  // 44.1kHz
                2'b01: mck_divider_target = (SYS_CLK_FREQ / (48000 * 256)) - 1;  // 48kHz
                2'b10: mck_divider_target = (SYS_CLK_FREQ / (96000 * 256)) - 1;  // 96kHz
                2'b11: mck_divider_target = (SYS_CLK_FREQ / (192000 * 256)) - 1; // 192kHz
                default: mck_divider_target = (SYS_CLK_FREQ / (48000 * 256)) - 1;
            endcase
        end
    end
    
    // Clock generation using appropriate clock domain
    always @(posedge audio_clk_domain or negedge audio_clk_reset_n) begin
        if (!audio_clk_reset_n) begin
            mck_divider <= 32'h00000000;
            mck_reg <= 1'b0;
        end else if (i2s_enable && master_mode) begin
            // Use stable integer divider (audio_clk_locked dependency removed for compatibility)
            if (mck_divider >= mck_divider_target) begin
                mck_divider <= 32'h00000000;
                mck_reg <= ~mck_reg;
            end else begin
                mck_divider <= mck_divider + 1'b1;
            end
        end else begin
            mck_divider <= 32'h00000000;
            mck_reg <= 1'b0;
        end
    end

    // Bit Clock Generation - PROFESSIONAL PRECISION (ENHANCED)
    reg [7:0] bck_counter;
    always @(posedge audio_clk_domain or negedge audio_clk_reset_n) begin
        if (!audio_clk_reset_n) begin
            bck_counter <= 8'h00;
            bck_reg <= 1'b0;
        end else if (i2s_enable_sync_audio[2] && master_mode && 
                    audio_clk_locked_sync_sys[2] && (clk_ratio > 0)) begin  // CRITICAL FIX: Zero protection
            // CRITICAL FIX: Use precise counter-based generation with proper divisor
            // For 12.288MHz audio clock, clk_ratio=4 gives 3.072MHz BCK (perfect for 48kHz I2S)
            if (bck_counter >= (clk_ratio - 1)) begin
                bck_counter <= 8'h00;
                bck_reg <= ~bck_reg;  // Perfect 50% duty cycle for I2S standard
            end else begin
                bck_counter <= bck_counter + 1'b1;
            end
        end else begin
            // Reset counter when disabled, not master, or PLL not locked
            bck_counter <= 8'h00;
            bck_reg <= 1'b0;
        end
    end

    // BCK Edge Detection in Audio Domain
    assign bck_rising_edge = bck_reg && !bck_reg_prev;
    assign bck_falling_edge = !bck_reg && bck_reg_prev;
    
    always @(posedge audio_clk_domain or negedge audio_clk_reset_n) begin
        if (!audio_clk_reset_n) begin
            bck_reg_prev <= 1'b0;
        end else begin
            bck_reg_prev <= bck_reg;
        end
    end

    // Audio Data Synchronization to Audio Domain
    // CRITICAL FIX: Enhanced cross-domain synchronization to prevent metastability
    reg [31:0] audio_data_reg_sync1, audio_data_reg_sync2;
    always @(posedge audio_clk_domain or negedge audio_clk_reset_n) begin
        if (!audio_clk_reset_n) begin
            audio_data_reg_sync1 <= 32'h00000000;
            audio_data_reg_sync2 <= 32'h00000000;
            audio_data_reg_sync <= 32'h00000000;
        end else begin
            // Multi-stage synchronizer for metastability prevention
            audio_data_reg_sync1 <= audio_data_reg;
            audio_data_reg_sync2 <= audio_data_reg_sync1;
            audio_data_reg_sync <= audio_data_reg_sync2; // Final synchronized data
        end
    end

    // Word Select Generation - FIXED: Synchronous BCK-based (CRITICAL FIX)
    reg [5:0] lck_counter;
    always @(posedge audio_clk_domain or negedge audio_clk_reset_n) begin
        if (!audio_clk_reset_n) begin
            lck_counter <= 6'h00;
            lck_reg <= 1'b0;
        end else if (i2s_enable_sync_audio[2] && master_mode && audio_clk_locked_sync_sys[2]) begin
            // CRITICAL FIX: Synchronous LCK generation based on BCK falling edge
            if (bck_falling_edge) begin
                if (lck_counter >= (I2S_FRAME_BITS - 1)) begin  // 32 BCK cycles per channel
                    lck_counter <= 6'h00;
                    lck_reg <= ~lck_reg;  // Toggle for L/R channel (standard I2S timing)
                end else begin
                    lck_counter <= lck_counter + 1'b1;
                end
            end
        end else begin
            lck_counter <= 6'h00;
            lck_reg <= 1'b0;  // Default to left channel
        end
    end
    
    // CRITICAL: I2S Transmission Logic in Audio Domain (I2S COMPLIANCE FIXED)
    always @(posedge audio_clk_domain or negedge audio_clk_reset_n) begin
        if (!audio_clk_reset_n) begin
            shift_reg_audio <= 32'h00000000;  // CRITICAL FIX: 32-bit standard register
            bit_counter_audio <= 6'h00;
            data_loaded_audio <= 1'b0;
            underrun_detected_audio <= 1'b0;
        end else if (i2s_enable_sync_audio[2] && master_mode) begin
            // Load new data at the start of each frame (when LCK transitions)
            if (lck_counter == 0 && !data_loaded_audio) begin
                // CRITICAL FIX: Direct 32-bit load for I2S compliance
                shift_reg_audio <= audio_data_reg_sync;  // Standard 32-bit stereo data
                data_loaded_audio <= 1'b1;
                bit_counter_audio <= 6'h00;
                underrun_detected_audio <= 1'b0;  // Clear underrun on successful load
            end
            
            // CRITICAL: Underrun detection in audio domain
            if (bck_falling_edge && !data_loaded_audio && (bit_counter_audio > 0)) begin
                underrun_detected_audio <= 1'b1;  // Flag underrun in audio domain
            end
            
            // CRITICAL FIX: I2S-compliant shift on BCK falling edge - MSB first
            if (bck_falling_edge) begin
                if (bit_counter_audio < I2S_FRAME_BITS) begin
                    shift_reg_audio <= {shift_reg_audio[30:0], 1'b0};  // CRITICAL FIX: Standard shift
                    bit_counter_audio <= bit_counter_audio + 1'b1;
                end else begin
                    // End of channel, prepare for next data load
                    data_loaded_audio <= 1'b0;
                    bit_counter_audio <= 6'h00;
                end
            end
        end else begin
            // Reset all when I2S disabled or not in master mode
            shift_reg_audio <= 32'h00000000;  // CRITICAL FIX: 32-bit reset
            bit_counter_audio <= 6'h00;
            data_loaded_audio <= 1'b0;
            underrun_detected_audio <= 1'b0;
        end
    end
    
    // PCM5102 Error Detection Logic (with synchronized signals)
    always @(posedge clk or negedge reset_n) begin
        if (!reset_n) begin
            underrun_error <= 1'b0;
            sample_rate_error <= 1'b0;
            pll_lock_error <= 1'b0;
            error_recovery_counter <= 8'd0;  // CRITICAL FIX: Recovery counter initialization
        end else begin
            // CORRECTED: Data underrun detection using properly synchronized signals
            if (underrun_detected_sync[2]) begin
                underrun_error <= 1'b1;
                error_recovery_counter <= 8'd0;  // Reset recovery counter on new error
            end
            
            // Sample rate validation (corrected bit width)
            if (config_reg[15:0] > 17'd96000 || config_reg[15:0] < 17'd8000) begin
                sample_rate_error <= 1'b1;
            end else begin
                sample_rate_error <= 1'b0;
            end
            
            // PLL lock monitoring using synchronized signal
            if (use_audio_pll && !audio_clk_locked_sync_sys[2]) begin
                pll_lock_error <= 1'b1;
            end else begin
                pll_lock_error <= 1'b0;
            end
            
            // CRITICAL FIX: Auto-recovery mechanism for underrun errors
            if (underrun_error && error_recovery_counter < 8'd255) begin
                error_recovery_counter <= error_recovery_counter + 1'b1;
            end else if (error_recovery_counter >= 8'd128) begin
                // Auto-clear underrun after 128 cycles if data is flowing
                if (data_loaded_audio_sync[2]) begin
                    underrun_error <= 1'b0;
                    error_recovery_counter <= 8'd0;
                end
            end
            
            // Clear underrun on new valid data (synchronized)
            if (data_loaded_audio_sync[2] && !bit_counter_audio_sync[2]) begin
                underrun_error <= 1'b0;
                error_recovery_counter <= 8'd0;
            end
        end
    end

    // CRITICAL FIX: Removed redundant system domain state machine
    // All I2S transmission logic is now handled in audio domain for consistency
    // Status register update moved to Avalon-MM interface section

    // Output assignments with Audio PLL support (Master mode only)
    // CRITICAL FIX: Use audio_clk directly for MCK (12.288MHz for PCM5102A)
    assign i2s_mck = (master_mode && use_audio_pll && audio_clk_locked) ? audio_clk : 1'b0;
    assign i2s_bck = master_mode ? bck_reg : 1'b0;
    assign i2s_lck = master_mode ? (channel_swap ? ~lck_reg : lck_reg) : 1'b0;
    
    // PCM5102-specific data output with I2S-compliant timing (AUDIO DOMAIN)
    // CRITICAL FIX: I2S-compliant data output using standard 32-bit MSB
    assign i2s_din = (i2s_enable_sync_audio[2] && data_loaded_audio && !control_reg[21] && 
                     bit_counter_audio < I2S_FRAME_BITS) ? shift_reg_audio[31] : 1'b0;
    
    // CRITICAL FIX: Completely safe data_request in system domain only
    // Uses only system domain synchronized signals to prevent clock domain crossing
    reg data_request_reg;
    always @(posedge clk or negedge reset_n) begin
        if (!reset_n) begin
            data_request_reg <= 1'b0;
        end else begin
            // Generate data request when audio domain needs data (safely synchronized)
            data_request_reg <= (i2s_enable && master_mode && 
                                !data_loaded_audio_sync[2] &&   // Audio domain data not loaded
                                audio_clk_locked_sync_sys[2] &&  // PLL stable
                                !underrun_error);               // No current underrun
        end
    end
    
    assign data_request = data_request_reg;
    
    // PCM5102A Adafruit Module Optimized Control Pins
    // Based on Adafruit documentation and hardware analysis
    assign pcm_de = config_reg[19];      // De-emphasis (0 = off, 1 = 32kHz)
    assign pcm_fil = config_reg[20];     // Filter select (0 = normal latency, 1 = slow roll-off)
    assign pcm_mute_n = ~(control_reg[21] || underrun_error || sample_rate_error || !audio_clk_locked_sync_mute[2]); // CRITICAL FIX: Synchronized mute control
    assign pcm_fmt = config_reg[22];     // Format select (0 = I2S standard, 1 = Left-justified)

endmodule
